//! Marathon's photo and video library: the photos and videos under a set
//! of roots, by album (the folder they are in), indexed in SQLite with a
//! thumbnail for each. `marathon-medialibd` serves it on D-Bus on Marathon
//! Linux; apps on QNX link it directly. No D-Bus, inotify or subprocess
//! here: video thumbnails come from a [`VideoThumbnailer`] the host sets.

mod block;
mod edit;
mod page;
mod record;
mod scan;
mod schema;
mod store;
mod thumbs;
mod trash;

use std::collections::HashSet;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use rusqlite::{params, Connection, OptionalExtension};

pub use block::{
    BlockDevice, CBlockDevice, FileDevice, MemoryDevice, SectorRead, SectorWrite, SECTOR,
};
pub use edit::{
    apply_geometry, Crop, CropRect, Develop, Edit, EditError, ExportOptions, Filter, Geometry,
    Look, Recipe, Rotation, EXPOSURE_EV, FILTER_WARMTH, MAX_TILE_PIXELS, MAX_TILE_SIDE,
    NEUTRAL_KELVIN, TILE_SIDE, VIVID_SATURATION,
};
pub use page::{Cursor, Page, Query};
pub use record::{
    id_of, jpeg_size, path_of, Entry, Meta, Mount, RecordKind, RecordStore, MAX_EXTENTS,
    VERSION as RECORD_VERSION,
};
pub use scan::{album, walk, Found, Kind};
pub use store::{DirectoryStore, MemoryStore, Space, Store, RESERVE, STORAGE_FULL, TYPICAL_PHOTO};
pub use thumbs::{decodable, oriented_dimensions, thumb_path, thumbnail};
pub use trash::{Purged, CLOCK_FLOOR_MS, TRASH_DAYS};

/// Why a library call failed.
#[derive(Debug, thiserror::Error)]
#[non_exhaustive]
pub enum LibraryError {
    #[error("media database: {0}")]
    Db(#[from] rusqlite::Error),
    /// A file under the library could not be removed.
    #[error("cannot remove {path}: {source}")]
    Io { path: String, source: io::Error },
    /// The database's folder could not be made.
    #[error("cannot create {path}: {source}")]
    Create { path: String, source: io::Error },
    /// A row's id does not fit the caller's type (D-Bus `i`).
    #[error("media id {0} is out of range")]
    IdRange(i64),
    /// The database was written by a newer build.
    #[error("media database is schema version {found}; this build reads up to {supported}")]
    Schema { found: u32, supported: u32 },
    /// The store has no room even with the trash emptied; nothing that is
    /// kept was deleted. Its message starts with [`STORAGE_FULL`].
    #[error("r1/storage-full: {needed} bytes needed, {free} free with the trash empty")]
    StorageFull { needed: u64, free: u64 },
    /// No item has this id.
    #[error("no media item {0}")]
    NotFound(i64),
    /// The item is a video; only photos can be edited.
    #[error("media item {0} is not a photo")]
    NotAPhoto(i64),
    /// A photo could not be read.
    #[error("cannot read {path}: {source}")]
    Read { path: String, source: io::Error },
    /// A new file could not be made.
    #[error("cannot write {path}: {source}")]
    Write { path: String, source: io::Error },
    /// A photo could not be decoded, or an edit could not be encoded.
    #[error("cannot process image {path}: {source}")]
    Image {
        path: String,
        source: image::ImageError,
    },
    /// An edit could not be applied.
    #[error(transparent)]
    Edit(#[from] EditError),
}

/// The `thumbnail_path` of a file no thumbnail can be made for here: a
/// photo this build cannot decode (HEIC, HEIF), or a video with no
/// [`VideoThumbnailer`]. It is not an empty path, so `reconcile()` does not
/// hand the file back on every scan, until a build that can make one runs;
/// readers see an empty thumbnail path.
const NO_THUMBNAIL: &str = "-";

/// Makes a video's thumbnail: `(source, folder, size)` to the thumbnail's
/// path, `None` if it could not be made.
pub type VideoThumbnailer = Box<dyn Fn(&str, &Path, u32) -> Option<String> + Send>;

/// Whether `path` is certainly not on disk any more; an error other than
/// "not found" (a folder that cannot be read) does not count.
fn is_gone(path: &Path) -> bool {
    fs::symlink_metadata(path).is_err_and(|e| e.kind() == io::ErrorKind::NotFound)
}

/// Whether a stored `thumbnail_path` names a file.
fn is_thumbnail(path: &str) -> bool {
    !path.is_empty() && path != NO_THUMBNAIL
}

/// Removes `path`; one that does not exist is already removed.
fn remove(path: String) -> Result<(), LibraryError> {
    match fs::remove_file(&path) {
        Err(e) if e.kind() != io::ErrorKind::NotFound => Err(LibraryError::Io { path, source: e }),
        _ => Ok(()),
    }
}

/// What `Library::reconcile()` found.
#[derive(Debug)]
pub struct Reconciled {
    /// Files to add, or to give a thumbnail.
    pub todo: Vec<Found>,
    /// Unused thumbnails that could not be removed.
    pub stale: Vec<LibraryError>,
}

/// An album: the photos in one folder.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Album {
    /// The folder's name, as stored; empty for photos with no album.
    pub id: String,
    pub photo_count: i64,
    /// The path of one photo in it.
    pub cover_path: String,
    /// The id of that photo.
    pub cover_id: i64,
    /// Its thumbnail's path; empty when it has none.
    pub cover_thumbnail_path: String,
    /// The newest photo's timestamp, milliseconds since the epoch.
    pub last_modified: i64,
}

/// A photo or video in the library.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Item {
    pub id: i64,
    pub kind: Kind,
    pub path: String,
    /// Empty when there is no thumbnail.
    pub thumbnail_path: String,
    /// As shown (EXIF orientation applied); 0 when unknown.
    pub width: u32,
    pub height: u32,
    /// Milliseconds since the epoch.
    pub timestamp: i64,
    pub album: String,
    pub favourite: bool,
    /// When it went to the trash, milliseconds since the epoch.
    pub trashed_at: Option<i64>,
}

