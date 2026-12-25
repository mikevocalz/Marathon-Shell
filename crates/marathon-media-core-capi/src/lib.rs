//! C ABI v1 of `marathon-media-core`: `include/marathon_media_core.h`, in
//! the style of nitro-forge's `nf-sys`. Libraries are `int64` handles in a
//! process-wide registry, never reused, so a stale or repeated close is
//! harmless. Inputs are borrowed for the call; every allocation handed out
//! is freed once by its paired `mmc_free_*`. Every entry point runs inside
//! `catch_unwind`: a panic closes that library and returns `MMC_PANIC`.

#[cfg(panic = "abort")]
compile_error!(
    "marathon-media-core-capi needs panic = \"unwind\" for its boundary guards: \
     build it with --profile release-unwind (or dev)"
);

use std::collections::HashMap;
use std::ffi::{c_char, CString};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicI64, AtomicU32, Ordering};
use std::sync::{Arc, Mutex, MutexGuard, OnceLock, PoisonError};

use marathon_media_core::{
    walk, CropRect, Cursor, DirectoryStore, Edit, EditError, ExportOptions, Filter, Item, Kind,
    Library, LibraryError, Query, Recipe, Store, STORAGE_FULL, TRASH_DAYS,
};
use rusqlite::ErrorCode;

pub const MMC_OK: i32 = 0;
pub const MMC_NOT_FOUND: i32 = 1;
pub const MMC_INVALID: i32 = 2;
pub const MMC_IO: i32 = 3;
pub const MMC_DB: i32 = 4;
pub const MMC_FULL: i32 = 5;
pub const MMC_UNSUPPORTED: i32 = 6;
pub const MMC_CANCELLED: i32 = 7;
pub const MMC_CLOSED: i32 = 8;
pub const MMC_PANIC: i32 = 9;
pub const MMC_BUSY: i32 = 10;

pub const MMC_FAVOURITE: u32 = 1 << 0;
pub const MMC_TRASHED: u32 = 1 << 1;

/// The most items one page holds.
const MAX_PAGE: u32 = 512;

pub type MmcLibrary = i64;

#[repr(C)]
#[derive(Debug)]
pub struct MmcError {
    pub status: i32,
    pub message: *mut c_char,
}

