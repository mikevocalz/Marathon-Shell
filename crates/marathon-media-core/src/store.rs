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

use rusqlite::{params, TransactionBehavior};
use walkdir::WalkDir;

use crate::{is_thumbnail, remove, Found, Kind, Library, LibraryError};

/// The stable code of [`LibraryError::StorageFull`], the same across the
/// C ABI (the start of the `MMC_FULL` message).
pub const STORAGE_FULL: &str = "r1/storage-full";

/// Headroom a store keeps free so one more frame always fits: R1's
/// largest q85 frame measured 121 KB. A store is full when,
/// with the trash emptied, less than this is free.
pub const RESERVE: u64 = 128 * 1024;

/// R1's mean q85 frame, 69 KB as measured: the size a store estimates by
/// before it holds anything to average.
pub const TYPICAL_PHOTO: u64 = 69_000;

/// How full a store is.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Space {
    /// Bytes its files use.
    pub used: u64,
    /// Bytes it may use in all: `used` plus what is free.
    pub total: u64,
    /// How many files it holds.
    pub files: u64,
    /// Bytes it keeps free; see [`RESERVE`].
    pub reserve: u64,
}

impl Space {
    pub fn free(&self) -> u64 {
        self.total.saturating_sub(self.used)
    }

    /// Less than the reserve is free.
    pub fn is_full(&self) -> bool {
        self.free() < self.reserve
    }