/// The columns `Item::from_row` reads, in its order.
pub(crate) const ITEM_COLUMNS: &str = "id, type, path,
     IIF(thumbnail_path = '-', '', IFNULL(thumbnail_path, '')), width, height, timestamp,
     IFNULL(album, ''), favourite, trashed_at";

impl Item {
    /// When `purge_expired` deletes it: `TRASH_DAYS` after it was
    /// trashed. `None` outside the trash, and for a trash time from before
    /// `CLOCK_FLOOR_MS`, which the first purge after the clock is set
    /// replaces with that purge's time.
    pub fn trash_expires_at_ms(&self) -> Option<i64> {
        self.trashed_at
            .filter(|&t| t >= CLOCK_FLOOR_MS)
            .map(|t| t.saturating_add(trash::TRASH_MS))
    }

    /// An item from a row selected with `ITEM_COLUMNS`, from a query that
    /// keeps to the types this build knows.
    pub(crate) fn from_row(r: &rusqlite::Row<'_>) -> rusqlite::Result<Self> {
        Ok(Self {
            id: r.get(0)?,
            kind: Kind::parse(&r.get::<_, String>(1)?).unwrap_or(Kind::Photo),
            path: r.get(2)?,
            thumbnail_path: r.get(3)?,
            width: r.get(4)?,
            height: r.get(5)?,
            timestamp: r.get(6)?,
            album: r.get(7)?,
            favourite: r.get(8)?,
            trashed_at: r.get(9)?,
        })
    }
}

/// The index: one SQLite database and its thumbnail folder. Calls block;
/// one thread at a time (it is `Send`, not `Sync`).
pub struct Library {
    db: Connection,
    thumbnails: PathBuf,
    size: u32,
    video_thumbnailer: Option<VideoThumbnailer>,
    /// How old an unused thumbnail must be before a scan removes it.
    grace: Duration,
}

