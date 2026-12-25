#![allow(clippy::unwrap_used, reason = "tests")]
#![allow(
    clippy::borrow_as_ptr,
    clippy::undocumented_unsafe_blocks,
    reason = "FFI tests: every call passes locals that outlive it"
)]

use std::mem::{align_of, offset_of, size_of};
use std::ptr::{null, null_mut};

use super::*;

/// The layouts `include/marathon_media_core.h` declares (LP64), also
/// pinned by `static_assert`s in `tests/harness.cpp`.
#[test]
fn structs_match_the_header() {
    assert_eq!((size_of::<MmcError>(), align_of::<MmcError>()), (16, 8));
    assert_eq!(size_of::<MmcBytes>(), 16);
    assert_eq!(size_of::<MmcStr>(), 16);
    assert_eq!(size_of::<MmcItem>(), 64);
    assert_eq!(offset_of!(MmcItem, width), 24);
    assert_eq!(offset_of!(MmcItem, path_off), 36);
    assert_eq!(offset_of!(MmcItem, kind), 60);
    assert_eq!(size_of::<MmcCursor>(), 16);
    assert_eq!(size_of::<MmcQuery>(), 48);
    assert_eq!(offset_of!(MmcQuery, after), 16);
    assert_eq!(offset_of!(MmcQuery, kinds), 32);
    assert_eq!(offset_of!(MmcQuery, has_album), 40);
    assert_eq!(size_of::<MmcPage>(), 48);
    assert_eq!(offset_of!(MmcPage, next), 32);
    assert_eq!(size_of::<MmcConfig>(), 56);
    assert_eq!(offset_of!(MmcConfig, thumb_px), 48);
}

fn s(text: &str) -> MmcStr {
    MmcStr {
        ptr: text.as_ptr(),
        len: text.len(),
    }
}

fn zeroed() -> MmcError {
    MmcError {
        status: MMC_OK,
        message: null_mut(),
    }
}

fn message(err: &MmcError) -> String {
    assert!(!err.message.is_null());
    // SAFETY: set by `run` from a CString.
    unsafe { std::ffi::CStr::from_ptr(err.message) }
        .to_string_lossy()
        .into_owned()
}

struct Fixture {
    dir: tempfile::TempDir,
    lib: MmcLibrary,
}

/// A library over a folder with `photos` PNGs in album "Trip".
fn open(photos: usize) -> Fixture {
    let dir = tempfile::tempdir().unwrap();
    let trip = dir.path().join("Pictures/Trip");
    std::fs::create_dir_all(&trip).unwrap();
    for n in 0..photos {
        image::RgbImage::new(4, 3)
            .save(trip.join(format!("p{n}.png")))
            .unwrap();
    }
    let db = dir.path().join("lib.db");
    let thumbs = dir.path().join("thumbs");
    let (db, thumbs, root) = (
        db.to_str().unwrap().to_owned(),
        thumbs.to_str().unwrap().to_owned(),
        dir.path().join("Pictures").to_str().unwrap().to_owned(),
    );
    let roots = [s(&root)];
    let cfg = MmcConfig {
        db_path: s(&db),
        thumb_dir: s(&thumbs),
        roots: roots.as_ptr(),
        root_count: 1,
        thumb_px: 64,
        store: 0,
        reserved: [0; 3],
    };
    let mut err = zeroed();
    // SAFETY: cfg and err are valid for the call.
    let lib = unsafe { mmc_open(&cfg, &mut err) };
    assert_eq!(err.status, MMC_OK);
    assert_ne!(lib, 0);
    let mut added = 0;
    // SAFETY: as above.
    assert_eq!(
        unsafe { mmc_scan(lib, null(), &mut added, &mut err) },
        MMC_OK
    );
    assert_eq!(added as usize, photos);
    Fixture { dir, lib }
}

fn query(limit: u32, after: MmcCursor) -> MmcQuery {
    MmcQuery {
        album: s(""),
        after,
        kinds: 0,
        limit,
        has_album: 0,
        favourites: 0,
        trashed: 0,
        reserved: [0; 5],
    }
}