    /// An estimate of how many more photos fit: the space above the
    /// reserve over the mean size of the files held, or over
    /// [`TYPICAL_PHOTO`] while there are none. Photos vary in size, so
    /// this is never an exact count.
    pub fn photos_remaining_estimate(&self) -> u64 {
        let mean = self.used.checked_div(self.files).unwrap_or(TYPICAL_PHOTO);
        self.free().saturating_sub(self.reserve) / mean.max(1)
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
    /// The size of the file at `path`; `None` if it is not there or not
    /// in this store (removing it would free nothing here).
    fn len(&self, path: &Path) -> Option<u64>;
    /// Whether a new file of `len` bytes would find room once the files
    /// at `removing` are gone. By default, whether that much is free; a
    /// store whose free space can be in pieces too small to use says no
    /// when it is.
    fn can_place(&self, len: u64, removing: &[&Path]) -> bool {
        let freed: u64 = removing.iter().filter_map(|p| self.len(p)).sum();
        self.space()
            .is_ok_and(|s| s.free().saturating_add(freed) >= len)
    }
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
            for entry in WalkDir::new(&self.dir) {
                let entry = entry.map_err(|e| LibraryError::Io {
                    path: e.path().unwrap_or(&self.dir).to_string_lossy().into_owned(),
                    source: e.into(),
                })?;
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
        Ok(Space {
            used,
            total,
            files,
            reserve: RESERVE,
        })
    }

    fn write(&mut self, name: &str, bytes: &[u8]) -> Result<PathBuf, LibraryError> {
        let create = |source| LibraryError::Create {
            path: self.dir.to_string_lossy().into_owned(),
            source,
        };
        fs::create_dir_all(&self.dir).map_err(create)?;
        let path = self.dir.join(name);
        // create_new: a camera never overwrites a photo it already took.
        let mut file = fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .map_err(|source| LibraryError::Io {
                path: path.to_string_lossy().into_owned(),
                source,
            })?;
        if let Err(source) = io::Write::write_all(&mut file, bytes).and_then(|()| file.sync_all()) {
            drop(file);
            // Our own partial file: nothing else could have it.
            fs::remove_file(&path).ok();
            return Err(if source.kind() == io::ErrorKind::StorageFull {
                LibraryError::StorageFull {
                    needed: bytes.len() as u64,
                    free: 0,
                }
            } else {
                LibraryError::Io {
                    path: path.to_string_lossy().into_owned(),
                    source,
                }
            });
        }
        Ok(path)
    }

    fn remove(&mut self, path: &Path) -> Result<(), LibraryError> {
        remove(path.to_string_lossy().into_owned())
    }

    fn len(&self, path: &Path) -> Option<u64> {
        if !path.starts_with(&self.dir) {
            return None;
        }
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
    reserve: u64,
    files: HashMap<PathBuf, Vec<u8>>,
}

impl MemoryStore {
    /// `total` bytes, keeping [`RESERVE`] free.
    pub fn new(total: u64) -> Self {
        Self::with_reserve(total, RESERVE)
    }

    /// `total` bytes, keeping `reserve` free.
    pub fn with_reserve(total: u64, reserve: u64) -> Self {
        Self {
            total,
            reserve,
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
            reserve: self.reserve,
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
    /// its id. It needs the store's reserve free, or the file's size if
    /// larger, and room the file can be written into
    /// ([`Store::can_place`]). When either is missing, trashed items are
    /// deleted, longest in the trash first, until both hold. Nothing
    /// outside the trash is ever deleted: if emptying the trash is not
    /// enough, the store is full and this fails with
    /// [`LibraryError::StorageFull`], writing nothing.
    pub fn import(
        &self,
        store: &mut dyn Store,
        name: &str,
        bytes: &[u8],
        kind: Kind,
        timestamp: i64,
    ) -> Result<i64, LibraryError> {
        let space = store.space()?;
        let len = bytes.len() as u64;
        let needed = len.max(space.reserve);
        let free = space.free();
        if free < needed || !store.can_place(len, &[]) {
            self.evict(store, needed, free, len)?;
            let free = store.space()?.free();
            if free < needed || !store.can_place(len, &[]) {
                return Err(LibraryError::StorageFull { needed, free });
            }
        }
        let path = store.write(name, bytes)?;
        let path = path.to_string_lossy().into_owned();
        self.add(&Found::new(path.clone(), kind, timestamp))?;
        Ok(self
            .db
            .query_row("SELECT id FROM media WHERE path = ?", [path], |r| r.get(0))?)
    }

    /// Deletes trashed items in `store`, longest in the trash first, until
    /// `needed` bytes are free and a file of `len` bytes can be placed;
    /// deletes nothing if the whole trash is not enough. Rows go first, in one transaction that re-checks each is
    /// still trashed, so an item restored meanwhile is never touched; then
    /// the files. A file that cannot be removed is found again by the next
    /// scan, as a kept photo, rather than lost.
    fn evict(
        &self,
        store: &mut dyn Store,
        needed: u64,
        free: u64,
        len: u64,
    ) -> Result<(), LibraryError> {
        let tx = rusqlite::Transaction::new_unchecked(&self.db, TransactionBehavior::Immediate)?;
        let mut plan: Vec<(i64, String, Option<String>)> = Vec::new();
        let mut freed = free;
        let room = |plan: &[(i64, String, Option<String>)], freed: u64| {
            let paths: Vec<&Path> = plan.iter().map(|p| Path::new(&p.1)).collect();
            freed >= needed && store.can_place(len, &paths)
        };
        {
            let mut oldest = tx.prepare(
                "SELECT id, path, thumbnail_path FROM media
                 WHERE trashed_at IS NOT NULL ORDER BY trashed_at, id",
            )?;
            let mut rows = oldest.query([])?;
            while !room(&plan, freed) {
                let Some(row) = rows.next()? else { break };
                let (id, path, thumb): (i64, String, Option<String>) =
                    (row.get(0)?, row.get(1)?, row.get(2)?);
                // Files elsewhere (another root, already gone) free nothing here.
                let Some(len) = store.len(Path::new(&path)) else {
                    continue;
                };
                freed = freed.saturating_add(len);
                plan.push((id, path, thumb));
            }
        }
        if !room(&plan, freed) {
            return Err(LibraryError::StorageFull {
                needed,
                free: freed,
            });
        }
        let mut gone = Vec::with_capacity(plan.len());
        for (id, path, thumb) in plan {
            if tx.execute(
                "DELETE FROM media WHERE id = ? AND trashed_at IS NOT NULL",
                params![id],
            )? > 0
            {
                gone.push((path, thumb));
            }
        }
        tx.commit()?;
        for (path, thumb) in gone {
            // ponytail: a failed unlink is left for the next scan to find.
            store.remove(Path::new(&path)).ok();
            if let Some(thumb) = thumb.filter(|t| is_thumbnail(t)) {
                remove(thumb).ok();
            }
        }
        Ok(())
    }
}
