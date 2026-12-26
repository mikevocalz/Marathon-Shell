//! QNX 8 probe for marathon-media-core: indexes two pictures into a file
//! database, lists them, reopens the database, pages through the rows one
//! at a time, renders one photo through the editor (photo-engine) and
//! keeps the JPEG in the R1 record store over a file, remounted.
//! Prints `MCG_QNX_PROBE_OK ...` and exits 0, or prints
//! `MCG_QNX_PROBE_FAIL <step>: <error>` and exits 1.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::time::{SystemTime, UNIX_EPOCH};

use image::{ImageFormat, RgbImage};
use marathon_media_core::{
    walk, Edit, FileDevice, Item, Kind, Library, Mount, Query, RecordStore, Store,
};

const THUMB_SIZE: u32 = 64;
/// The probe writes one PNG and one JPEG.
const PICTURES: usize = 2;
/// The editor preview's longer side; the 160x120 picture scales to 64x48.
const PREVIEW_SIDE: u32 = 64;

fn fail(step: &str, e: impl std::fmt::Display) -> String {
    format!("{step}: {e}")
}

/// A fresh folder under the system temp directory, made with std only.
fn scratch() -> Result<PathBuf, String> {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_err(|e| fail("clock", e))?
        .as_nanos();
    let dir = std::env::temp_dir().join(format!("mcg-qnx-probe-{}-{nanos}", std::process::id()));
    fs::create_dir_all(&dir).map_err(|e| fail("mkdir", e))?;
    Ok(dir)
}

fn write_pictures(album: &Path) -> Result<(), String> {
    fs::create_dir_all(album).map_err(|e| fail("mkdir album", e))?;
    // Every channel is reduced mod 256 first, so the casts keep the value.
    #[allow(clippy::cast_possible_truncation, reason = "values are < 256")]
    let picture = RgbImage::from_fn(160, 120, |x, y| {
        image::Rgb([(x % 256) as u8, (y % 256) as u8, ((x + y) % 256) as u8])
    });
    picture
        .save_with_format(album.join("probe.png"), ImageFormat::Png)
        .map_err(|e| fail("write png", e))?;
    picture
        .save_with_format(album.join("probe.jpg"), ImageFormat::Jpeg)
        .map_err(|e| fail("write jpeg", e))?;
    Ok(())
}

fn check_items(items: &[Item], step: &str) -> Result<(), String> {
    if items.len() != PICTURES {
        return Err(format!(
            "{step}: expected {PICTURES} items, got {}",
            items.len()
        ));
    }
    for item in items {
        if item.kind != Kind::Photo || item.width != 160 || item.height != 120 {
            return Err(format!("{step}: unexpected row {item:?}"));
        }
        let thumb_len = if item.thumbnail_path.is_empty() {
            0
        } else {
            fs::metadata(&item.thumbnail_path).map_or(0, |m| if m.is_file() { m.len() } else { 0 })
        };
        if thumb_len == 0 {
            return Err(format!(
                "{step}: no thumbnail, or an empty one, for {}",
                item.path
            ));
        }
    }
    Ok(())
}

/// Every item of the default listing, one per page, following each page's
/// cursor. Returns the items and the number of pages read.
fn page_through(library: &Library) -> Result<(Vec<Item>, usize), String> {
    let mut items = Vec::new();
    let mut from = None;
    let mut pages = 0;
    loop {
        let page = library
            .query(&Query::default(), from, 1)
            .map_err(|e| fail("query", e))?;
        pages += 1;
        if page.items.len() != 1 {
            return Err(format!(
                "query page {pages}: expected 1 item, got {}",
                page.items.len()
            ));
        }
        items.extend(page.items);
        match page.next {
            Some(cursor) if pages < PICTURES => from = Some(cursor),
            Some(_) => return Err(format!("query page {pages}: cursor past the last row")),
            None => break,
        }
    }
    if items[0].id == items[items.len() - 1].id {
        return Err("query: the same row on two pages".to_owned());
    }
    Ok((items, pages))
}

/// One editor preview of `item` with the empty edit: decode, geometry,
/// scale to `PREVIEW_SIDE`, then photo-engine's `processPreview`.
fn check_preview(library: &Library, item: &Item) -> Result<String, String> {
    let preview = library
        .render_preview(item.id, &Edit::default(), PREVIEW_SIDE)
        .map_err(|e| fail("render_preview", e))?;
    let (w, h) = preview.dimensions();
    let want = (PREVIEW_SIDE, PREVIEW_SIDE * 3 / 4);
    if (w, h) != want {
        return Err(format!(
            "render_preview: expected {}x{}, got {w}x{h}",
            want.0, want.1
        ));
    }
    if preview.pixels().all(|p| p.0 == [0, 0, 0, 0]) {
        return Err("render_preview: every pixel is empty".to_owned());
    }
    Ok(format!("{w}x{h}"))
}