impl Library {
    /// Opens (creating if needed) the index at `db`, with thumbnails of
    /// `size` pixels in `thumbnails`.
    pub fn open(db: &Path, thumbnails: PathBuf, size: u32) -> Result<Self, LibraryError> {
        if let Some(dir) = db.parent().filter(|d| !d.as_os_str().is_empty()) {
            fs::create_dir_all(dir).map_err(|source| LibraryError::Create {
                path: dir.to_string_lossy().into_owned(),
                source,
            })?;
        }
        let mut db = Connection::open(db)?;
        schema::wal(&db)?;
        schema::migrate(&mut db)?;
        Ok(Self {
            db,
            thumbnails,
            size,
            video_thumbnailer: None,
            grace: Duration::from_secs(60),
        })
    }

    /// Where thumbnails are kept.
    pub fn thumbnails(&self) -> &Path {
        &self.thumbnails
    }

    /// The thumbnail size, in pixels.
    pub fn size(&self) -> u32 {
        self.size
    }

    /// Lets videos get thumbnails from `make`. Without one they are
    /// indexed with none.
    pub fn set_video_thumbnailer(
        &mut self,
        make: impl Fn(&str, &Path, u32) -> Option<String> + Send + 'static,
    ) {
        self.video_thumbnailer = Some(Box::new(make));
    }

    /// Whether a thumbnail can be made for `path` of `kind` here.
    fn can_thumbnail(&self, path: &Path, kind: Kind) -> bool {
        match kind {
            Kind::Photo => decodable(path),
            Kind::Video => self.video_thumbnailer.is_some(),
        }
    }

    /// The files a scan found that the library does not have, and the
    /// ones without a thumbnail. Rows whose file is gone are dropped; a
    /// file the scan missed but that may still exist (an unreadable folder)
    /// keeps its row. Thumbnails no row uses are then removed; one that
    /// cannot be removed is reported in `Reconciled::stale` and tried again
    /// on the next scan.
    pub fn reconcile(&self, found: Vec<Found>) -> Result<Reconciled, LibraryError> {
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
        // Rows marked NO_THUMBNAIL come back once one can be made, and
        // rows not yet measured with orientation applied come back to be.
        let redo: HashSet<String> = self
            .db
            .prepare(
                "SELECT path, IIF(measured, IFNULL(thumbnail_path, ''), ''), type FROM media
                 WHERE IFNULL(thumbnail_path, '') IN ('', ?1) OR NOT measured",
            )?
            .query_map([NO_THUMBNAIL], |r| {
                Ok((
                    r.get::<_, String>(0)?,
                    r.get::<_, String>(1)?,
                    r.get::<_, String>(2)?,
                ))
            })?
            .filter_map(|row| match row {
                Ok((path, thumb, kind)) => {
                    // A row of a type this build does not know is left alone.
                    let kind = Kind::parse(&kind)?;
                    (thumb.is_empty() || self.can_thumbnail(Path::new(&path), kind))
                        .then_some(Ok(path))
                }
                Err(e) => Some(Err(e)),
            })
            .collect::<rusqlite::Result<_>>()?;
        let todo = found
            .into_iter()
            .filter(|f| !known.contains(f.path.as_str()) || redo.contains(&f.path))
            .collect();
        Ok(Reconciled { todo, stale })
    }

