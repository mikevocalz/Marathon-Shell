//! `medialibrary.db`: the photos and videos under Pictures and DCIM, by
//! album (the folder they are in), with a thumbnail for each.

use std::collections::HashSet;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use std::{fmt, io};

use image::imageops::FilterType;
use image::{DynamicImage, ImageDecoder, ImageReader};
use rusqlite::{params, Connection, OptionalExtension};
use zbus::Variant as Value;

pub type Row = std::collections::HashMap<&'static str, Value<'static>>;

/// Why a library call failed.
#[derive(Debug)]
pub enum LibraryError {
    Db(rusqlite::Error),
    /// A file under the library could not be removed.
    Io {
        path: String,
        source: io::Error,
    },
}

impl fmt::Display for LibraryError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::Db(e) => write!(f, "media database: {e}"),
            Self::Io { path, source } => write!(f, "cannot remove {path}: {source}"),
        }
    }
}

impl std::error::Error for LibraryError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            Self::Db(e) => Some(e),
            Self::Io { source, .. } => Some(source),
        }
    }
}

impl From<rusqlite::Error> for LibraryError {
    fn from(e: rusqlite::Error) -> Self {
        Self::Db(e)
    }
}

const PHOTOS: &[&str] = &["jpg", "jpeg", "png", "gif", "bmp", "webp", "heic", "heif"];

/// The `thumbnail_path` of a photo this build cannot decode, such as HEIC
/// and HEIF (`image` has no decoder for them). It is not an empty path, so
/// `reconcile()` does not hand the file back on every scan, until a build
/// that can decode the format runs; clients see an empty thumbnail path,
/// as before.
const NO_THUMBNAIL: &str = "-";

/// Whether `path` is certainly not on disk any more; an error other than
/// "not found" (a folder that cannot be read) does not count.
fn is_gone(path: &Path) -> bool {
    fs::symlink_metadata(path).is_err_and(|e| e.kind() == io::ErrorKind::NotFound)
}

/// Whether a stored `thumbnail_path` names a file.
fn is_thumbnail(path: &str) -> bool {
    !path.is_empty() && path != NO_THUMBNAIL
}

/// Whether `image`, as built here, can decode `path`'s format.
fn decodable(path: &Path) -> bool {
    image::ImageFormat::from_path(path).is_ok_and(|f| f.reading_enabled())
}
const VIDEOS: &[&str] = &["mp4", "mov", "avi", "mkv", "webm", "m4v", "3gp"];

fn kind(path: &Path) -> Option<&'static str> {
    let ext = path.extension()?.to_str()?.to_ascii_lowercase();
    if PHOTOS.contains(&ext.as_str()) {
        Some("photo")
    } else if VIDEOS.contains(&ext.as_str()) {
        Some("video")
    } else {
        None
    }
}

fn album(path: &Path) -> String {
    match path
        .parent()
        .and_then(Path::file_name)
        .and_then(|n| n.to_str())
    {
        None | Some("" | "Pictures" | "DCIM") => "Camera Roll".to_owned(),
        Some(name) => name.to_owned(),
    }
}

fn url(path: &str) -> String {
    if path.is_empty() {
        String::new()
    } else {
        format!("file://{path}")
    }
}

/// A file found by a scan.
pub struct Found {
    path: String,
    kind: &'static str,
    timestamp: i64,
}

impl Found {
    pub fn path(&self) -> &str {
        &self.path
    }
}

/// The media files under `roots`.
pub fn walk(roots: &[PathBuf]) -> Vec<Found> {
    roots
        .iter()
        .flat_map(|root| walkdir::WalkDir::new(root).into_iter().flatten())
        .filter(|e| e.file_type().is_file())
        .filter_map(|e| {
            let kind = kind(e.path())?;
            let modified = e
                .metadata()
                .ok()?
                .modified()
                .ok()?
                .duration_since(UNIX_EPOCH)
                .ok()?;
            Some(Found {
                path: e.path().to_string_lossy().into_owned(),
                kind,
                timestamp: i64::try_from(modified.as_millis()).ok()?,
            })
        })
        .collect()
}

/// Where `source`'s thumbnail is kept: by a hash of its path.
fn thumb_path(source: &str, dir: &Path, size: u32, ext: &str) -> PathBuf {
    let hash = source.bytes().fold(0xcbf2_9ce4_8422_2325_u64, |h, b| {
        (h ^ u64::from(b)).wrapping_mul(0x0100_0000_01b3)
    });
    dir.join(format!("{hash:016x}_thumb_v3_{size}.{ext}"))
}

