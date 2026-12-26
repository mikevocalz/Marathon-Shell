#![allow(clippy::unwrap_used, reason = "tests")]
#![allow(
    clippy::borrow_as_ptr,
    clippy::undocumented_unsafe_blocks,
    reason = "FFI tests: every call passes locals that outlive it"
)]

use std::mem::{align_of, offset_of, size_of};
use std::ptr::{null, null_mut};

use super::*;
use marathon_media_core::RESERVE;

/// The layouts `include/marathon_media_core.h` declares (LP64), also
/// pinned by `static_assert`s in `tests/harness.cpp`.
#[test]
fn structs_match_the_header() {
    assert_eq!((size_of::<MmcError>(), align_of::<MmcError>()), (16, 8));
    assert_eq!(size_of::<MmcBytes>(), 16);
    assert_eq!(size_of::<MmcStr>(), 16);
    assert_eq!(size_of::<MmcItem>(), 72);
    assert_eq!(offset_of!(MmcItem, width), 24);
    assert_eq!(offset_of!(MmcItem, path_off), 36);
    assert_eq!(offset_of!(MmcItem, kind), 60);
    assert_eq!(offset_of!(MmcItem, trash_expires_at_ms), 64);
    assert_eq!(size_of::<MmcCursor>(), 16);
    assert_eq!(size_of::<MmcQuery>(), 48);
    assert_eq!(offset_of!(MmcQuery, after), 16);
    assert_eq!(offset_of!(MmcQuery, kinds), 32);
    assert_eq!(offset_of!(MmcQuery, has_album), 40);
    assert_eq!(size_of::<MmcPage>(), 48);
    assert_eq!(offset_of!(MmcPage, next), 32);
    assert_eq!(size_of::<MmcConfig>(), 64);
    assert_eq!(offset_of!(MmcConfig, capacity_bytes), 56);
    assert_eq!(size_of::<MmcCapacity>(), 32);
    assert_eq!(offset_of!(MmcConfig, thumb_px), 48);
    assert_eq!(size_of::<MmcCropRect>(), 32);
    assert_eq!(
        (size_of::<MmcEditRecipe>(), align_of::<MmcEditRecipe>()),
        (64, 8)
    );
    assert_eq!(offset_of!(MmcEditRecipe, exposure), 32);
    assert_eq!(offset_of!(MmcEditRecipe, warmth), 48);
    assert_eq!(offset_of!(MmcEditRecipe, rotation_quarter_turns), 56);
    assert_eq!(offset_of!(MmcEditRecipe, filter), 59);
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
    open_with(photos, None)
}