/// The probe's JPEG through the R1 record store on a 400-sector file:
/// format, import, remount, read back; the store's photos-left estimate.
fn check_record_store(dir: &Path) -> Result<u64, String> {
    let jpeg = fs::read(dir.join("Pictures/Probe/probe.jpg")).map_err(|e| fail("read jpeg", e))?;
    let file = dir.join("photos.img");
    let device = FileDevice::open(&file, 400).map_err(|e| fail("record device", e))?;
    let mut store = RecordStore::format(device, 0x5eed).map_err(|e| fail("record format", e))?;
    let library = Library::open(
        &dir.join("records.sqlite"),
        dir.join("record-thumbs"),
        THUMB_SIZE,
    )
    .map_err(|e| fail("record library", e))?;
    library
        .import(&mut store, "probe.jpg", &jpeg, Kind::Photo, 0)
        .map_err(|e| fail("record import", e))?;
    drop(store);
    let device = FileDevice::open(&file, 400).map_err(|e| fail("record reopen", e))?;
    let Mount::Ready(mut store) =
        RecordStore::mount(device).map_err(|e| fail("record mount", e))?
    else {
        return Err("record mount: the store is gone".to_owned());
    };
    let entries = store.entries();
    let [entry] = entries.as_slice() else {
        return Err(format!(
            "record mount: expected 1 photo, got {}",
            entries.len()
        ));
    };
    if store.read(entry.id).map_err(|e| fail("record read", e))? != jpeg {
        return Err("record read: the bytes differ".to_owned());
    }
    Ok(store
        .space()
        .map_err(|e| fail("record space", e))?
        .photos_remaining_estimate())
}

fn run(dir: &Path) -> Result<String, String> {
    let root = dir.join("Pictures");
    write_pictures(&root.join("Probe"))?;
    let db = dir.join("db").join("media.sqlite");
    let thumbs = dir.join("thumbnails");

    let added = {
        let library =
            Library::open(&db, thumbs.clone(), THUMB_SIZE).map_err(|e| fail("open", e))?;
        let found = walk(std::slice::from_ref(&root));
        let todo = library
            .reconcile(found)
            .map_err(|e| fail("reconcile", e))?
            .todo;
        let mut added = 0;
        for f in &todo {
            if library.add(f).map_err(|e| fail("add", e))? {
                added += 1;
            }
        }
        let items = library
            .items(Kind::Photo, None)
            .map_err(|e| fail("items", e))?;
        check_items(&items, "items")?;
        added
    };
    if added != PICTURES {
        return Err(format!("add: expected {PICTURES} new rows, got {added}"));
    }

    let library = Library::open(&db, thumbs, THUMB_SIZE).map_err(|e| fail("reopen", e))?;
    let (items, pages) = page_through(&library)?;
    check_items(&items, "query after reopen")?;
    let todo = library
        .reconcile(walk(&[root]))
        .map_err(|e| fail("reconcile after reopen", e))?
        .todo;
    if !todo.is_empty() {
        return Err(format!(
            "reconcile after reopen: {} files to redo",
            todo.len()
        ));
    }
    let preview = check_preview(&library, &items[0])?;
    let left = check_record_store(dir)?;
    Ok(format!(
        "sqlite={} added={added} rows_after_reopen={} pages={pages} album={} preview={preview} record_store=1 photos_left={left}",
        rusqlite::version(),
        items.len(),
        items[0].album
    ))
}

fn main() -> ExitCode {
    let dir = match scratch() {
        Ok(d) => d,
        Err(e) => {
            eprintln!("MCG_QNX_PROBE_FAIL {e}");
            return ExitCode::FAILURE;
        }
    };
    let result = run(&dir);
    let cleanup = fs::remove_dir_all(&dir);
    match (result, cleanup) {
        (Ok(summary), Ok(())) => {
            println!("MCG_QNX_PROBE_OK {summary}");
            ExitCode::SUCCESS
        }
        (Ok(_), Err(e)) => {
            eprintln!("MCG_QNX_PROBE_FAIL cleanup: {e}");
            ExitCode::FAILURE
        }
        (Err(e), _) => {
            eprintln!("MCG_QNX_PROBE_FAIL {e}");
            ExitCode::FAILURE
        }
    }
}