#[repr(C)]
#[derive(Debug)]
pub struct MmcBytes {
    pub ptr: *mut u8,
    pub len: usize,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct MmcStr {
    pub ptr: *const u8,
    pub len: usize,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MmcItem {
    pub id: i64,
    pub taken_ms: i64,
    pub trashed_ms: i64,
    pub width: u32,
    pub height: u32,
    pub flags: u32,
    pub path_off: u32,
    pub path_len: u32,
    pub thumb_off: u32,
    pub thumb_len: u32,
    pub album_off: u32,
    pub album_len: u32,
    pub kind: u8,
    pub reserved: [u8; 3],
    pub trash_expires_at_ms: i64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MmcCursor {
    pub key: i64,
    pub id: i64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct MmcQuery {
    pub album: MmcStr,
    pub after: MmcCursor,
    pub kinds: u32,
    pub limit: u32,
    pub has_album: u8,
    pub favourites: u8,
    pub trashed: u8,
    pub reserved: [u8; 5],
}

#[repr(C)]
#[derive(Debug)]
pub struct MmcPage {
    pub items: *mut MmcItem,
    pub count: usize,
    pub strings: MmcBytes,
    pub next: MmcCursor,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct MmcConfig {
    pub db_path: MmcStr,
    pub thumb_dir: MmcStr,
    pub roots: *const MmcStr,
    pub root_count: usize,
    pub thumb_px: u32,
    pub store: u8,
    pub reserved: [u8; 3],
    pub capacity_bytes: u64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MmcCapacity {
    pub used_bytes: u64,
    pub total_bytes: u64,
    pub photos_remaining: i64,
    pub trash_days: u32,
    pub reserved: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MmcCropRect {
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MmcEditRecipe {
    pub crop: MmcCropRect,
    pub exposure: f64,
    pub contrast: f64,
    pub warmth: f64,
    pub rotation_quarter_turns: u8,
    pub flipped: u8,
    pub has_crop: u8,
    pub filter: u8,
    pub reserved: [u8; 4],
}

/// Cancellation and progress for one long call.
#[derive(Debug, Default)]
pub struct MmcTask {
    cancelled: AtomicBool,
    /// `f32` bits of a 0..1 fraction.
    progress: AtomicU32,
}

/// Why a call failed: a status and what to tell the caller.
struct Fail(i32, String);

impl From<LibraryError> for Fail {
    fn from(e: LibraryError) -> Self {
        let status = match &e {
            LibraryError::Db(rusqlite::Error::SqliteFailure(f, _))
                if matches!(f.code, ErrorCode::DatabaseBusy | ErrorCode::DatabaseLocked) =>
            {
                MMC_BUSY
            }
            LibraryError::Db(rusqlite::Error::SqliteFailure(f, _))
                if f.code == ErrorCode::DiskFull =>
            {
                MMC_FULL
            }
            LibraryError::Db(_) => MMC_DB,
            LibraryError::Io { source, .. } | LibraryError::Create { source, .. }
                if source.kind() == std::io::ErrorKind::StorageFull =>
            {
                MMC_FULL
            }
            LibraryError::Write { source, .. }
                if source.kind() == std::io::ErrorKind::StorageFull =>
            {
                MMC_FULL
            }
            LibraryError::StorageFull { .. } => MMC_FULL,
            LibraryError::Schema { .. } => MMC_UNSUPPORTED,
            LibraryError::NotFound(_) => MMC_NOT_FOUND,
            LibraryError::IdRange(_)
            | LibraryError::NotAPhoto(_)
            | LibraryError::Edit(
                EditError::Recipe(_)
                | EditError::CropOutOfRange { .. }
                | EditError::PreviewSize
                | EditError::Quality(_)
                | EditError::ExportSize,
            ) => MMC_INVALID,
            _ => MMC_IO,
        };
        let message = e.to_string();
        // Every MMC_FULL message starts with the stable code.
        if status == MMC_FULL && !message.starts_with(STORAGE_FULL) {
            return Self(status, format!("{STORAGE_FULL}: {message}"));
        }
        Self(status, message)
    }
}

fn invalid(what: impl Into<String>) -> Fail {
    Fail(MMC_INVALID, what.into())
}

/// The next library handle; never reused.
static NEXT_LIBRARY: AtomicI64 = AtomicI64::new(1);

struct Handle {
    /// `None` once closed: a call that was waiting for the lock then
    /// finds it closed instead of using a library its caller let go of.
    library: Mutex<Option<Library>>,
    /// Set by `mmc_close` before it waits for the lock: a scan, which
    /// would otherwise take the lock straight back, stops at its next item.
    closing: AtomicBool,
    roots: Vec<PathBuf>,
    /// Where `mmc_import` writes: the first root. Locked after `library`.
    store: Option<Mutex<DirectoryStore>>,
}

impl Handle {
    /// Runs `f` on the library under its lock. A poisoned lock means a
    /// call panicked inside it; that library counts as closed.
    fn locked<T>(
        &self,
        lib: MmcLibrary,
        f: impl FnOnce(&Library) -> Result<T, Fail>,
    ) -> Result<T, Fail> {
        let Ok(guard) = self.library.lock() else {
            return Err(closed(lib));
        };
        f(guard.as_ref().ok_or_else(|| closed(lib))?)
    }
}

fn closed(lib: MmcLibrary) -> Fail {
    Fail(MMC_CLOSED, format!("library {lib} is not open"))
}

fn registry() -> MutexGuard<'static, HashMap<MmcLibrary, Arc<Handle>>> {
    static REGISTRY: OnceLock<Mutex<HashMap<MmcLibrary, Arc<Handle>>>> = OnceLock::new();
    REGISTRY
        .get_or_init(Mutex::default)
        .lock()
        // A panic never happens while this lock is held (insert, get and
        // remove only), but recover rather than panic across the boundary.
        .unwrap_or_else(PoisonError::into_inner)
}

fn handle(lib: MmcLibrary) -> Result<Arc<Handle>, Fail> {
    registry().get(&lib).cloned().ok_or_else(|| closed(lib))
}

/// Runs `f`, catching a panic, and leaves the outcome in `err`. A panic
/// closes `closes`, whose state can no longer be trusted.
fn run(
    err: *mut MmcError,
    closes: Option<MmcLibrary>,
    f: impl FnOnce() -> Result<(), Fail>,
) -> i32 {
    let outcome = catch_unwind(AssertUnwindSafe(f)).unwrap_or_else(|_| {
        if let Some(lib) = closes {
            // Dropped after the registry lock is released.
            let removed = registry().remove(&lib);
            drop(removed);
        }
        Err(Fail(
            MMC_PANIC,
            "media core panicked; library closed".into(),
        ))
    });
    let (status, message) = match outcome {
        Ok(()) => (MMC_OK, None),
        Err(Fail(status, message)) => (status, Some(message)),
    };
    // SAFETY: `err` is NULL or points to an MmcError the caller zeroed or
    // reset with mmc_free_error (header contract).
    if let Some(err) = unsafe { err.as_mut() } {
        free_message(err);
        err.status = status;
        err.message = message.map_or(std::ptr::null_mut(), |m| {
            CString::new(m.replace('\0', " "))
                .unwrap_or_default()
                .into_raw()
        });
    }
    status
}

/// Runs `f` on open library `lib`.
fn with(
    err: *mut MmcError,
    lib: MmcLibrary,
    f: impl FnOnce(&Handle, &Library) -> Result<(), Fail>,
) -> i32 {
    run(err, Some(lib), || {
        let handle = handle(lib)?;
        handle.locked(lib, |library| f(&handle, library))
    })
}

fn free_message(err: &mut MmcError) {
    if !err.message.is_null() {
        // SAFETY: a non-NULL message was made by CString::into_raw in `run`
        // and is freed here once, then cleared.
        drop(unsafe { CString::from_raw(err.message) });
        err.message = std::ptr::null_mut();
    }
}

/// # Safety
/// `s.ptr` points to `s.len` readable bytes, or `s.len` is 0.
unsafe fn text<'a>(s: MmcStr, what: &str) -> Result<&'a str, Fail> {
    if s.len == 0 {
        return Ok("");
    }
    if s.ptr.is_null() {
        return Err(invalid(format!("{what} is NULL")));
    }
    // SAFETY: forwarded from the caller.
    let bytes = unsafe { std::slice::from_raw_parts(s.ptr, s.len) };
    std::str::from_utf8(bytes).map_err(|e| invalid(format!("{what} is not UTF-8: {e}")))
}

/// # Safety
/// `ids` points to `n` readable `int64_t`, or `n` is 0.
unsafe fn ids<'a>(ids: *const i64, n: usize) -> Result<&'a [i64], Fail> {
    if n == 0 {
        return Ok(&[]);
    }
    if ids.is_null() {
        return Err(invalid("ids is NULL"));
    }
    // SAFETY: forwarded from the caller.
    Ok(unsafe { std::slice::from_raw_parts(ids, n) })
}

/// # Safety
/// `out` is NULL or valid for a write.
unsafe fn put<T>(out: *mut T, value: T) {
    // SAFETY: forwarded from the caller.
    if let Some(out) = unsafe { out.as_mut() } {
        *out = value;
    }
}

fn bytes(v: Vec<u8>) -> MmcBytes {
    let len = v.len();
    let ptr = Box::into_raw(v.into_boxed_slice()).cast::<u8>();
    MmcBytes { ptr, len }
}

/// Opens (or makes) the library `cfg` describes; 0 on failure.
///
/// # Safety
/// `cfg` points to a valid `MmcConfig` whose strings and roots are valid
/// for the call; `err` is NULL or a zeroed or reset `MmcError`.
#[no_mangle]
pub unsafe extern "C" fn mmc_open(cfg: *const MmcConfig, err: *mut MmcError) -> MmcLibrary {
    let mut opened = 0;
    run(err, None, || {
        // SAFETY: forwarded from the caller.
        let cfg = unsafe { cfg.as_ref() }.ok_or_else(|| invalid("cfg is NULL"))?;
        if cfg.store != 0 {
            return Err(Fail(
                MMC_UNSUPPORTED,
                format!("store {} is not in this build", cfg.store),
            ));
        }
        if !(16..=4096).contains(&cfg.thumb_px) {
            return Err(invalid("thumb_px is 16 to 4096"));
        }
        // SAFETY: forwarded from the caller.
        let (db, thumbs) = unsafe {
            (
                text(cfg.db_path, "db_path")?,
                text(cfg.thumb_dir, "thumb_dir")?,
            )
        };
        if db.is_empty() || thumbs.is_empty() {
            return Err(invalid("db_path and thumb_dir are required"));
        }
        let roots: &[MmcStr] = match (cfg.roots.is_null(), cfg.root_count) {
            (_, 0) => &[],
            (true, _) => return Err(invalid("roots is NULL")),
            // SAFETY: `roots` points to `root_count` configs (caller).
            (false, n) => unsafe { std::slice::from_raw_parts(cfg.roots, n) },
        };
        let roots = roots
            .iter()
            // SAFETY: forwarded from the caller.
            .map(|r| unsafe { text(*r, "root") }.map(PathBuf::from))
            .collect::<Result<Vec<_>, _>>()?;
        let library = Library::open(Path::new(db), PathBuf::from(thumbs), cfg.thumb_px)?;
        let budget = (cfg.capacity_bytes != 0).then_some(cfg.capacity_bytes);
        let store = roots
            .first()
            .map(|dir| Mutex::new(DirectoryStore::new(dir.clone(), budget)));
        let lib = NEXT_LIBRARY.fetch_add(1, Ordering::Relaxed);
        registry().insert(
            lib,
            Arc::new(Handle {
                library: Mutex::new(Some(library)),
                closing: AtomicBool::new(false),
                roots,
                store,
            }),
        );
        opened = lib;
        Ok(())
    });
    opened
}

/// Closes `lib`: 1 the first time, 0 if it is not open. Waits for the
/// step running on it to finish (one item of a scan), then closes the
/// database; a scan in progress stops with `MMC_CLOSED` at its next item.
#[no_mangle]
pub extern "C" fn mmc_close(lib: MmcLibrary) -> i32 {
    catch_unwind(|| {
        let removed = registry().remove(&lib);
        let Some(handle) = removed else {
            return 0;
        };
        handle.closing.store(true, Ordering::Relaxed);
        let library = handle
            .library
            .lock()
            .unwrap_or_else(PoisonError::into_inner)
            .take();
        drop(library);
        1
    })
    .unwrap_or(0)
}

/// # Safety
/// `task` is NULL or from `mmc_task_create` and not freed; `out_added` is
/// NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_scan(
    lib: MmcLibrary,
    task: *const MmcTask,
    out_added: *mut u32,
    err: *mut MmcError,
) -> i32 {
    // SAFETY: forwarded from the caller.
    let task = unsafe { task.as_ref() };
    let mut added = 0_u32;
    // The library is locked per step, not for the whole scan, so queries
    // and edits from other threads interleave with it.
    let status = run(err, Some(lib), || {
        let handle = handle(lib)?;
        let cancelled = || task.is_some_and(|t| t.cancelled.load(Ordering::Relaxed));
        let found = walk(&handle.roots);
        if cancelled() {
            return Err(Fail(MMC_CANCELLED, "scan cancelled".into()));
        }
        let todo = handle.locked(lib, |library| Ok(library.reconcile(found)?.todo))?;
        for (i, found) in todo.iter().enumerate() {
            if handle.closing.load(Ordering::Relaxed) {
                return Err(closed(lib));
            }
            if cancelled() {
                return Err(Fail(MMC_CANCELLED, "scan cancelled".into()));
            }
            if handle.locked(lib, |library| Ok(library.add(found)?))? {
                added = added.saturating_add(1);
            }
            if let Some(task) = task {
                #[allow(clippy::cast_precision_loss, reason = "a progress fraction")]
                let fraction = (i + 1) as f32 / todo.len() as f32;
                task.progress.store(fraction.to_bits(), Ordering::Relaxed);
            }
        }
        if let Some(task) = task {
            task.progress.store(1.0_f32.to_bits(), Ordering::Relaxed);
        }
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out_added, added) };
    status
}

fn store(handle: &Handle) -> Result<MutexGuard<'_, DirectoryStore>, Fail> {
    let store = handle
        .store
        .as_ref()
        .ok_or_else(|| invalid("the library has no roots to store files in"))?;
    Ok(store.lock().unwrap_or_else(PoisonError::into_inner))
}

/// How full the store (the first root) is.
///
/// # Safety
/// `out` is writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_capacity(
    lib: MmcLibrary,
    out: *mut MmcCapacity,
    err: *mut MmcError,
) -> i32 {
    with(err, lib, |handle, _| {
        if out.is_null() {
            return Err(invalid("out is NULL"));
        }
        let space = store(handle)?.space()?;
        let capacity = MmcCapacity {
            used_bytes: space.used,
            total_bytes: space.total,
            photos_remaining: space
                .photos_remaining()
                .map_or(-1, |n| i64::try_from(n).unwrap_or(i64::MAX)),
            trash_days: u32::try_from(TRASH_DAYS).unwrap_or(u32::MAX),
            reserved: 0,
        };
        // SAFETY: `out` is not NULL (checked) and writable (caller).
        unsafe { out.write(capacity) };
        Ok(())
    })
}

/// Writes a new photo or video into the store and indexes it. Makes room
/// by deleting trashed items, longest in the trash first; never deletes
/// anything else. When the whole trash would not free enough, `MMC_FULL`
/// (message starting `r1/storage-full`) and nothing is deleted.
///
/// # Safety
/// `name` is valid for the call; `bytes` points to `len` readable bytes
/// (or `len` is 0); `out_id` is NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_import(
    lib: MmcLibrary,
    name: MmcStr,
    bytes: *const u8,
    len: usize,
    kind: u8,
    taken_ms: i64,
    out_id: *mut i64,
    err: *mut MmcError,
) -> i32 {
    let mut id = 0;
    let status = with(err, lib, |handle, library| {
        // SAFETY: forwarded from the caller.
        let name = unsafe { text(name, "name") }?;
        if name.is_empty() || name.contains('/') || name == "." || name == ".." {
            return Err(invalid("name is a plain file name"));
        }
        let kind = match kind {
            0 => Kind::Photo,
            1 => Kind::Video,
            other => return Err(invalid(format!("kind {other} is not a kind"))),
        };
        let bytes = match (bytes.is_null(), len) {
            (_, 0) => &[][..],
            (true, _) => return Err(invalid("bytes is NULL")),
            // SAFETY: `bytes` points to `len` readable bytes (caller).
            (false, n) => unsafe { std::slice::from_raw_parts(bytes, n) },
        };
        id = library.import(&mut *store(handle)?, name, bytes, kind, taken_ms)?;
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out_id, id) };
    status
}

/// # Safety
/// `recipe` is NULL or points to a readable `MmcEditRecipe`.
unsafe fn recipe(recipe: *const MmcEditRecipe) -> Result<Recipe, Fail> {
    // SAFETY: forwarded from the caller.
    let Some(r) = (unsafe { recipe.as_ref() }) else {
        return Err(invalid("recipe is NULL"));
    };
    let filter = match r.filter {
        0 => Filter::None,
        1 => Filter::Mono,
        2 => Filter::Warm,
        3 => Filter::Cool,
        4 => Filter::Vivid,
        other => return Err(invalid(format!("filter {other} is not a filter"))),
    };
    Ok(Recipe {
        rotation_quarter_turns: r.rotation_quarter_turns,
        flipped: r.flipped != 0,
        crop: (r.has_crop != 0).then_some(CropRect {
            x: r.crop.x,
            y: r.crop.y,
            width: r.crop.width,
            height: r.crop.height,
        }),
        exposure: r.exposure,
        contrast: r.contrast,
        warmth: r.warmth,
        filter,
    })
}

/// The edit `recipe` means for photo `id`.
fn edit_of(library: &Library, id: i64, recipe: &Recipe) -> Result<Edit, Fail> {
    let (width, height) = library.photo_size(id)?;
    Ok(recipe.to_edit(width, height).map_err(LibraryError::from)?)
}

/// Appends `s` to the page's strings; its offset and length.
fn push(strings: &mut Vec<u8>, s: &str) -> Result<(u32, u32), Fail> {
    let too_big = |e: std::num::TryFromIntError| invalid(format!("page strings exceed 4 GiB: {e}"));
    let off = u32::try_from(strings.len()).map_err(too_big)?;
    let len = u32::try_from(s.len()).map_err(too_big)?;
    strings.extend_from_slice(s.as_bytes());
    Ok((off, len))
}

fn item(i: &Item, strings: &mut Vec<u8>) -> Result<MmcItem, Fail> {
    let (path_off, path_len) = push(strings, &i.path)?;
    let (thumb_off, thumb_len) = push(strings, &i.thumbnail_path)?;
    let (album_off, album_len) = push(strings, &i.album)?;
    let mut flags = 0;
    if i.favourite {
        flags |= MMC_FAVOURITE;
    }
    if i.trashed_at.is_some() {
        flags |= MMC_TRASHED;
    }
    Ok(MmcItem {
        id: i.id,
        taken_ms: i.timestamp,
        trashed_ms: i.trashed_at.unwrap_or(0),
        width: i.width,
        height: i.height,
        flags,
        path_off,
        path_len,
        thumb_off,
        thumb_len,
        album_off,
        album_len,
        kind: match i.kind {
            Kind::Photo => 0,
            Kind::Video => 1,
        },
        reserved: [0; 3],
        trash_expires_at_ms: i.trash_expires_at_ms().unwrap_or(0),
    })
}

/// One page of items; free `out` with `mmc_free_page`.
///
/// # Safety
/// `q` points to a valid `MmcQuery` whose album is valid for the call;
/// `out` is writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_query(
    lib: MmcLibrary,
    q: *const MmcQuery,
    out: *mut MmcPage,
    err: *mut MmcError,
) -> i32 {
    with(err, lib, |_, library| {
        if out.is_null() {
            return Err(invalid("out is NULL"));
        }
        // SAFETY: forwarded from the caller.
        let q = unsafe { q.as_ref() }.ok_or_else(|| invalid("q is NULL"))?;
        if !(1..=MAX_PAGE).contains(&q.limit) {
            return Err(invalid(format!("limit is 1 to {MAX_PAGE}")));
        }
        let kind = match q.kinds {
            0 | 0b11 => None,
            0b01 => Some(Kind::Photo),
            0b10 => Some(Kind::Video),
            other => return Err(invalid(format!("kinds {other:#b} names no kind"))),
        };
        let album = if q.has_album != 0 {
            // SAFETY: forwarded from the caller.
            Some(unsafe { text(q.album, "album") }?)
        } else {
            None
        };
        let page = library.query(
            &Query {
                kind,
                album,
                favourites: q.favourites != 0,
                trashed: q.trashed != 0,
            },
            (q.after.id != 0).then_some(Cursor {
                key: q.after.key,
                id: q.after.id,
            }),
            q.limit,
        )?;
        let mut strings = Vec::new();
        let items = page
            .items
            .iter()
            .map(|i| item(i, &mut strings))
            .collect::<Result<Vec<_>, _>>()?;
        let count = items.len();
        let next = page.next.map_or_else(MmcCursor::default, |c| MmcCursor {
            key: c.key,
            id: c.id,
        });
        let page = MmcPage {
            items: Box::into_raw(items.into_boxed_slice()).cast::<MmcItem>(),
            count,
            strings: bytes(strings),
            next,
        };
        // SAFETY: `out` is not NULL (checked) and writable (caller).
        unsafe { out.write(page) };
        Ok(())
    })
}

/// Appends `s` to `json` as a JSON string.
fn json_string(json: &mut String, s: &str) {
    json.push('"');
    for c in s.chars() {
        match c {
            '"' => json.push_str("\\\""),
            '\\' => json.push_str("\\\\"),
            '\n' => json.push_str("\\n"),
            '\r' => json.push_str("\\r"),
            '\t' => json.push_str("\\t"),
            c if u32::from(c) < 0x20 => {
                json.push_str("\\u00");
                for digit in [u32::from(c) >> 4, u32::from(c) & 0xf] {
                    json.extend(char::from_digit(digit, 16));
                }
            }
            c => json.push(c),
        }
    }
    json.push('"');
}

/// A `file://` URI for an absolute path: every byte but unreserved ones
/// and `/` percent-encoded (RFC 3986), so spaces and `#` survive.
fn file_uri(path: &str) -> String {
    const HEX: &[u8; 16] = b"0123456789ABCDEF";
    let mut uri = String::from("file://");
    for &b in path.as_bytes() {
        if b.is_ascii_alphanumeric() || b"-._~/".contains(&b) {
            uri.push(char::from(b));
        } else {
            uri.extend([
                '%',
                char::from(HEX[usize::from(b >> 4)]),
                char::from(HEX[usize::from(b & 0xf)]),
            ]);
        }
    }
    uri
}

/// The size of photo `id` as shown (EXIF orientation applied).
///
/// # Safety
/// `out_width` and `out_height` are NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_photo_size(
    lib: MmcLibrary,
    id: i64,
    out_width: *mut u32,
    out_height: *mut u32,
    err: *mut MmcError,
) -> i32 {
    let mut size = (0, 0);
    let status = with(err, lib, |_, library| {
        size = library.photo_size(id)?;
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe {
        put(out_width, size.0);
        put(out_height, size.1);
    }
    status
}

/// Photo `id` with `recipe` applied, fitted to `max_edge_px`, as straight
/// RGBA8; free `out_rgba` with `mmc_free_bytes`.
///
/// # Safety
/// `recipe` is readable; `out_rgba` is writable; `out_width` and
/// `out_height` are NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_render_preview(
    lib: MmcLibrary,
    id: i64,
    recipe: *const MmcEditRecipe,
    max_edge_px: u32,
    out_rgba: *mut MmcBytes,
    out_width: *mut u32,
    out_height: *mut u32,
    err: *mut MmcError,
) -> i32 {
    let mut size = (0, 0);
    let status = with(err, lib, |_, library| {
        if out_rgba.is_null() {
            return Err(invalid("out_rgba is NULL"));
        }
        // SAFETY: forwarded from the caller.
        let recipe = unsafe { self::recipe(recipe) }?;
        let image = library.render_preview(id, &edit_of(library, id, &recipe)?, max_edge_px)?;
        size = image.dimensions();
        // SAFETY: `out_rgba` is not NULL (checked) and writable (caller).
        unsafe { out_rgba.write(bytes(image.into_raw())) };
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe {
        put(out_width, size.0);
        put(out_height, size.1);
    }
    status
}

/// The same preview written to `path` as a JPEG, replacing the file in one
/// rename; its size.
///
/// # Safety
/// `recipe` is readable; `path` is valid for the call; `out_width` and
/// `out_height` are NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_render_preview_to_file(
    lib: MmcLibrary,
    id: i64,
    recipe: *const MmcEditRecipe,
    max_edge_px: u32,
    path: MmcStr,
    out_width: *mut u32,
    out_height: *mut u32,
    err: *mut MmcError,
) -> i32 {
    let mut size = (0, 0);
    let status = with(err, lib, |_, library| {
        // SAFETY: forwarded from the caller.
        let (recipe, path) = unsafe { (self::recipe(recipe)?, text(path, "path")?) };
        if path.is_empty() {
            return Err(invalid("path is empty"));
        }
        let edit = edit_of(library, id, &recipe)?;
        size = library.write_preview(id, &edit, max_edge_px, Path::new(path))?;
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe {
        put(out_width, size.0);
        put(out_height, size.1);
    }
    status
}

/// Saves photo `id` with `recipe` applied as a new JPEG beside it, added
/// to the library: its id in `out_id` and its path in `out_path` (free
/// with `mmc_free_bytes`). The original is left as it was.
///
/// # Safety
/// `recipe` is readable; `out_id` is NULL or writable; `out_path` is
/// writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_export_copy(
    lib: MmcLibrary,
    id: i64,
    recipe: *const MmcEditRecipe,
    quality: u8,
    max_edge_px: u32,
    out_id: *mut i64,
    out_path: *mut MmcBytes,
    err: *mut MmcError,
) -> i32 {
    let mut new = 0;
    let status = with(err, lib, |_, library| {
        if out_path.is_null() {
            return Err(invalid("out_path is NULL"));
        }
        // SAFETY: forwarded from the caller.
        let recipe = unsafe { self::recipe(recipe) }?;
        let options = ExportOptions {
            quality,
            max_edge: (max_edge_px != 0).then_some(max_edge_px),
        };
        let made = library.export_edit_with(id, &edit_of(library, id, &recipe)?, options)?;
        let path = library
            .item(made)?
            .map(|i| i.path)
            .ok_or_else(|| Fail(MMC_IO, format!("export {made} is not in the library")))?;
        // SAFETY: `out_path` is not NULL (checked) and writable (caller).
        unsafe { out_path.write(bytes(path.into_bytes())) };
        // Only once every output is written, so a failure reports id 0.
        new = made;
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out_id, new) };
    status
}

/// The albums as JSON; free `out_json` with `mmc_free_bytes`.
///
/// # Safety
/// `out_json` is writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_albums(
    lib: MmcLibrary,
    out_json: *mut MmcBytes,
    err: *mut MmcError,
) -> i32 {
    with(err, lib, |_, library| {
        if out_json.is_null() {
            return Err(invalid("out_json is NULL"));
        }
        let mut json = String::from("[");
        for (n, a) in library.albums()?.iter().enumerate() {
            if n > 0 {
                json.push(',');
            }
            json.push_str("{\"name\":");
            json_string(&mut json, &a.id);
            json.push_str(",\"count\":");
            json.push_str(&a.photo_count.to_string());
            json.push_str(",\"cover\":");
            json_string(&mut json, &a.cover_path);
            json.push_str(",\"coverAssetId\":");
            json.push_str(&a.cover_id.to_string());
            if !a.cover_thumbnail_path.is_empty() {
                json.push_str(",\"coverThumbnailUri\":");
                json_string(&mut json, &file_uri(&a.cover_thumbnail_path));
            }
            json.push_str(",\"lastModified\":");
            json.push_str(&a.last_modified.to_string());
            json.push('}');
        }
        json.push(']');
        // SAFETY: `out_json` is not NULL (checked) and writable (caller).
        unsafe { out_json.write(bytes(json.into_bytes())) };
        Ok(())
    })
}

/// Runs `f` on the ids, storing its count in `out`.
///
/// # Safety
/// As `ids` and `put`.
unsafe fn counted(
    err: *mut MmcError,
    lib: MmcLibrary,
    raw: (*const i64, usize),
    out: *mut usize,
    f: impl FnOnce(&Library, &[i64]) -> Result<usize, Fail>,
) -> i32 {
    let mut n = 0;
    let status = with(err, lib, |_, library| {
        // SAFETY: forwarded from the caller.
        let ids = unsafe { ids(raw.0, raw.1) }?;
        n = f(library, ids)?;
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out, n) };
    status
}

/// # Safety
/// `ids` points to `n` readable ids (or `n` is 0); `out_changed` is NULL
/// or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_set_favourite(
    lib: MmcLibrary,
    ids: *const i64,
    n: usize,
    on: u8,
    out_changed: *mut usize,
    err: *mut MmcError,
) -> i32 {
    // SAFETY: forwarded from the caller.
    unsafe {
        counted(err, lib, (ids, n), out_changed, |l, ids| {
            Ok(l.set_favourite(ids, on != 0)?)
        })
    }
}

/// # Safety
/// As `mmc_set_favourite`.
#[no_mangle]
pub unsafe extern "C" fn mmc_trash(
    lib: MmcLibrary,
    ids: *const i64,
    n: usize,
    now_ms: i64,
    out_changed: *mut usize,
    err: *mut MmcError,
) -> i32 {
    // SAFETY: forwarded from the caller.
    unsafe {
        counted(err, lib, (ids, n), out_changed, |l, ids| {
            Ok(l.trash(ids, now_ms)?)
        })
    }
}

/// # Safety
/// As `mmc_set_favourite`.
#[no_mangle]
pub unsafe extern "C" fn mmc_restore(
    lib: MmcLibrary,
    ids: *const i64,
    n: usize,
    out_changed: *mut usize,
    err: *mut MmcError,
) -> i32 {
    // SAFETY: forwarded from the caller.
    unsafe {
        counted(
            err,
            lib,
            (ids, n),
            out_changed,
            |l, ids| Ok(l.restore(ids)?),
        )
    }
}

/// # Safety
/// As `mmc_set_favourite`.
#[no_mangle]
pub unsafe extern "C" fn mmc_delete(
    lib: MmcLibrary,
    ids: *const i64,
    n: usize,
    out_deleted: *mut usize,
    err: *mut MmcError,
) -> i32 {
    let mut deleted = 0;
    let status = with(err, lib, |_, library| {
        // SAFETY: forwarded from the caller.
        for &id in unsafe { self::ids(ids, n) }? {
            if library.delete(id)? {
                deleted += 1;
            }
        }
        Ok(())
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out_deleted, deleted) };
    status
}

/// # Safety
/// `out_deleted` is NULL or writable; `err` as in `mmc_open`.
#[no_mangle]
pub unsafe extern "C" fn mmc_purge_expired(
    lib: MmcLibrary,
    now_ms: i64,
    out_deleted: *mut usize,
    err: *mut MmcError,
) -> i32 {
    let mut deleted = 0;
    let status = with(err, lib, |_, library| {
        let purged = library.purge_expired(now_ms)?;
        deleted = purged.deleted.len();
        match purged.failed.first() {
            None => Ok(()),
            Some((id, e)) => Err(Fail(
                MMC_IO,
                format!(
                    "{} could not be removed; first, {id}: {e}",
                    purged.failed.len()
                ),
            )),
        }
    });
    // SAFETY: forwarded from the caller.
    unsafe { put(out_deleted, deleted) };
    status
}

#[no_mangle]
pub extern "C" fn mmc_task_create() -> *mut MmcTask {
    Box::into_raw(Box::default())
}

/// # Safety
/// `t` is NULL or from `mmc_task_create` and not freed.
#[no_mangle]
pub unsafe extern "C" fn mmc_task_cancel(t: *const MmcTask) {
    // SAFETY: forwarded from the caller.
    if let Some(t) = unsafe { t.as_ref() } {
        t.cancelled.store(true, Ordering::Relaxed);
    }
}

/// # Safety
/// As `mmc_task_cancel`.
#[no_mangle]
pub unsafe extern "C" fn mmc_task_progress(t: *const MmcTask) -> f32 {
    // SAFETY: forwarded from the caller.
    unsafe { t.as_ref() }.map_or(0.0, |t| f32::from_bits(t.progress.load(Ordering::Relaxed)))
}

/// # Safety
/// `t` is NULL or from `mmc_task_create`, freed once, with no call using it.
#[no_mangle]
pub unsafe extern "C" fn mmc_task_free(t: *mut MmcTask) {
    if !t.is_null() {
        // SAFETY: made by Box::into_raw in mmc_task_create; freed once.
        drop(unsafe { Box::from_raw(t) });
    }
}

/// # Safety
/// `b` came from this library and is freed once, or is `{NULL, 0}`.
#[no_mangle]
pub unsafe extern "C" fn mmc_free_bytes(b: MmcBytes) {
    if !b.ptr.is_null() {
        // SAFETY: made by `bytes` from a boxed slice of exactly `len`.
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(b.ptr, b.len)) });
    }
}