/// `path`'s width and height as shown, after its EXIF orientation: a
/// portrait photo stored sideways reports portrait dimensions, matching
/// its thumbnail.
fn oriented_dimensions(path: &Path) -> Option<(u32, u32)> {
    use image::metadata::Orientation::{Rotate270, Rotate270FlipH, Rotate90, Rotate90FlipH};
    let mut decoder = ImageReader::open(path)
        .ok()?
        .with_guessed_format()
        .ok()?
        .into_decoder()
        .ok()?;
    let (width, height) = decoder.dimensions();
    // An unreadable orientation counts as none, as in thumbnail().
    let turned = matches!(
        decoder.orientation(),
        Ok(Rotate90 | Rotate270 | Rotate90FlipH | Rotate270FlipH)
    );
    Some(if turned {
        (height, width)
    } else {
        (width, height)
    })
}

/// A picture scaled to fit `size`, as PNG for PNGs and screenshots, else
/// JPEG.
pub fn thumbnail(source: &str, dir: &Path, size: u32) -> Option<String> {
    let path = Path::new(source);
    let png = path
        .extension()
        .is_some_and(|e| e.eq_ignore_ascii_case("png"))
        || source.to_lowercase().contains("/screenshots/")
        || path
            .file_stem()
            .is_some_and(|s| s.to_string_lossy().to_lowercase().contains("screenshot"));
    let thumb = thumb_path(source, dir, size, if png { "png" } else { "jpg" });
    if thumb.exists() {
        return Some(thumb.to_string_lossy().into_owned());
    }
    let mut decoder = ImageReader::open(path)
        .ok()?
        .with_guessed_format()
        .ok()?
        .into_decoder()
        .ok()?;
    let orientation = decoder
        .orientation()
        .unwrap_or(image::metadata::Orientation::NoTransforms);
    let mut image = DynamicImage::from_decoder(decoder).ok()?;
    image.apply_orientation(orientation);
    let image = image.resize(size, size, FilterType::Triangle);
    fs::create_dir_all(dir).ok()?;
    let saved = if png {
        image.save_with_format(&thumb, image::ImageFormat::Png)
    } else {
        let mut file = fs::File::create(&thumb).ok()?;
        DynamicImage::ImageRgb8(image.to_rgb8()).write_with_encoder(
            image::codecs::jpeg::JpegEncoder::new_with_quality(&mut file, 92),
        )
    };
    saved.ok().map(|()| thumb.to_string_lossy().into_owned())
}

/// A video's frame a second in (its first, if shorter), scaled to fit
/// `size`, as JPEG; by ffmpeg, as ffmpegthumbnailer does.
pub fn video_thumbnail(source: &str, dir: &Path, size: u32) -> Option<String> {
    let thumb = thumb_path(source, dir, size, "jpg");
    let made = || fs::metadata(&thumb).is_ok_and(|m| m.len() > 0);
    if !made() {
        fs::create_dir_all(dir).ok()?;
        let scale = format!("scale={size}:{size}:force_original_aspect_ratio=decrease");
        for seek in ["1", "0"] {
            let ran = Command::new("ffmpeg")
                .args([
                    "-nostdin",
                    "-loglevel",
                    "error",
                    "-y",
                    "-ss",
                    seek,
                    "-i",
                    source,
                ])
                .args(["-frames:v", "1", "-vf", &scale, "-q:v", "3", "-update", "1"])
                .arg(&thumb)
                .stdin(Stdio::null())
                .status()
                .is_ok_and(|s| s.success());
            if ran && made() {
                break;
            }
        }
    }
    made().then(|| thumb.to_string_lossy().into_owned())
}

/// What `Library::reconcile()` found.
pub struct Reconciled {
    /// Files to add, or to give a thumbnail.
    pub todo: Vec<Found>,
    /// Unused thumbnails that could not be removed.
    pub stale: Vec<LibraryError>,
}

pub struct Library {
    db: Connection,
    pub thumbnails: PathBuf,
    pub size: u32,
    /// How old an unused thumbnail must be before a scan removes it.
    grace: Duration,
}

