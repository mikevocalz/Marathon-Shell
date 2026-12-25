//! Where photo files live, and how full it is. The index (SQLite, the
//! thumbnails) stays in [`Library`]; a [`Store`] holds the files a camera
//! writes. [`Library::import`] makes room by emptying the trash, oldest
//! first, and never touches a photo that is not in the trash.

use std::collections::HashMap;
use std::ffi::CString;
use std::fs;
use std::io;
use std::os::unix::ffi::OsStrExt;
use std::path::{Path, PathBuf};

use rusqlite::params;
use walkdir::WalkDir;

use crate::{is_thumbnail, remove, Found, Kind, Library, LibraryError};

/// The stable code of [`LibraryError::StorageFull`], the same across the
/// C ABI (the start of the `MMC_FULL` message).
pub const STORAGE_FULL: &str = "r1/storage-full";

/// How full a store is.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Space {
    /// Bytes its files use.
    pub used: u64,
    /// Bytes it may use in all: `used` plus what is free.
    pub total: u64,
    /// How many files it holds.
    pub files: u64,
}

impl Space {
    pub fn free(&self) -> u64 {
        self.total.saturating_sub(self.used)
    }

    /// Photos of the store's average size that still fit; `None` while it
    /// holds nothing to average.
    pub fn photos_remaining(&self) -> Option<u64> {
        let average = self.used.checked_div(self.files)?.max(1);
        Some(self.free() / average)
    }
}

/// Holds the files a library indexes.
pub trait Store: Send {
    /// How full it is now.
    fn space(&self) -> Result<Space, LibraryError>;
    /// Writes a new file named `name`; its path, which the library indexes.
    fn write(&mut self, name: &str, bytes: &[u8]) -> Result<PathBuf, LibraryError>;
    /// Removes the file at `path`; one that is not there is already removed.
    fn remove(&mut self, path: &Path) -> Result<(), LibraryError>;
    /// The size of the file at `path`; `None` if it is not there.
    fn len(&self, path: &Path) -> Option<u64>;
}

/// Files in a folder on disk: what medialibd and the camera use today.
/// New files go in `dir`; the total is what the filesystem has free plus
/// what `dir` uses, capped at `budget` when there is one.
pub struct DirectoryStore {
    dir: PathBuf,
    budget: Option<u64>,
}

impl DirectoryStore {
    pub fn new(dir: PathBuf, budget: Option<u64>) -> Self {
        Self { dir, budget }
    }
}

/// Bytes free to an unprivileged user on the filesystem holding `dir`.
fn available(dir: &Path) -> Result<u64, LibraryError> {
    let io_error = |source| LibraryError::Io {
        path: dir.to_string_lossy().into_owned(),
        source,
    };
    let c = CString::new(dir.as_os_str().as_bytes())
        .map_err(|e| io_error(io::Error::new(io::ErrorKind::InvalidInput, e)))?;
    // SAFETY: an all-zero statvfs is a valid value of the plain C struct.
    let mut stat: libc::statvfs = unsafe { std::mem::zeroed() };
    // SAFETY: `c` is NUL-terminated and `stat` is a valid, writable statvfs.
    if unsafe { libc::statvfs(c.as_ptr(), &raw mut stat) } != 0 {
        return Err(io_error(io::Error::last_os_error()));
    }
    #[allow(clippy::useless_conversion, reason = "the field types differ per OS")]
    Ok(u64::from(stat.f_bavail).saturating_mul(u64::from(stat.f_frsize)))
}

impl Store for DirectoryStore {
    fn space(&self) -> Result<Space, LibraryError> {
        let (mut used, mut files) = (0_u64, 0_u64);
        if self.dir.exists() {
            for entry in WalkDir::new(&self.dir).into_iter().filter_map(Result::ok) {
                if let Some(meta) = entry.metadata().ok().filter(std::fs::Metadata::is_file) {
                    used += meta.len();
                    files += 1;
                }
            }
        }
        let fs_total = used.saturating_add(available(
            self.dir
                .ancestors()
                .find(|d| d.exists())
                .unwrap_or(&self.dir),
        )?);
        let total = self.budget.map_or(fs_total, |b| b.min(fs_total));
        Ok(Space { used, total, files })
    }