/// # Safety
/// `p` came from `mmc_query` and is freed once, or is zeroed.
#[no_mangle]
pub unsafe extern "C" fn mmc_free_page(p: MmcPage) {
    if !p.items.is_null() {
        // SAFETY: made in mmc_query from a boxed slice of exactly `count`.
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(p.items, p.count)) });
    }
    // SAFETY: forwarded from the caller.
    unsafe { mmc_free_bytes(p.strings) };
}

/// # Safety
/// `e` is NULL or a zeroed or reset `MmcError`.
#[no_mangle]
pub unsafe extern "C" fn mmc_free_error(e: *mut MmcError) {
    // SAFETY: forwarded from the caller.
    if let Some(e) = unsafe { e.as_mut() } {
        free_message(e);
        e.status = MMC_OK;
    }
}

/// Panics inside `lib`'s guard, to prove the boundary catches it.
///
/// # Panics
/// Always, inside the guard, which returns `MMC_PANIC`.
///
/// # Safety
/// `err` as in `mmc_open`.
#[cfg(any(test, feature = "testing"))]
#[no_mangle]
#[allow(clippy::panic, reason = "the point of the test hook")]
pub unsafe extern "C" fn mmc_test_panic(lib: MmcLibrary, err: *mut MmcError) -> i32 {
    with(err, lib, |_, _| panic!("mmc_test_panic"))
}

#[cfg(test)]
mod tests;