impl Library {
    pub fn open(db: &Path, thumbnails: PathBuf, size: u32) -> rusqlite::Result<Self> {
        if let Some(dir) = db.parent() {
            fs::create_dir_all(dir).ok();
        }
        let db = Connection::open(db)?;
        db.execute_batch(
            "PRAGMA journal_mode = WAL;
             CREATE TABLE IF NOT EXISTS media (id INTEGER PRIMARY KEY AUTOINCREMENT,
                 path TEXT NOT NULL UNIQUE, type TEXT NOT NULL, album TEXT, timestamp INTEGER NOT NULL,
                 width INTEGER DEFAULT 0, height INTEGER DEFAULT 0, thumbnail_path TEXT);",
        )?;
        Ok(Self {
            db,
            thumbnails,
            size,
            grace: Duration::from_secs(60),
        })
    }

    /// The files a scan found that the library does not have, and the
    /// ones without a thumbnail. Rows whose file is gone are dropped; a
    /// file the scan missed but that may still exist (an unreadable folder)
    /// keeps its row. Thumbnails no row uses are then removed; one that
    /// cannot be removed is reported in `Reconciled::stale` and tried again
    /// on the next scan.
    pub fn reconcile(&self, found: Vec<Found>) -> rusqlite::Result<Reconciled> {
        let known: HashSet<String> = self
            .db
            .prepare("SELECT path FROM media")?
            .query_map([], |r| r.get(0))?
            .collect::<rusqlite::Result<_>>()?;
        let present: HashSet<&str> = found.iter().map(|f| f.path.as_str()).collect();
        for gone in known.iter().filter(|p| !present.contains(p.as_str())) {
            if is_gone(Path::new(gone)) {
                self.db
                    .execute("DELETE FROM media WHERE path = ?", [gone])?;
            }
        }
        let stale = self.sweep_thumbnails()?;
        // Rows marked NO_THUMBNAIL come back once a build can decode them.
        let unthumbed: HashSet<String> = self
            .db
            .prepare(
                "SELECT path, IFNULL(thumbnail_path, '') FROM media
                 WHERE IFNULL(thumbnail_path, '') IN ('', ?)",
            )?
            .query_map([NO_THUMBNAIL], |r| {
                Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?))
            })?
            .filter_map(|row| match row {
                Ok((path, thumb)) if thumb.is_empty() || decodable(Path::new(&path)) => {
                    Some(Ok(path))
                }
                Ok(_) => None,
                Err(e) => Some(Err(e)),
            })
            .collect::<rusqlite::Result<_>>()?;
        let todo = found
            .into_iter()
            .filter(|f| !known.contains(f.path.as_str()) || unthumbed.contains(&f.path))
            .collect();
        Ok(Reconciled { todo, stale })
    }

    /// Removes thumbnails no row refers to: those of files gone from the
    /// library, and those of sizes or versions no longer made. A file
    /// written within `grace` (a minute) is left, as `GenerateThumbnail`
    /// may have just made it for a caller.
    fn sweep_thumbnails(&self) -> rusqlite::Result<Vec<LibraryError>> {
        let Ok(entries) = fs::read_dir(&self.thumbnails) else {
            return Ok(Vec::new());
        };
        let used: HashSet<String> = self
            .db
            .prepare("SELECT thumbnail_path FROM media WHERE thumbnail_path IS NOT NULL")?
            .query_map([], |r| r.get(0))?
            .collect::<rusqlite::Result<_>>()?;
        let recent = SystemTime::now()
            .checked_sub(self.grace)
            .unwrap_or(UNIX_EPOCH);
        let mut stale = Vec::new();
        for entry in entries.flatten() {
            let path = entry.path().to_string_lossy().into_owned();
            let unused =
                entry.file_name().to_string_lossy().contains("_thumb_v") && !used.contains(&path);
            let old = entry
                .metadata()
                .and_then(|m| m.modified())
                .is_ok_and(|t| t < recent);
            if unused && old {
                if let Err(e) = remove(path) {
                    stale.push(e);
                }
            }
        }
        Ok(stale)
    }

    /// Adds or completes a file's row; whether it is new.
    pub fn add(&self, f: &Found) -> rusqlite::Result<bool> {
        let (mut width, mut height) = (0, 0);
        let thumb = if f.kind == "photo" && !decodable(Path::new(&f.path)) {
            NO_THUMBNAIL.to_owned()
        } else if f.kind == "photo" {
            (width, height) = oriented_dimensions(Path::new(&f.path)).unwrap_or_default();
            thumbnail(&f.path, &self.thumbnails, self.size).unwrap_or_default()
        } else {
            video_thumbnail(&f.path, &self.thumbnails, self.size).unwrap_or_default()
        };
        let added = self.db.execute(
            "INSERT OR IGNORE INTO media (path, type, album, timestamp, width, height, thumbnail_path) VALUES (?, ?, ?, ?, ?, ?, ?)",
            params![f.path, f.kind, album(Path::new(&f.path)), f.timestamp, width, height, thumb],
        )? > 0;
        if !added && !thumb.is_empty() {
            self.db.execute(
                "UPDATE media SET thumbnail_path = ?, width = ?, height = ? WHERE path = ?",
                params![thumb, width, height, f.path],
            )?;
        }
        Ok(added)
    }

    pub fn albums(&self) -> rusqlite::Result<Vec<Row>> {
        let mut query = self.db.prepare(
            "SELECT album, COUNT(*), MIN(path), MAX(timestamp) AS last FROM media WHERE type = 'photo'
             GROUP BY album ORDER BY last DESC",
        )?;
        let rows = query.query_map([], |r| {
            let id: String = r.get::<_, Option<String>>(0)?.unwrap_or_default();
            Ok(Row::from([
                (
                    "name",
                    Value::from(if id.is_empty() {
                        "All Photos".to_owned()
                    } else {
                        id.clone()
                    }),
                ),
                ("id", Value::from(id)),
                ("photoCount", Value::from(r.get::<_, i32>(1)?)),
                ("coverPath", Value::from(r.get::<_, String>(2)?)),
                ("lastModified", Value::from(r.get::<_, i64>(3)?)),
            ]))
        })?;
        rows.collect()
    }

    pub fn count(&self, kind: &str) -> i32 {
        self.db
            .query_row("SELECT COUNT(*) FROM media WHERE type = ?", [kind], |r| {
                r.get(0)
            })
            .unwrap_or_default()
    }

    /// Photos (of `album`, or all with their album) or videos, newest first.
    pub fn items(&self, kind: &str, album: Option<&str>) -> rusqlite::Result<Vec<Row>> {
        let mut query = self.db.prepare(
            "SELECT id, path, IIF(thumbnail_path = ?3, '', IFNULL(thumbnail_path, '')), width, height, timestamp, IFNULL(album, '') FROM media
             WHERE type = ?1 AND (?2 IS NULL OR album = ?2) ORDER BY timestamp DESC",
        )?;
        let rows = query.query_map(params![kind, album, NO_THUMBNAIL], |r| {
            let mut row = Row::from([
                ("id", Value::from(r.get::<_, i32>(0)?)),
                ("path", Value::from(url(&r.get::<_, String>(1)?))),
                ("thumbnailPath", Value::from(url(&r.get::<_, String>(2)?))),
                ("timestamp", Value::from(r.get::<_, i64>(5)?)),
            ]);
            if kind == "photo" {
                row.insert("width", Value::from(r.get::<_, i32>(3)?));
                row.insert("height", Value::from(r.get::<_, i32>(4)?));
                if album.is_none() {
                    row.insert("album", Value::from(r.get::<_, String>(6)?));
                }
            }
            Ok(row)
        })?;
        rows.collect()
    }

    /// Deletes the file, its thumbnail and its row. A file that is already
    /// gone counts as removed; any other removal failure is returned and
    /// the row stays, so the library still lists what is on disk.
    pub fn delete(&self, id: i32) -> Result<bool, LibraryError> {
        let found: Option<(String, Option<String>)> = self
            .db
            .query_row(
                "SELECT path, thumbnail_path FROM media WHERE id = ?",
                [id],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .optional()?;
        let Some((path, thumb)) = found else {
            return Ok(false);
        };
        remove(path)?;
        if let Some(thumb) = thumb.filter(|t| is_thumbnail(t)) {
            remove(thumb)?;
        }
        Ok(self.db.execute("DELETE FROM media WHERE id = ?", [id])? > 0)
    }
}

