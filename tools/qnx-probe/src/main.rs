//! QNX 8 probe for marathon-media-core: indexes two pictures into a file
//! database, lists them, reopens the database and checks the rows are still
//! there. Prints `MCG_QNX_PROBE_OK ...` and exits 0, or prints
//! `MCG_QNX_PROBE_FAIL <step>: <error>` and exits 1.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::time::{SystemTime, UNIX_EPOCH};

use image::{ImageFormat, RgbImage};
use marathon_media_core::{walk, Item, Kind, Library, Query};

const THUMB_SIZE: u32 = 64;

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
    if items.len() != 2 {
        return Err(format!("{step}: expected 2 items, got {}", items.len()));
    }
    for item in items {
        if item.kind != Kind::Photo || item.width != 160 || item.height != 120 {
            return Err(format!("{step}: unexpected row {item:?}"));
        }
        if item.thumbnail_path.is_empty() || !Path::new(&item.thumbnail_path).is_file() {
            return Err(format!("{step}: no thumbnail for {}", item.path));
        }
    }
    Ok(())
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

    let library = Library::open(&db, thumbs, THUMB_SIZE).map_err(|e| fail("reopen", e))?;
    let page = library
        .query(&Query::default(), None, 10)
        .map_err(|e| fail("query", e))?;
    check_items(&page.items, "query after reopen")?;
    if page.next.is_some() {
        return Err("query after reopen: cursor past the last page".to_owned());
    }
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
    Ok(format!(
        "sqlite={} added={added} rows_after_reopen={} album={}",
        rusqlite::version(),
        page.items.len(),
        page.items[0].album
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