    fn write(&mut self, name: &str, bytes: &[u8]) -> Result<PathBuf, LibraryError> {
        let create = |source| LibraryError::Create {
            path: self.dir.to_string_lossy().into_owned(),
            source,
        };
        fs::create_dir_all(&self.dir).map_err(create)?;
        let path = self.dir.join(name);
        // create_new: a camera never overwrites a photo it already took.
        fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .and_then(|mut f| io::Write::write_all(&mut f, bytes))
            .map_err(|source| LibraryError::Io {
                path: path.to_string_lossy().into_owned(),
                source,
            })?;
        Ok(path)
    }

    fn remove(&mut self, path: &Path) -> Result<(), LibraryError> {
        remove(path.to_string_lossy().into_owned())
    }

    fn len(&self, path: &Path) -> Option<u64> {
        fs::metadata(path)
            .ok()
            .filter(fs::Metadata::is_file)
            .map(|m| m.len())
    }
}

/// Files in memory with a fixed total: for tests of what a full store does.
#[derive(Debug)]
pub struct MemoryStore {
    total: u64,
    files: HashMap<PathBuf, Vec<u8>>,
}

impl MemoryStore {
    pub fn new(total: u64) -> Self {
        Self {
            total,
            files: HashMap::new(),
        }
    }

    pub fn contains(&self, path: &Path) -> bool {
        self.files.contains_key(path)
    }
}

impl Store for MemoryStore {
    fn space(&self) -> Result<Space, LibraryError> {
        let used = self.files.values().map(|f| f.len() as u64).sum();
        Ok(Space {
            used,
            total: self.total,
            files: self.files.len() as u64,
        })
    }

    fn write(&mut self, name: &str, bytes: &[u8]) -> Result<PathBuf, LibraryError> {
        let space = self.space()?;
        if bytes.len() as u64 > space.free() {
            return Err(LibraryError::StorageFull {
                needed: bytes.len() as u64,
                free: space.free(),
            });
        }
        let path = Path::new("/memory").join(name);
        if self.files.contains_key(&path) {
            return Err(LibraryError::Io {
                path: path.to_string_lossy().into_owned(),
                source: io::ErrorKind::AlreadyExists.into(),
            });
        }
        self.files.insert(path.clone(), bytes.to_vec());
        Ok(path)
    }

    fn remove(&mut self, path: &Path) -> Result<(), LibraryError> {
        self.files.remove(path);
        Ok(())
    }

    fn len(&self, path: &Path) -> Option<u64> {
        self.files.get(path).map(|f| f.len() as u64)
    }
}

impl Library {
    /// Writes a new photo or video into `store` as `name` and indexes it;
    /// its id. When the store lacks room, trashed items are deleted,
    /// longest in the trash first, until it fits. Nothing outside the
    /// trash is ever deleted: if emptying the trash is not enough, this
    /// fails with [`LibraryError::StorageFull`] and writes nothing.
    pub fn import(
        &self,
        store: &mut dyn Store,
        name: &str,
        bytes: &[u8],
        kind: Kind,
        timestamp: i64,
    ) -> Result<i64, LibraryError> {
        let needed = bytes.len() as u64;
        let free = store.space()?.free();
        if free < needed {
            // Plan first: delete only if the trash frees enough, so a
            // photo too big for the store does not empty the trash for
            // nothing.
            let mut oldest = self.db.prepare(
                "SELECT id, path, thumbnail_path FROM media
                 WHERE trashed_at IS NOT NULL ORDER BY trashed_at, id",
            )?;
            let mut plan = Vec::new();
            let mut freed = free;
            for row in oldest.query_map([], |r| {
                Ok((
                    r.get::<_, i64>(0)?,
                    r.get::<_, String>(1)?,
                    r.get::<_, Option<String>>(2)?,
                ))
            })? {
                if freed >= needed {
                    break;
                }
                let row = row?;
                freed = freed.saturating_add(store.len(Path::new(&row.1)).unwrap_or(0));
                plan.push(row);
            }
            if freed < needed {
                return Err(LibraryError::StorageFull {
                    needed,
                    free: freed,
                });
            }
            for (id, path, thumb) in plan {
                store.remove(Path::new(&path))?;
                if let Some(thumb) = thumb.filter(|t| is_thumbnail(t)) {
                    remove(thumb)?;
                }
                self.db
                    .execute("DELETE FROM media WHERE id = ?", params![id])?;
            }
        }
        let path = store.write(name, bytes)?;
        let path = path.to_string_lossy().into_owned();
        self.add(&Found::new(path.clone(), kind, timestamp))?;
        Ok(self
            .db
            .query_row("SELECT id FROM media WHERE path = ?", [path], |r| r.get(0))?)
    }
}