#[test]
fn a_scan_pages_through_the_abi() {
    let f = open(3);
    let mut err = zeroed();
    let mut seen = Vec::new();
    let mut after = MmcCursor::default();
    loop {
        let mut page = MmcPage {
            items: null_mut(),
            count: 0,
            strings: MmcBytes {
                ptr: null_mut(),
                len: 0,
            },
            next: MmcCursor::default(),
        };
        // SAFETY: all pointers valid for the call.
        assert_eq!(
            unsafe { mmc_query(f.lib, &query(2, after), &mut page, &mut err) },
            MMC_OK
        );
        // SAFETY: mmc_query made both with these lengths.
        let (items, strings) = unsafe {
            (
                std::slice::from_raw_parts(page.items, page.count),
                std::slice::from_raw_parts(page.strings.ptr, page.strings.len),
            )
        };
        for i in items {
            let at = |off: u32, len: u32| &strings[off as usize..(off + len) as usize];
            assert_eq!(at(i.album_off, i.album_len), b"Trip");
            assert!(at(i.path_off, i.path_len).ends_with(b".png"));
            assert_eq!((i.width, i.height, i.kind, i.flags), (4, 3, 0, 0));
            seen.push(i.id);
        }
        after = page.next;
        // SAFETY: from mmc_query, freed once.
        unsafe { mmc_free_page(page) };
        if after.id == 0 {
            break;
        }
    }
    seen.sort_unstable();
    seen.dedup();
    assert_eq!(seen.len(), 3);

    let mut changed = 0;
    // SAFETY: ids valid for the call.
    unsafe {
        mmc_trash(
            f.lib,
            seen.as_ptr(),
            1,
            1_800_000_000_000,
            &mut changed,
            &mut err,
        )
    };
    assert_eq!((err.status, changed), (MMC_OK, 1));
    let mut json = MmcBytes {
        ptr: null_mut(),
        len: 0,
    };
    // SAFETY: as above.
    assert_eq!(unsafe { mmc_albums(f.lib, &mut json, &mut err) }, MMC_OK);
    // SAFETY: from mmc_albums.
    let text =
        String::from_utf8(unsafe { std::slice::from_raw_parts(json.ptr, json.len) }.to_vec())
            .unwrap();
    assert!(
        text.starts_with(r#"[{"name":"Trip","count":2,"cover":"#),
        "{text}"
    );
    // SAFETY: from mmc_albums, freed once.
    unsafe { mmc_free_bytes(json) };
    assert_eq!(mmc_close(f.lib), 1);
    drop(f.dir);
}

#[test]
fn a_second_close_and_a_closed_handle_are_refused() {
    let f = open(0);
    assert_eq!(mmc_close(f.lib), 1);
    assert_eq!(mmc_close(f.lib), 0);
    assert_eq!(mmc_close(0), 0);
    let mut err = zeroed();
    // SAFETY: err valid.
    assert_eq!(
        unsafe { mmc_purge_expired(f.lib, 0, null_mut(), &mut err) },
        MMC_CLOSED
    );
    assert!(message(&err).contains("not open"));
    // SAFETY: err from a call.
    unsafe { mmc_free_error(&mut err) };
    assert_eq!((err.status, err.message), (MMC_OK, null_mut()));
}

#[test]
fn a_panic_returns_mmc_panic_and_closes_the_library() {
    let f = open(1);
    let mut err = zeroed();
    // SAFETY: err valid.
    assert_eq!(unsafe { mmc_test_panic(f.lib, &mut err) }, MMC_PANIC);
    assert!(message(&err).contains("panicked"));
    // The error is reused: the next call frees the old message first.
    // SAFETY: as above.
    assert_eq!(
        unsafe { mmc_scan(f.lib, null(), null_mut(), &mut err) },
        MMC_CLOSED
    );
    assert_eq!(mmc_close(f.lib), 0);
    // SAFETY: err from a call.
    unsafe { mmc_free_error(&mut err) };
}

#[test]
fn bad_arguments_are_refused_without_a_library_call() {
    let f = open(0);
    let mut err = zeroed();
    let mut page = MmcPage {
        items: null_mut(),
        count: 0,
        strings: MmcBytes {
            ptr: null_mut(),
            len: 0,
        },
        next: MmcCursor::default(),
    };
    for (q, why) in [
        (query(0, MmcCursor::default()), "limit"),
        (query(513, MmcCursor::default()), "limit"),
        (
            MmcQuery {
                kinds: 0b100,
                ..query(10, MmcCursor::default())
            },
            "kind",
        ),
        (
            MmcQuery {
                has_album: 1,
                album: MmcStr {
                    ptr: b"\xff".as_ptr(),
                    len: 1,
                },
                ..query(10, MmcCursor::default())
            },
            "UTF-8",
        ),
    ] {
        // SAFETY: all valid for the call.
        assert_eq!(
            unsafe { mmc_query(f.lib, &q, &mut page, &mut err) },
            MMC_INVALID
        );
        assert!(message(&err).contains(why), "{}", message(&err));
    }
    // SAFETY: NULL ids with a count, and a NULL err, are allowed to be passed.
    assert_eq!(
        unsafe { mmc_restore(f.lib, null(), 2, null_mut(), null_mut()) },
        MMC_INVALID
    );
    // SAFETY: NULL cfg is refused.
    assert_eq!(unsafe { mmc_open(null(), &mut err) }, 0);
    assert_eq!(err.status, MMC_INVALID);
    // SAFETY: err from a call.
    unsafe { mmc_free_error(&mut err) };
    assert_eq!(mmc_close(f.lib), 1);
}

#[test]
fn a_cancelled_scan_stops_and_a_later_scan_finishes() {
    let f = open(0);
    for n in 0..3 {
        image::RgbImage::new(2, 2)
            .save(f.dir.path().join(format!("Pictures/Trip/n{n}.png")))
            .unwrap();
    }
    let task = mmc_task_create();
    // SAFETY: task from mmc_task_create.
    unsafe { mmc_task_cancel(task) };
    let (mut err, mut added) = (zeroed(), 9);
    // SAFETY: all valid for the call.
    assert_eq!(
        unsafe { mmc_scan(f.lib, task, &mut added, &mut err) },
        MMC_CANCELLED
    );
    assert_eq!(added, 0);
    // SAFETY: freed once, no call using it.
    unsafe { mmc_task_free(task) };
    // SAFETY: as above.
    assert_eq!(
        unsafe { mmc_scan(f.lib, null(), &mut added, &mut err) },
        MMC_OK
    );
    assert_eq!(added, 3);
    // SAFETY: err from a call.
    unsafe { mmc_free_error(&mut err) };
    assert_eq!(mmc_close(f.lib), 1);
}

#[test]
fn close_stops_a_scan_running_on_another_thread() {
    let f = open(0);
    for n in 0..60 {
        image::RgbImage::new(64, 64)
            .save(f.dir.path().join(format!("Pictures/Trip/n{n}.png")))
            .unwrap();
    }
    let task = mmc_task_create() as usize;
    let lib = f.lib;
    let scan = std::thread::spawn(move || {
        let (mut err, mut added) = (zeroed(), 0);
        let status = unsafe { mmc_scan(lib, task as *const MmcTask, &mut added, &mut err) };
        unsafe { mmc_free_error(&mut err) };
        (status, added)
    });
    // Wait until the scan has added something, then close under it.
    while unsafe { mmc_task_progress(task as *const MmcTask) } == 0.0 {
        std::thread::yield_now();
    }
    assert_eq!(mmc_close(lib), 1);
    let (status, added) = scan.join().unwrap();
    assert_eq!(status, MMC_CLOSED, "added {added}");
    let mut err = zeroed();
    assert_eq!(
        unsafe { mmc_purge_expired(lib, 0, null_mut(), &mut err) },
        MMC_CLOSED
    );
    unsafe { mmc_free_error(&mut err) };
    unsafe { mmc_task_free(task as *mut MmcTask) };
}