/// As `open`; with `spare`, the store's capacity is what the PNGs use
/// plus `spare` bytes.
fn open_with(photos: usize, spare: Option<u64>) -> Fixture {
    let dir = tempfile::tempdir().unwrap();
    let trip = dir.path().join("Pictures/Trip");
    std::fs::create_dir_all(&trip).unwrap();
    for n in 0..photos {
        image::RgbImage::new(4, 3)
            .save(trip.join(format!("p{n}.png")))
            .unwrap();
    }
    let used: u64 = std::fs::read_dir(&trip)
        .unwrap()
        .map(|e| e.unwrap().metadata().unwrap().len())
        .sum();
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
        capacity_bytes: spare.map_or(0, |r| used + r),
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
            assert_eq!(i.trash_expires_at_ms, 0);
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
    let mut page = MmcPage {
        items: null_mut(),
        count: 0,
        strings: MmcBytes {
            ptr: null_mut(),
            len: 0,
        },
        next: MmcCursor::default(),
    };
    let in_trash = MmcQuery {
        trashed: 1,
        ..query(10, MmcCursor::default())
    };
    // SAFETY: all pointers valid for the call.
    assert_eq!(
        unsafe { mmc_query(f.lib, &in_trash, &mut page, &mut err) },
        MMC_OK
    );
    // SAFETY: mmc_query made it with this length.
    let trashed = unsafe { std::slice::from_raw_parts(page.items, page.count) };
    assert_eq!(
        trashed
            .iter()
            .map(|i| (i.trashed_ms, i.trash_expires_at_ms))
            .collect::<Vec<_>>(),
        [(1_800_000_000_000, 1_800_000_000_000 + 30 * 86_400_000)]
    );
    // SAFETY: from mmc_query, freed once.
    unsafe { mmc_free_page(page) };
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
    assert!(text.contains(r#","coverAssetId":"#), "{text}");
    assert!(text.contains(r#","coverThumbnailUri":"file:///"#), "{text}");
    // SAFETY: from mmc_albums, freed once.
    unsafe { mmc_free_bytes(json) };
    assert_eq!(mmc_close(f.lib), 1);
    drop(f.dir);
}

#[test]
fn file_uris_escape_what_a_uri_cannot_hold() {
    assert_eq!(
        crate::file_uri("/home/u/My Photos/#1 (edited).jpg"),
        "file:///home/u/My%20Photos/%231%20%28edited%29.jpg"
    );
    assert_eq!(
        crate::file_uri("/t/caf\u{e9}.jpg"),
        "file:///t/caf%C3%A9.jpg"
    );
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

#[test]
fn import_reports_storage_full_and_uses_the_trash() {
    // One byte short of the reserve: full, though a 40-byte photo would fit.
    let f = open_with(2, Some(RESERVE - 1));
    let mut err = zeroed();
    let mut cap = MmcCapacity::default();
    assert_eq!(unsafe { mmc_capacity(f.lib, &mut cap, &mut err) }, MMC_OK);
    assert_eq!(cap.total_bytes - cap.used_bytes, RESERVE - 1);
    assert_eq!((cap.photos_remaining, cap.trash_days), (0, 30));

    let photo = [7_u8; 40];
    let mut id = 0;
    let import = |name: &str, id: &mut i64, err: &mut MmcError| unsafe {
        mmc_import(
            f.lib,
            s(name),
            photo.as_ptr(),
            photo.len(),
            0,
            1_800_000_000_000,
            id,
            err,
        )
    };
    // Full, nothing in the trash: refused with the stable code.
    assert_eq!(import("new.jpg", &mut id, &mut err), MMC_FULL);
    assert!(
        message(&err).starts_with("r1/storage-full"),
        "{}",
        message(&err)
    );
    assert!(!f.dir.path().join("Pictures/new.jpg").exists());

    // Trash one photo: the import deletes it and goes ahead.
    let mut page = MmcPage {
        items: null_mut(),
        count: 0,
        strings: MmcBytes {
            ptr: null_mut(),
            len: 0,
        },
        next: MmcCursor::default(),
    };
    assert_eq!(
        unsafe { mmc_query(f.lib, &query(10, MmcCursor::default()), &mut page, &mut err) },
        MMC_OK
    );
    let first = unsafe { (*page.items).id };
    unsafe { mmc_free_page(page) };
    assert_eq!(
        unsafe { mmc_trash(f.lib, &first, 1, 1_800_000_000_000, null_mut(), &mut err) },
        MMC_OK
    );
    assert_eq!(import("new.jpg", &mut id, &mut err), MMC_OK);
    assert_ne!(id, 0);
    assert!(f.dir.path().join("Pictures/new.jpg").exists());
    assert_eq!(
        unsafe { mmc_restore(f.lib, &first, 1, null_mut(), &mut err) },
        MMC_OK
    );

    assert_eq!(import("../x.jpg", &mut id, &mut err), MMC_INVALID);
    unsafe { mmc_free_error(&mut err) };
    assert_eq!(mmc_close(f.lib), 1);
}

/// The id of the library's first item.
fn first_id(lib: MmcLibrary) -> i64 {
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
    // SAFETY: all pointers valid for the call.
    assert_eq!(
        unsafe { mmc_query(lib, &query(1, MmcCursor::default()), &mut page, &mut err) },
        MMC_OK
    );
    // SAFETY: mmc_query made one item.
    let id = unsafe { (*page.items).id };
    // SAFETY: from mmc_query, freed once.
    unsafe { mmc_free_page(page) };
    id
}

#[test]
fn edits_render_and_export_through_the_abi() {
    let f = open(1);
    let id = first_id(f.lib);
    let mut err = zeroed();
    let (mut width, mut height) = (0, 0);
    // SAFETY: all pointers valid for the call.
    assert_eq!(
        unsafe { mmc_photo_size(f.lib, id, &mut width, &mut height, &mut err) },
        MMC_OK
    );
    assert_eq!((width, height), (4, 3));

    let turned = MmcEditRecipe {
        rotation_quarter_turns: 1,
        flipped: 1,
        filter: 1,
        ..MmcEditRecipe::default()
    };
    let mut rgba = MmcBytes {
        ptr: null_mut(),
        len: 0,
    };
    // SAFETY: as above.
    let status = unsafe {
        mmc_render_preview(
            f.lib,
            id,
            &turned,
            64,
            &mut rgba,
            &mut width,
            &mut height,
            &mut err,
        )
    };
    assert_eq!((status, width, height, rgba.len), (MMC_OK, 3, 4, 3 * 4 * 4));
    // SAFETY: from mmc_render_preview, freed once.
    unsafe { mmc_free_bytes(rgba) };

    let preview = f.dir.path().join("preview.jpg");
    let path = preview.to_str().unwrap();
    for _ in 0..2 {
        // SAFETY: as above.
        let status = unsafe {
            mmc_render_preview_to_file(
                f.lib,
                id,
                &turned,
                64,
                s(path),
                &mut width,
                &mut height,
                &mut err,
            )
        };
        assert_eq!((status, width, height), (MMC_OK, 3, 4), "{}", message(&err));
        assert_eq!(image::image_dimensions(&preview).unwrap(), (3, 4));
    }
    assert!(!f.dir.path().join("preview.jpg.partial").exists());

    let (mut new, mut out_path) = (
        0,
        MmcBytes {
            ptr: null_mut(),
            len: 0,
        },
    );
    // SAFETY: as above.
    let status =
        unsafe { mmc_export_copy(f.lib, id, &turned, 80, 2, &mut new, &mut out_path, &mut err) };
    assert_eq!(status, MMC_OK, "{}", message(&err));
    assert!(new != 0 && new != id);
    // SAFETY: from mmc_export_copy.
    let made = String::from_utf8(
        unsafe { std::slice::from_raw_parts(out_path.ptr, out_path.len) }.to_vec(),
    )
    .unwrap();
    // SAFETY: from mmc_export_copy, freed once.
    unsafe { mmc_free_bytes(out_path) };
    assert!(made.ends_with("Trip/p0 (edited).jpg"), "{made}");
    let (w, h) = image::image_dimensions(&made).unwrap();
    assert_eq!(w.max(h), 2, "fitted to 2: {w}x{h}");
}

#[test]
fn bad_edits_are_refused_with_their_status() {
    let f = open(1);
    let id = first_id(f.lib);
    let mut err = zeroed();
    let mut rgba = MmcBytes {
        ptr: null_mut(),
        len: 0,
    };
    let mut render = |id, recipe: *const MmcEditRecipe, err: &mut MmcError| {
        // SAFETY: valid pointers or the NULL the call refuses.
        unsafe {
            mmc_render_preview(
                f.lib,
                id,
                recipe,
                64,
                &mut rgba,
                null_mut(),
                null_mut(),
                err,
            )
        }
    };
    let ok = MmcEditRecipe::default();
    assert_eq!(render(id + 100, &ok, &mut err), MMC_NOT_FOUND);
    assert_eq!(render(id, null(), &mut err), MMC_INVALID);
    for (bad, says) in [
        (
            MmcEditRecipe {
                exposure: 2.0,
                ..ok
            },
            "exposure",
        ),
        (MmcEditRecipe { filter: 9, ..ok }, "filter"),
        (
            MmcEditRecipe {
                rotation_quarter_turns: 4,
                ..ok
            },
            "rotation",
        ),
        (MmcEditRecipe { has_crop: 1, ..ok }, "crop"),
    ] {
        assert_eq!(render(id, &bad, &mut err), MMC_INVALID);
        assert!(message(&err).contains(says), "{}", message(&err));
    }
    assert!(rgba.ptr.is_null(), "a failed call wrote its output");
    let mut out_path = MmcBytes {
        ptr: null_mut(),
        len: 0,
    };
    // SAFETY: as above.
    let status =
        unsafe { mmc_export_copy(f.lib, id, &ok, 0, 0, null_mut(), &mut out_path, &mut err) };
    assert_eq!(status, MMC_INVALID);
    assert!(message(&err).contains("quality"), "{}", message(&err));
    // SAFETY: zeroed by the caller; freeing it frees the message.
    unsafe { mmc_free_error(&mut err) };
    assert_eq!(mmc_close(f.lib), 1);
}

#[test]
fn a_full_disk_write_is_storage_full() {
    let Fail(status, message) = Fail::from(LibraryError::Write {
        path: "/r1/p (edited).jpg".into(),
        source: std::io::Error::from(std::io::ErrorKind::StorageFull),
    });
    assert_eq!(status, MMC_FULL);
    assert!(message.starts_with("r1/storage-full: "), "{message}");
}