/// Removes `path`; one that does not exist is already removed.
fn remove(path: String) -> Result<(), LibraryError> {
    match fs::remove_file(&path) {
        Err(e) if e.kind() != io::ErrorKind::NotFound => Err(LibraryError::Io { path, source: e }),
        _ => Ok(()),
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, reason = "tests")]
mod tests {
    use super::*;

    #[test]
    fn a_scan_finds_albums_thumbnails_and_what_went() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(pictures.join("Trip")).unwrap();
        image::RgbImage::new(1200, 800)
            .save(pictures.join("a.jpg"))
            .unwrap();
        image::RgbImage::new(64, 64)
            .save(pictures.join("Trip/b.png"))
            .unwrap();
        fs::write(pictures.join("Trip/notes.txt"), "x").unwrap();
        let mut lib =
            Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 256).unwrap();
        lib.grace = Duration::ZERO;
        let new = lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo;
        assert_eq!(new.len(), 2);
        assert!(new.iter().all(|f| lib.add(f).unwrap()));
        let albums: Vec<String> = lib
            .albums()
            .unwrap()
            .iter()
            .map(|a| String::try_from(a["id"].try_clone().unwrap()).unwrap())
            .collect();
        assert_eq!(albums.len(), 2);
        assert!(albums.contains(&"Camera Roll".to_owned()) && albums.contains(&"Trip".to_owned()));
        let roll = lib.items("photo", Some("Camera Roll")).unwrap();
        assert_eq!(roll[0]["width"], Value::from(1200));
        let thumb = String::try_from(roll[0]["thumbnailPath"].try_clone().unwrap()).unwrap();
        assert!(
            thumb.starts_with("file://")
                && Path::new(&thumb).extension().is_some_and(|e| e == "jpg")
        );
        assert_eq!(
            image::image_dimensions(thumb.trim_start_matches("file://")).unwrap(),
            (256, 171)
        );
        assert_eq!(
            lib.reconcile(walk(std::slice::from_ref(&pictures)))
                .unwrap()
                .todo
                .len(),
            0
        );
        fs::remove_file(pictures.join("a.jpg")).unwrap();
        let gone = lib.reconcile(walk(&[pictures])).unwrap();
        assert!(gone.stale.is_empty());
        assert_eq!(lib.count("photo"), 1);
        assert!(
            !Path::new(thumb.trim_start_matches("file://")).exists(),
            "the vanished photo's thumbnail was left behind"
        );
    }

    /// A file the scan did not see but that is still on disk (its folder
    /// could not be read) keeps its row; thumbnails no row uses go.
    #[test]
    fn a_missed_file_keeps_its_row_and_unused_thumbnails_go() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(&pictures).unwrap();
        image::RgbImage::new(16, 16)
            .save(pictures.join("a.png"))
            .unwrap();
        let thumbs = dir.path().join("thumbs");
        let mut lib = Library::open(&dir.path().join("media.db"), thumbs.clone(), 64).unwrap();
        lib.grace = Duration::ZERO;
        for f in lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
        {
            lib.add(&f).unwrap();
        }
        // An earlier build's thumbnail, and an unrelated file.
        let leaked = thumbs.join("00000000deadbeef_thumb_v2_256.jpg");
        fs::write(&leaked, "x").unwrap();
        fs::write(thumbs.join("README"), "x").unwrap();

        let done = lib.reconcile(Vec::new()).unwrap();
        assert!(done.stale.is_empty());
        assert_eq!(
            lib.count("photo"),
            1,
            "row dropped for a file still on disk"
        );
        assert!(!leaked.exists(), "an unused thumbnail stayed");
        assert!(thumbs.join("README").exists());
        let photo = &lib.items("photo", None).unwrap()[0];
        let thumb = String::try_from(photo["thumbnailPath"].try_clone().unwrap()).unwrap();
        assert!(Path::new(thumb.trim_start_matches("file://")).exists());

        lib.grace = Duration::from_secs(3600);
        fs::write(&leaked, "x").unwrap();
        lib.reconcile(Vec::new()).unwrap();
        assert!(leaked.exists(), "a thumbnail made a moment ago was removed");
    }

    /// A camera JPEG stored landscape with EXIF orientation 6 (turn 90°
    /// clockwise) is a portrait photo, and is listed as one.
    #[test]
    fn a_sideways_jpeg_reports_its_shown_dimensions() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(&pictures).unwrap();
        let mut jpeg = Vec::new();
        DynamicImage::ImageRgb8(image::RgbImage::new(120, 80))
            .write_to(&mut io::Cursor::new(&mut jpeg), image::ImageFormat::Jpeg)
            .unwrap();
        // APP1 "Exif": a big-endian TIFF header and one IFD entry,
        // Orientation (0x0112) = 6, inserted after the SOI marker.
        let exif: &[u8] = &[
            0xff, 0xe1, 0x00, 0x22, b'E', b'x', b'i', b'f', 0, 0, b'M', b'M', 0, 0x2a, 0, 0, 0, 8,
            0, 1, 0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0,
        ];
        jpeg.splice(2..2, exif.iter().copied());
        fs::write(pictures.join("portrait.jpg"), &jpeg).unwrap();
        let lib =
            Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
        for f in lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
        {
            lib.add(&f).unwrap();
        }
        let photo = &lib.items("photo", None).unwrap()[0];
        assert_eq!(
            (&photo["width"], &photo["height"]),
            (&Value::from(80), &Value::from(120))
        );
        let thumb = String::try_from(photo["thumbnailPath"].try_clone().unwrap()).unwrap();
        assert_eq!(
            image::image_dimensions(thumb.trim_start_matches("file://")).unwrap(),
            (43, 64)
        );
    }

    /// A HEIC photo, which this build cannot decode, is indexed once with
    /// no thumbnail; later scans leave it alone instead of decoding it again.
    #[test]
    fn an_undecodable_photo_is_indexed_once() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(&pictures).unwrap();
        // The first bytes of an ISO-BMFF HEIC file: enough to be one.
        fs::write(
            pictures.join("IMG_0001.HEIC"),
            b"\0\0\0\x18ftypheic\0\0\0\0mif1heic",
        )
        .unwrap();
        let lib =
            Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
        let new = lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo;
        assert_eq!(new.len(), 1);
        assert!(lib.add(&new[0]).unwrap());
        assert!(
            lib.reconcile(walk(std::slice::from_ref(&pictures)))
                .unwrap()
                .todo
                .is_empty(),
            "a HEIC file came back for another decode"
        );
        let photos = lib.items("photo", None).unwrap();
        assert_eq!(photos.len(), 1);
        assert_eq!(photos[0]["thumbnailPath"], Value::from(""));
        assert_eq!(photos[0]["width"], Value::from(0));
        // A row marked by a build that could not decode its format (here a
        // PNG) comes back for a thumbnail once the format decodes.
        let png = pictures.join("old.png");
        image::RgbImage::new(8, 8).save(&png).unwrap();
        lib.db
            .execute(
                "INSERT INTO media (path, type, album, timestamp, thumbnail_path)
                 VALUES (?, 'photo', 'Camera Roll', 0, ?)",
                params![png.to_str().unwrap(), NO_THUMBNAIL],
            )
            .unwrap();
        let again = lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo;
        assert_eq!(again.len(), 1);
        assert_eq!(again[0].path(), png.to_str().unwrap());
        assert!(!lib.add(&again[0]).unwrap());
        assert!(lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
            .is_empty());
        let photos = lib.items("photo", Some("Camera Roll")).unwrap();
        let old = photos
            .iter()
            .find(|p| p["path"] == Value::from(format!("file://{}", png.display())))
            .unwrap();
        assert_eq!(old["width"], Value::from(8));
        let heic = photos
            .iter()
            .find(|p| p["thumbnailPath"] == Value::from(""))
            .unwrap();
        let id = i32::try_from(heic["id"].try_clone().unwrap()).unwrap();
        assert!(lib.delete(id).unwrap());
        assert_eq!(lib.count("photo"), 1);
    }

    /// A photo whose file cannot be removed keeps its row, so the library
    /// never forgets a picture that is still on disk.
    #[test]
    fn delete_keeps_the_row_when_the_file_cannot_be_removed() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(&pictures).unwrap();
        let photo = pictures.join("a.jpg");
        image::RgbImage::new(32, 32).save(&photo).unwrap();
        let lib =
            Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
        for f in lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
        {
            lib.add(&f).unwrap();
        }
        let id: i32 = lib
            .db
            .query_row(
                "SELECT id FROM media WHERE path = ?",
                [photo.to_str().unwrap()],
                |r| r.get(0),
            )
            .unwrap();
        // Swap the file for a non-empty directory of the same name: remove_file
        // then fails for every user, root included, on Linux and QNX.
        fs::remove_file(&photo).unwrap();
        fs::create_dir(&photo).unwrap();
        fs::write(photo.join("keep"), "x").unwrap();

        assert!(matches!(lib.delete(id), Err(LibraryError::Io { .. })));
        assert_eq!(
            lib.count("photo"),
            1,
            "row dropped although the file is still there"
        );
    }
}
