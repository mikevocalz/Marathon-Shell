//! The library, from `marathon-media-core`, in `MediaLibrary1`'s terms:
//! rows as `a{sv}` dictionaries with `file://` URLs, and video thumbnails
//! made by ffmpeg.

use std::fs;
use std::path::Path;
use std::process::{Command, Stdio};

use marathon_media_core::Album;
pub use marathon_media_core::{
    thumb_path, thumbnail, walk, Cursor, Item, Kind, Library, LibraryError, Purged, Query,
    TRASH_DAYS,
};
use zbus::Variant as Value;

pub type Row = std::collections::HashMap<&'static str, Value<'static>>;

fn url(path: &str) -> String {
    if path.is_empty() {
        String::new()
    } else {
        format!("file://{path}")
    }
}

/// D-Bus sizes and counts are `i`: values past `i32` (never seen in
/// practice) saturate rather than wrap.
fn int(n: impl TryInto<i32>) -> i32 {
    n.try_into().unwrap_or(i32::MAX)
}

/// An album as `Albums` reports it.
pub fn album_row(a: &Album) -> Row {
    Row::from([
        (
            "name",
            Value::from(if a.id.is_empty() {
                "All Photos".to_owned()
            } else {
                a.id.clone()
            }),
        ),
        ("id", Value::from(a.id.clone())),
        ("photoCount", Value::from(int(a.photo_count))),
        ("coverPath", Value::from(a.cover_path.clone())),
        ("lastModified", Value::from(a.last_modified)),
    ])
}

/// An item as `GetPhotos`, `GetAllPhotos` and `GetVideos` report it.
/// Photos carry their size, and their album when the call was not for one
/// album.
/// An id past `i32` is an error, as it was before the core: two rows must
/// never share an id.
pub fn item_row(item: &Item, with_album: bool) -> Result<Row, LibraryError> {
    let Ok(id) = i32::try_from(item.id) else {
        return Err(LibraryError::IdRange(item.id));
    };
    let mut row = Row::from([
        ("id", Value::from(id)),
        ("path", Value::from(url(&item.path))),
        ("thumbnailPath", Value::from(url(&item.thumbnail_path))),
        ("timestamp", Value::from(item.timestamp)),
    ]);
    if item.kind == Kind::Photo {
        row.insert("width", Value::from(int(item.width)));
        row.insert("height", Value::from(int(item.height)));
        if with_album {
            row.insert("album", Value::from(item.album.clone()));
        }
    }
    Ok(row)
}

/// An item as `MediaLibrary2` reports it: `MediaLibrary1`'s keys with the
/// album always, plus `type` ("photo" or "video"), `favourite`, and for
/// items in the trash `trashedAt` (milliseconds since the epoch).
pub fn item_row2(item: &Item) -> Result<Row, LibraryError> {
    let mut row = item_row(item, true)?;
    row.insert("album", Value::from(item.album.clone()));
    row.insert("type", Value::from(item.kind.as_str()));
    row.insert("favourite", Value::from(item.favourite));
    if let Some(at) = item.trashed_at {
        row.insert("trashedAt", Value::from(at));
    }
    Ok(row)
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

#[cfg(test)]
#[allow(clippy::unwrap_used, reason = "tests")]
mod tests {
    use super::*;

    /// The rows keep `MediaLibrary1`'s keys and types: `file://` URLs, an
    /// empty URL for no thumbnail, `i` ids and sizes, `x` timestamps.
    #[test]
    fn rows_keep_the_media_library1_shape() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(pictures.join("Trip")).unwrap();
        image::RgbImage::new(40, 30)
            .save(pictures.join("Trip/a.jpg"))
            .unwrap();
        fs::write(pictures.join("b.heic"), "x").unwrap();
        let lib =
            Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 16).unwrap();
        for f in lib
            .reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
        {
            lib.add(&f).unwrap();
        }
        let items = lib.items(Kind::Photo, None).unwrap();
        let jpeg = items.iter().find(|i| i.album == "Trip").unwrap();
        let row = item_row(jpeg, true).unwrap();
        let mut keys: Vec<_> = row.keys().copied().collect();
        keys.sort_unstable();
        assert_eq!(
            keys,
            [
                "album",
                "height",
                "id",
                "path",
                "thumbnailPath",
                "timestamp",
                "width"
            ]
        );
        assert_eq!(row["width"], Value::from(40_i32));
        assert_eq!(row["album"], Value::from("Trip"));
        assert!(String::try_from(row["path"].try_clone().unwrap())
            .unwrap()
            .starts_with("file:///"));
        assert!(String::try_from(row["thumbnailPath"].try_clone().unwrap())
            .unwrap()
            .starts_with("file:///"));
        assert!(matches!(row["id"], Value::I32(_)));
        assert!(matches!(row["timestamp"], Value::I64(_)));
        assert!(!item_row(jpeg, false).unwrap().contains_key("album"));

        let heic = items.iter().find(|i| i.album == "Camera Roll").unwrap();
        assert_eq!(
            item_row(heic, true).unwrap()["thumbnailPath"],
            Value::from("")
        );

        let albums = lib.albums().unwrap();
        let trip = album_row(albums.iter().find(|a| a.id == "Trip").unwrap());
        assert_eq!(trip["name"], Value::from("Trip"));
        assert_eq!(trip["photoCount"], Value::from(1_i32));
        assert!(matches!(trip["lastModified"], Value::I64(_)));
    }
}
