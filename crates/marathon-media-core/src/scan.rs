//! What a scan finds: the photos and videos under the library's roots,
//! and the album (folder) each belongs to.

use std::path::{Path, PathBuf};
use std::time::UNIX_EPOCH;

/// Photo or video.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Kind {
    Photo,
    Video,
}

impl Kind {
    /// The `type` column's value.
    pub const fn as_str(self) -> &'static str {
        match self {
            Self::Photo => "photo",
            Self::Video => "video",
        }
    }

    /// The kind a `type` column holds; `None` for one this build does not
    /// know.
    pub fn parse(column: &str) -> Option<Self> {
        match column {
            "photo" => Some(Self::Photo),
            "video" => Some(Self::Video),
            _ => None,
        }
    }

    /// The kind of `path`, by its extension; `None` for anything else.
    pub fn of(path: &Path) -> Option<Self> {
        let ext = path.extension()?.to_str()?.to_ascii_lowercase();
        if PHOTOS.contains(&ext.as_str()) {
            Some(Self::Photo)
        } else if VIDEOS.contains(&ext.as_str()) {
            Some(Self::Video)
        } else {
            None
        }
    }
}

const PHOTOS: &[&str] = &["jpg", "jpeg", "png", "gif", "bmp", "webp", "heic", "heif"];
const VIDEOS: &[&str] = &["mp4", "mov", "avi", "mkv", "webm", "m4v", "3gp"];

/// The album of `path`: its folder's name, or "Camera Roll" for files
/// directly in Pictures or DCIM.
pub fn album(path: &Path) -> String {
    match path
        .parent()
        .and_then(Path::file_name)
        .and_then(|n| n.to_str())
    {
        None | Some("" | "Pictures" | "DCIM") => "Camera Roll".to_owned(),
        Some(name) => name.to_owned(),
    }
}

/// A file found by a scan.
#[derive(Clone, Debug)]
pub struct Found {
    pub(crate) path: String,
    pub(crate) kind: Kind,
    pub(crate) timestamp: i64,
}

impl Found {
    /// A file as a scan would report it; for hosts that learn of files
    /// another way (a camera's own writes) and for tests.
    pub fn new(path: impl Into<String>, kind: Kind, timestamp: i64) -> Self {
        Self {
            path: path.into(),
            kind,
            timestamp,
        }
    }

    pub fn path(&self) -> &str {
        &self.path
    }

    pub fn kind(&self) -> Kind {
        self.kind
    }

    /// Modification time, milliseconds since the epoch.
    pub fn timestamp(&self) -> i64 {
        self.timestamp
    }
}

/// The media files under `roots`.
pub fn walk(roots: &[PathBuf]) -> Vec<Found> {
    roots
        .iter()
        .flat_map(|root| walkdir::WalkDir::new(root).into_iter().flatten())
        .filter(|e| e.file_type().is_file())
        .filter_map(|e| {
            let kind = Kind::of(e.path())?;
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