    /// Removes thumbnails no row refers to: those of files gone from the
    /// library, and those of sizes or versions no longer made. A file
    /// written within `grace` (a minute) is left, as a host may have just
    /// made it for a caller with [`thumbnail`].
    fn sweep_thumbnails(&self) -> Result<Vec<LibraryError>, LibraryError> {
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
            let unused = thumbs::is_thumb_name(&entry.file_name().to_string_lossy())
                && !used.contains(&path);
            let old = entry
                .metadata()
                .and_then(|m| m.modified())
                .is_ok_and(|t| t <= recent);
            if unused && old {
                if let Err(e) = remove(path) {
                    stale.push(e);
                }
            }
        }
        Ok(stale)
    }

    /// Adds or completes a file's row; whether it is new.
    pub fn add(&self, f: &Found) -> Result<bool, LibraryError> {
        let path = Path::new(&f.path);
        // None: a photo that should have measured and did not (unreadable
        // now); an existing row keeps the size it had.
        let mut size = Some((0, 0));
        let thumb = if !self.can_thumbnail(path, f.kind) {
            NO_THUMBNAIL.to_owned()
        } else if f.kind == Kind::Photo {
            size = oriented_dimensions(path);
            thumbnail(&f.path, &self.thumbnails, self.size).unwrap_or_default()
        } else {
            self.video_thumbnailer
                .as_ref()
                .and_then(|make| make(&f.path, &self.thumbnails, self.size))
                .unwrap_or_default()
        };
        let measured = size.is_some();
        let (width, height) = size.unwrap_or_default();
        let added = self.db.execute(
            "INSERT OR IGNORE INTO media (path, type, album, timestamp, width, height, thumbnail_path, measured)
             VALUES (?, ?, ?, ?, ?, ?, ?, 1)",
            params![f.path, f.kind.as_str(), album(path), f.timestamp, width, height, thumb],
        )? > 0;
        if !added {
            // A thumbnail that failed, or cannot be made here any more,
            // keeps the row's old one; a failed measurement keeps its size.
            self.db.execute(
                "UPDATE media SET
                     thumbnail_path = IIF(?1 = '' OR (?1 = ?6 AND IFNULL(thumbnail_path, '') NOT IN ('', ?6)),
                                          thumbnail_path, ?1),
                     width = IIF(?5, ?2, width), height = IIF(?5, ?3, height), measured = 1
                 WHERE path = ?4",
                params![thumb, width, height, f.path, measured, NO_THUMBNAIL],
            )?;
        }
        Ok(added)
    }

    /// The albums of photos, the one with the newest photo first.
    pub fn albums(&self) -> Result<Vec<Album>, LibraryError> {
        let mut query = self.db.prepare(
            "SELECT a.album, a.n, a.cover, m.id,
                    IIF(m.thumbnail_path = '-', '', IFNULL(m.thumbnail_path, '')), a.last
             FROM (SELECT album, COUNT(*) AS n, MIN(path) AS cover, MAX(timestamp) AS last
                   FROM media WHERE type = 'photo' AND trashed_at IS NULL GROUP BY album) AS a
             JOIN media AS m ON m.path = a.cover
             ORDER BY a.last DESC",
        )?;
        let rows = query.query_map([], |r| {
            Ok(Album {
                id: r.get::<_, Option<String>>(0)?.unwrap_or_default(),
                photo_count: r.get(1)?,
                cover_path: r.get(2)?,
                cover_id: r.get(3)?,
                cover_thumbnail_path: r.get(4)?,
                last_modified: r.get(5)?,
            })
        })?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// How many files of `kind` the library has, not counting the trash.
    pub fn count(&self, kind: Kind) -> Result<i64, LibraryError> {
        Ok(self.db.query_row(
            "SELECT COUNT(*) FROM media WHERE type = ? AND trashed_at IS NULL",
            [kind.as_str()],
            |r| r.get(0),
        )?)
    }

    /// Item `id`, in the trash or not; `None` if there is none.
    pub fn item(&self, id: i64) -> Result<Option<Item>, LibraryError> {
        Ok(self
            .db
            .query_row(
                &format!("SELECT {ITEM_COLUMNS} FROM media WHERE id = ?"),
                [id],
                Item::from_row,
            )
            .optional()?)
    }

    /// Files of `kind` (of `album`, or all), newest first, not counting
    /// the trash.
    pub fn items(&self, kind: Kind, album: Option<&str>) -> Result<Vec<Item>, LibraryError> {
        let mut query = self.db.prepare(&format!(
            "SELECT {ITEM_COLUMNS} FROM media
             WHERE type = ?1 AND (?2 IS NULL OR album = ?2) AND trashed_at IS NULL
             ORDER BY timestamp DESC"
        ))?;
        let rows = query.query_map(params![kind.as_str(), album], Item::from_row)?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// Deletes the file, its thumbnail and its row; whether there was such
    /// a row. A file that is already gone counts as removed; any other
    /// removal failure is returned and the row stays, so the library still
    /// lists what is on disk.
    pub fn delete(&self, id: i64) -> Result<bool, LibraryError> {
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

#[cfg(test)]
mod record_tests;
#[cfg(test)]
#[allow(dead_code, reason = "test fixture: only the writers are used")]
mod record_v1;
#[cfg(test)]
mod tests;
