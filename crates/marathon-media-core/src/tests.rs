#![allow(clippy::unwrap_used, reason = "tests")]

use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::time::Duration;

use image::DynamicImage;
use rusqlite::params;

use super::*;

#[test]
fn a_scan_finds_albums_thumbnails_and_what_went() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(pictures.join("Trip")).unwrap();
    image::RgbImage::new(1200, 800)
        .save(pictures.join("a.jpg"))
        .unwrap();
    image::RgbImage::new(64, 64)
        .save(pictures.join("Trip/b.png"))
        .unwrap();
    fs::write(pictures.join("Trip/notes.txt"), "x").unwrap();
    let mut lib =
        Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 256).unwrap();
    lib.grace = Duration::ZERO;
    let new = lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo;
    assert_eq!(new.len(), 2);
    assert!(new.iter().all(|f| lib.add(f).unwrap()));
    let albums: Vec<String> = lib.albums().unwrap().iter().map(|a| a.id.clone()).collect();
    assert_eq!(albums.len(), 2);
    assert!(albums.contains(&"Camera Roll".to_owned()) && albums.contains(&"Trip".to_owned()));
    let roll = lib.items(Kind::Photo, Some("Camera Roll")).unwrap();
    assert_eq!(roll[0].width, 1200);
    let thumb = roll[0].thumbnail_path.clone();
    assert!(Path::new(&thumb).extension().is_some_and(|e| e == "jpg"));
    assert_eq!(image::image_dimensions(&thumb).unwrap(), (256, 171));
    assert_eq!(
        lib.reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
            .len(),
        0
    );
    fs::remove_file(pictures.join("a.jpg")).unwrap();
    let gone = lib.reconcile(walk(&[pictures])).unwrap();
    assert!(gone.stale.is_empty());
    assert_eq!(lib.count(Kind::Photo).unwrap(), 1);
    assert!(
        !Path::new(&thumb).exists(),
        "the vanished photo's thumbnail was left behind"
    );
}

/// A file the scan did not see but that is still on disk (its folder
/// could not be read) keeps its row; thumbnails no row uses go.
#[test]
fn a_missed_file_keeps_its_row_and_unused_thumbnails_go() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    image::RgbImage::new(16, 16)
        .save(pictures.join("a.png"))
        .unwrap();
    let thumbs = dir.path().join("thumbs");
    let mut lib = Library::open(&dir.path().join("media.db"), thumbs.clone(), 64).unwrap();
    lib.grace = Duration::ZERO;
    for f in lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo
    {
        lib.add(&f).unwrap();
    }
    // An earlier build's thumbnail, and an unrelated file.
    let leaked = thumbs.join("00000000deadbeef_thumb_v2_256.jpg");
    fs::write(&leaked, "x").unwrap();
    fs::write(thumbs.join("README"), "x").unwrap();

    let done = lib.reconcile(Vec::new()).unwrap();
    assert!(done.stale.is_empty());
    assert_eq!(
        lib.count(Kind::Photo).unwrap(),
        1,
        "row dropped for a file still on disk"
    );
    assert!(!leaked.exists(), "an unused thumbnail stayed");
    assert!(thumbs.join("README").exists());
    let photo = &lib.items(Kind::Photo, None).unwrap()[0];
    let thumb = photo.thumbnail_path.clone();
    assert!(Path::new(&thumb).exists());

    lib.grace = Duration::from_secs(3600);
    fs::write(&leaked, "x").unwrap();
    lib.reconcile(Vec::new()).unwrap();
    assert!(leaked.exists(), "a thumbnail made a moment ago was removed");
}

/// A camera JPEG stored landscape with EXIF orientation 6 (turn 90°
/// clockwise) is a portrait photo, and is listed as one.
#[test]
fn a_sideways_jpeg_reports_its_shown_dimensions() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    let mut jpeg = Vec::new();
    DynamicImage::ImageRgb8(image::RgbImage::new(120, 80))
        .write_to(&mut io::Cursor::new(&mut jpeg), image::ImageFormat::Jpeg)
        .unwrap();
    // APP1 "Exif": a big-endian TIFF header and one IFD entry,
    // Orientation (0x0112) = 6, inserted after the SOI marker.
    let exif: &[u8] = &[
        0xff, 0xe1, 0x00, 0x22, b'E', b'x', b'i', b'f', 0, 0, b'M', b'M', 0, 0x2a, 0, 0, 0, 8, 0,
        1, 0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0,
    ];
    jpeg.splice(2..2, exif.iter().copied());
    fs::write(pictures.join("portrait.jpg"), &jpeg).unwrap();
    let lib = Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
    for f in lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo
    {
        lib.add(&f).unwrap();
    }
    let photo = &lib.items(Kind::Photo, None).unwrap()[0];
    assert_eq!((photo.width, photo.height), (80, 120));
    let thumb = photo.thumbnail_path.clone();
    assert_eq!(image::image_dimensions(&thumb).unwrap(), (43, 64));
}

/// A HEIC photo, which this build cannot decode, is indexed once with
/// no thumbnail; later scans leave it alone instead of decoding it again.
#[test]
fn an_undecodable_photo_is_indexed_once() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    // The first bytes of an ISO-BMFF HEIC file: enough to be one.
    fs::write(
        pictures.join("IMG_0001.HEIC"),
        b"\0\0\0\x18ftypheic\0\0\0\0mif1heic",
    )
    .unwrap();
    let lib = Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
    let new = lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo;
    assert_eq!(new.len(), 1);
    assert!(lib.add(&new[0]).unwrap());
    assert!(
        lib.reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
            .is_empty(),
        "a HEIC file came back for another decode"
    );
    let photos = lib.items(Kind::Photo, None).unwrap();
    assert_eq!(photos.len(), 1);
    assert_eq!(photos[0].thumbnail_path, "");
    assert_eq!(photos[0].width, 0);
    // A row marked by a build that could not decode its format (here a
    // PNG) comes back for a thumbnail once the format decodes.
    let png = pictures.join("old.png");
    image::RgbImage::new(8, 8).save(&png).unwrap();
    lib.db
        .execute(
            "INSERT INTO media (path, type, album, timestamp, thumbnail_path)
             VALUES (?, 'photo', 'Camera Roll', 0, ?)",
            params![png.to_str().unwrap(), NO_THUMBNAIL],
        )
        .unwrap();
    let again = lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo;
    assert_eq!(again.len(), 1);
    assert_eq!(again[0].path(), png.to_str().unwrap());
    assert!(!lib.add(&again[0]).unwrap());
    assert!(lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo
        .is_empty());
    let photos = lib.items(Kind::Photo, Some("Camera Roll")).unwrap();
    let old = photos
        .iter()
        .find(|p| p.path == png.to_str().unwrap())
        .unwrap();
    assert_eq!(old.width, 8);
    let heic = photos.iter().find(|p| p.thumbnail_path.is_empty()).unwrap();
    assert!(lib.delete(heic.id).unwrap());
    assert_eq!(lib.count(Kind::Photo).unwrap(), 1);
}

/// A photo whose file cannot be removed keeps its row, so the library
/// never forgets a picture that is still on disk.
#[test]
fn delete_keeps_the_row_when_the_file_cannot_be_removed() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    let photo = pictures.join("a.jpg");
    image::RgbImage::new(32, 32).save(&photo).unwrap();
    let lib = Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
    for f in lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo
    {
        lib.add(&f).unwrap();
    }
    let id: i64 = lib
        .db
        .query_row(
            "SELECT id FROM media WHERE path = ?",
            [photo.to_str().unwrap()],
            |r| r.get(0),
        )
        .unwrap();
    // Swap the file for a non-empty directory of the same name: remove_file
    // then fails for every user, root included, on Linux and QNX.
    fs::remove_file(&photo).unwrap();
    fs::create_dir(&photo).unwrap();
    fs::write(photo.join("keep"), "x").unwrap();

    assert!(matches!(lib.delete(id), Err(LibraryError::Io { .. })));
    assert_eq!(
        lib.count(Kind::Photo).unwrap(),
        1,
        "row dropped although the file is still there"
    );
}

/// Videos get no thumbnail without a thumbnailer, and are not handed back
/// by every scan; once a host sets one, they get theirs.
#[test]
fn videos_wait_for_a_thumbnailer() {
    fn fake(source: &str, dir: &Path, size: u32) -> Option<String> {
        let thumb = thumb_path(source, dir, size, "jpg");
        fs::create_dir_all(dir).ok()?;
        image::RgbImage::new(4, 4).save(&thumb).ok()?;
        Some(thumb.to_string_lossy().into_owned())
    }
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    fs::write(pictures.join("clip.mp4"), "not really").unwrap();
    let mut lib =
        Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 64).unwrap();
    let roots = std::slice::from_ref(&pictures);
    for f in lib.reconcile(walk(roots)).unwrap().todo {
        assert!(lib.add(&f).unwrap());
    }
    assert!(lib.reconcile(walk(roots)).unwrap().todo.is_empty());
    assert_eq!(lib.items(Kind::Video, None).unwrap()[0].thumbnail_path, "");

    lib.set_video_thumbnailer(fake);
    let todo = lib.reconcile(walk(roots)).unwrap().todo;
    assert_eq!(todo.len(), 1);
    assert!(!lib.add(&todo[0]).unwrap());
    let video = &lib.items(Kind::Video, None).unwrap()[0];
    assert!(Path::new(&video.thumbnail_path).exists());
    assert_eq!(lib.count(Kind::Video).unwrap(), 1);
    assert_eq!(lib.count(Kind::Photo).unwrap(), 0);
}

/// Album names: the folder's, or "Camera Roll" for files directly in a
/// root.
#[test]
fn albums_are_named_by_folder() {
    assert_eq!(album(Path::new("/home/u/Pictures/a.jpg")), "Camera Roll");
    assert_eq!(album(Path::new("/home/u/DCIM/a.jpg")), "Camera Roll");
    assert_eq!(album(Path::new("/home/u/Pictures/Trip/a.jpg")), "Trip");
    assert_eq!(Kind::parse("video"), Some(Kind::Video));
    assert_eq!(Kind::parse("audio"), None);
    let f = Found::new("/p/a.jpg", Kind::Photo, 7);
    assert_eq!(
        (f.path(), f.kind(), f.timestamp()),
        ("/p/a.jpg", Kind::Photo, 7)
    );
}

/// A database written by medialibd before schema versions (`42f4743`, the
/// shell's original table) opens at the current version with every row
/// kept, and the next scan measures its photos again with orientation
/// applied, keeping their thumbnails.
#[test]
fn a_version_0_database_migrates_without_losing_rows() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(pictures.join("Trip")).unwrap();
    let thumbs = dir.path().join("thumbs");
    fs::create_dir_all(&thumbs).unwrap();
    // A sideways photo stored with landscape dimensions, as the old add()
    // did, with its thumbnail; and a video with none.
    let photo = pictures.join("Trip/p.jpg");
    image::RgbImage::new(30, 20).save(&photo).unwrap();
    let photo = photo.to_str().unwrap().to_owned();
    let thumb = thumb_path(&photo, &thumbs, 64, "jpg");
    image::RgbImage::new(4, 4).save(&thumb).unwrap();
    let video = pictures.join("v.mp4");
    fs::write(&video, "x").unwrap();
    let db_path = dir.path().join("media.db");
    {
        let old = rusqlite::Connection::open(&db_path).unwrap();
        old.execute_batch(
            "PRAGMA journal_mode = WAL;
             CREATE TABLE IF NOT EXISTS media (id INTEGER PRIMARY KEY AUTOINCREMENT,
                 path TEXT NOT NULL UNIQUE, type TEXT NOT NULL, album TEXT, timestamp INTEGER NOT NULL,
                 width INTEGER DEFAULT 0, height INTEGER DEFAULT 0, thumbnail_path TEXT);",
        )
        .unwrap();
        old.execute(
            "INSERT INTO media (path, type, album, timestamp, width, height, thumbnail_path)
             VALUES (?, 'photo', 'Trip', 5, 99, 77, ?)",
            params![photo, thumb.to_str().unwrap()],
        )
        .unwrap();
        old.execute(
            "INSERT INTO media (path, type, album, timestamp, thumbnail_path)
             VALUES (?, 'video', 'Camera Roll', 6, '')",
            [video.to_str().unwrap()],
        )
        .unwrap();
    }

    let mut lib = Library::open(&db_path, thumbs.clone(), 64).unwrap();
    lib.grace = Duration::ZERO;
    assert_eq!(schema::version(&lib.db).unwrap(), schema::VERSION);
    let photos = lib.items(Kind::Photo, None).unwrap();
    assert_eq!(photos.len(), 1);
    assert_eq!(
        (photos[0].id, photos[0].width, photos[0].timestamp),
        (1, 99, 5)
    );
    assert_eq!(lib.count(Kind::Video).unwrap(), 1);

    let todo = lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo;
    assert!(thumb.exists(), "the migrated photo's thumbnail was swept");
    assert!(
        todo.iter().any(|f| f.path() == photo),
        "the photo was not measured again"
    );
    for f in &todo {
        lib.add(f).unwrap();
    }
    let p = &lib.items(Kind::Photo, None).unwrap()[0];
    assert_eq!((p.id, p.width, p.height), (1, 30, 20));
    assert_eq!(p.thumbnail_path, thumb.to_str().unwrap());
    assert!(
        lib.reconcile(walk(std::slice::from_ref(&pictures)))
            .unwrap()
            .todo
            .is_empty(),
        "measured rows came back"
    );
    // Opening again is a no-op.
    drop(lib);
    let lib = Library::open(&db_path, thumbs, 64).unwrap();
    assert_eq!(lib.count(Kind::Photo).unwrap(), 1);
}

/// A database from a newer build is refused, not rewritten.
#[test]
fn a_newer_database_is_refused() {
    let dir = tempfile::tempdir().unwrap();
    let db_path = dir.path().join("media.db");
    rusqlite::Connection::open(&db_path)
        .unwrap()
        .pragma_update(None, "user_version", schema::VERSION + 1)
        .unwrap();
    let err = Library::open(&db_path, dir.path().join("thumbs"), 64).err();
    assert!(matches!(
        err,
        Some(LibraryError::Schema { found, supported })
            if found == schema::VERSION + 1 && supported == schema::VERSION
    ));
}

/// Every migration applies to an empty database in order.
#[test]
fn a_new_database_is_made_at_the_current_version() {
    let lib = Library::open(Path::new(":memory:"), PathBuf::from("/nonexistent"), 64).unwrap();
    assert_eq!(schema::version(&lib.db).unwrap(), schema::VERSION);
    assert_eq!(lib.count(Kind::Photo).unwrap(), 0);
}

/// Two processes opening a database from before versioning at the same
/// moment (medialibd and an app) both succeed: neither runs a migration
/// the other already ran.
#[test]
fn openers_racing_on_an_old_database_both_succeed() {
    let dir = tempfile::tempdir().unwrap();
    let db_path = dir.path().join("media.db");
    rusqlite::Connection::open(&db_path)
        .unwrap()
        .execute_batch(
            "CREATE TABLE media (id INTEGER PRIMARY KEY AUTOINCREMENT,
                 path TEXT NOT NULL UNIQUE, type TEXT NOT NULL, album TEXT, timestamp INTEGER NOT NULL,
                 width INTEGER DEFAULT 0, height INTEGER DEFAULT 0, thumbnail_path TEXT);",
        )
        .unwrap();
    let start = std::sync::Barrier::new(8);
    std::thread::scope(|s| {
        let openers: Vec<_> = (0..8)
            .map(|_| {
                s.spawn(|| {
                    start.wait();
                    Library::open(&db_path, dir.path().join("thumbs"), 64).map(|_| ())
                })
            })
            .collect();
        for o in openers {
            let opened = o.join().unwrap();
            assert!(opened.is_ok(), "{opened:?}");
        }
    });
    let lib = Library::open(&db_path, dir.path().join("thumbs"), 64).unwrap();
    assert_eq!(schema::version(&lib.db).unwrap(), schema::VERSION);
}

/// Measuring an old row again never loses what it had: a photo that can
/// no longer be read keeps its size and thumbnail, and a video with no
/// thumbnailer keeps the thumbnail an earlier one made.
#[test]
fn measuring_again_keeps_what_cannot_be_redone() {
    let dir = tempfile::tempdir().unwrap();
    let pictures = dir.path().join("Pictures");
    fs::create_dir_all(&pictures).unwrap();
    let thumbs = dir.path().join("thumbs");
    fs::create_dir_all(&thumbs).unwrap();
    let photo = pictures.join("broken.jpg");
    fs::write(&photo, "not a jpeg any more").unwrap();
    let video = pictures.join("v.mp4");
    fs::write(&video, "x").unwrap();
    let old_thumb = |p: &Path| {
        let t = thumb_path(p.to_str().unwrap(), &thumbs, 64, "jpg");
        image::RgbImage::new(4, 4).save(&t).unwrap();
        t.to_str().unwrap().to_owned()
    };
    let (photo_thumb, video_thumb) = (old_thumb(&photo), old_thumb(&video));
    let mut lib = Library::open(&dir.path().join("media.db"), thumbs, 64).unwrap();
    lib.grace = Duration::ZERO;
    for (path, kind, thumb) in [
        (&photo, "photo", &photo_thumb),
        (&video, "video", &video_thumb),
    ] {
        lib.db
            .execute(
                "INSERT INTO media (path, type, album, timestamp, width, height, thumbnail_path, measured)
                 VALUES (?, ?, 'Camera Roll', 1, 99, 77, ?, 0)",
                params![path.to_str().unwrap(), kind, thumb],
            )
            .unwrap();
    }
    let roots = std::slice::from_ref(&pictures);
    let todo = lib.reconcile(walk(roots)).unwrap().todo;
    assert_eq!(todo.len(), 2);
    for f in &todo {
        assert!(!lib.add(f).unwrap());
    }
    let p = &lib.items(Kind::Photo, None).unwrap()[0];
    assert_eq!((p.width, p.height), (99, 77));
    assert_eq!(p.thumbnail_path, photo_thumb);
    let v = &lib.items(Kind::Video, None).unwrap()[0];
    assert_eq!(v.thumbnail_path, video_thumb);
    lib.reconcile(walk(roots)).unwrap();
    assert!(Path::new(&photo_thumb).exists() && Path::new(&video_thumb).exists());
}

/// A library of three photos in Trip, ids in timestamp order.
fn trip(dir: &Path) -> (Library, Vec<i64>) {
    let pictures = dir.join("Pictures");
    fs::create_dir_all(pictures.join("Trip")).unwrap();
    for (i, name) in ["a", "b", "c"].iter().enumerate() {
        let path = pictures.join(format!("Trip/{name}.png"));
        image::RgbImage::new(8, 8).save(&path).unwrap();
        let t = std::time::UNIX_EPOCH + Duration::from_secs(1_000 + i as u64);
        fs::File::options()
            .write(true)
            .open(&path)
            .unwrap()
            .set_modified(t)
            .unwrap();
    }
    let lib = Library::open(&dir.join("media.db"), dir.join("thumbs"), 16).unwrap();
    for f in lib
        .reconcile(walk(std::slice::from_ref(&pictures)))
        .unwrap()
        .todo
    {
        lib.add(&f).unwrap();
    }
    let mut ids: Vec<i64> = lib
        .items(Kind::Photo, None)
        .unwrap()
        .iter()
        .map(|i| i.id)
        .collect();
    ids.reverse();
    (lib, ids)
}

const DAY_MS: i64 = 24 * 60 * 60 * 1000;
/// A trusted time: 2026-06-01.
const JUNE: i64 = CLOCK_FLOOR_MS + 151 * DAY_MS;

/// Trashed items leave every listing and count but `trashed()`, come back
/// on restore with their favourite kept, and survive reopening.
#[test]
fn trash_hides_and_restore_brings_back() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    assert_eq!(lib.set_favourite(&[ids[0], 9_999], true).unwrap(), 1);
    assert_eq!(
        lib.set_favourite(&[ids[0]], true).unwrap(),
        0,
        "already one"
    );
    assert_eq!(lib.trash(&[ids[0], ids[1]], 5 * DAY_MS).unwrap(), 2);
    assert_eq!(
        lib.trash(&[ids[0]], 6 * DAY_MS).unwrap(),
        0,
        "trashed twice"
    );

    assert_eq!(lib.count(Kind::Photo).unwrap(), 1);
    let left: Vec<i64> = lib
        .items(Kind::Photo, None)
        .unwrap()
        .iter()
        .map(|i| i.id)
        .collect();
    assert_eq!(left, [ids[2]]);
    assert_eq!(lib.items(Kind::Photo, Some("Trip")).unwrap().len(), 1);
    assert_eq!(lib.albums().unwrap()[0].photo_count, 1);
    assert!(
        lib.favourites().unwrap().is_empty(),
        "a trashed favourite listed"
    );
    let trashed = lib.trashed().unwrap();
    assert_eq!(trashed.len(), 2);
    assert!(trashed.iter().all(|i| i.trashed_at == Some(5 * DAY_MS)));

    drop(lib);
    let lib = Library::open(&dir.path().join("media.db"), dir.path().join("thumbs"), 16).unwrap();
    assert_eq!(lib.trashed().unwrap().len(), 2);
    assert_eq!(lib.restore(&[ids[0], ids[2]]).unwrap(), 1);
    assert_eq!(lib.count(Kind::Photo).unwrap(), 2);
    let fav = lib.favourites().unwrap();
    assert_eq!((fav.len(), fav[0].id, fav[0].trashed_at), (1, ids[0], None));
    assert!(fav[0].favourite);
}

/// Items trashed 30 days ago or more are deleted, file and thumbnail;
/// newer ones stay restorable; a file that cannot be removed keeps its row
/// in the trash for the next purge.
#[test]
fn the_trash_empties_after_thirty_days() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    let items = lib.items(Kind::Photo, None).unwrap();
    let path = |id| items.iter().find(|i| i.id == id).unwrap().clone();
    let (old, new) = (path(ids[0]), path(ids[1]));
    let now = JUNE;
    lib.trash(&[ids[0]], now - TRASH_DAYS * DAY_MS).unwrap();
    lib.trash(&[ids[1]], now - TRASH_DAYS * DAY_MS + 1).unwrap();

    let purged = lib.purge_expired(now).unwrap();
    assert_eq!(purged.deleted, [ids[0]]);
    assert!(purged.failed.is_empty());
    assert!(!Path::new(&old.path).exists() && !Path::new(&old.thumbnail_path).exists());
    assert!(Path::new(&new.path).exists());
    assert_eq!(lib.trashed().unwrap().len(), 1);

    // A folder where the file was cannot be removed as a file.
    fs::remove_file(&new.path).unwrap();
    fs::create_dir(&new.path).unwrap();
    let purged = lib.purge_expired(now + DAY_MS).unwrap();
    assert_eq!(purged.deleted, Vec::<i64>::new());
    assert_eq!(purged.failed.len(), 1);
    assert_eq!(lib.trashed().unwrap()[0].id, ids[1]);
}

/// A trash or restore naming an id that does not exist changes nothing
/// for that id and still applies to the rest.
#[test]
fn trash_skips_unknown_ids() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    assert_eq!(lib.trash(&[ids[0], 12_345], DAY_MS).unwrap(), 1);
    assert_eq!(lib.restore(&[12_345]).unwrap(), 0);
    assert_eq!(lib.trashed().unwrap().len(), 1);
}

/// Items trashed while the clock read 1970 are not purged the moment the
/// network sets it: they get a fresh 30 days from then. A purge with an
/// unset clock deletes nothing, and a clock set back never purges early.
#[test]
fn an_unset_clock_never_empties_the_trash() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    lib.trash(&[ids[0]], 5_000).unwrap();
    lib.trash(&[ids[1]], JUNE).unwrap();
    let expiry = |id| {
        lib.trashed()
            .unwrap()
            .iter()
            .find(|i| i.id == id)
            .unwrap()
            .trash_expires_at_ms()
    };
    assert_eq!(expiry(ids[0]), None, "a 1970 trash time has no expiry yet");
    assert_eq!(expiry(ids[1]), Some(JUNE + TRASH_DAYS * DAY_MS));
    assert_eq!(
        lib.purge_expired(40 * DAY_MS).unwrap().deleted,
        Vec::<i64>::new()
    );
    assert_eq!(lib.trashed().unwrap().len(), 2);

    let set = JUNE + DAY_MS;
    assert_eq!(lib.purge_expired(set).unwrap().deleted, Vec::<i64>::new());
    let first = lib.trashed().unwrap();
    let boot = first.iter().find(|i| i.id == ids[0]).unwrap();
    assert_eq!(boot.trashed_at, Some(set));
    assert_eq!(expiry(ids[0]), Some(set + TRASH_DAYS * DAY_MS));
    assert_eq!(
        lib.purge_expired(set + TRASH_DAYS * DAY_MS - 1)
            .unwrap()
            .deleted,
        [ids[1]],
        "the reported expiry is when the purge deletes it"
    );
    // Back to before either was trashed: nothing is old enough.
    assert_eq!(
        lib.purge_expired(JUNE - DAY_MS).unwrap().deleted,
        Vec::<i64>::new()
    );
    let purged = lib.purge_expired(set + TRASH_DAYS * DAY_MS).unwrap();
    assert_eq!(purged.deleted, [ids[0]]);
}

/// An album names its cover photo's id and thumbnail, both of the photo
/// at `cover_path`; a trashed cover gives way to the next photo.
#[test]
fn an_album_names_its_cover_and_its_thumbnail() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    let cover = |lib: &Library| lib.albums().unwrap().remove(0);
    let first = cover(&lib);
    let item = |id| {
        lib.items(Kind::Photo, None)
            .unwrap()
            .into_iter()
            .find(|i| i.id == id)
            .unwrap()
    };
    let a = item(ids[0]);
    assert_eq!(
        (
            first.cover_id,
            &first.cover_path,
            &first.cover_thumbnail_path
        ),
        (a.id, &a.path, &a.thumbnail_path)
    );
    assert!(Path::new(&first.cover_thumbnail_path).is_file());

    lib.trash(&[ids[0]], JUNE).unwrap();
    let b = item(ids[1]);
    let next = cover(&lib);
    assert_eq!(
        (next.cover_id, next.cover_thumbnail_path, next.photo_count),
        (b.id, b.thumbnail_path, 2)
    );
}

/// Deleting from the trash removes only trashed items.
#[test]
fn delete_trashed_leaves_the_library_alone() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, ids) = trip(dir.path());
    lib.trash(&[ids[0]], JUNE).unwrap();
    let purged = lib.delete_trashed(&[ids[0], ids[1], 12_345]).unwrap();
    assert_eq!(purged.deleted, [ids[0]]);
    assert_eq!(lib.count(Kind::Photo).unwrap(), 2);
    assert_eq!(lib.trashed().unwrap().len(), 0);
}

/// A library of `n` rows written straight to the index: photos in four
/// albums with some timestamps shared, every seventh a video, every fifth
/// a favourite, every eleventh trashed.
fn big(n: i64) -> Library {
    let lib = Library::open(Path::new(":memory:"), PathBuf::from("/nonexistent"), 64).unwrap();
    let tx = lib.db.unchecked_transaction().unwrap();
    {
        let mut add = tx
            .prepare(
                "INSERT INTO media (path, type, album, timestamp, favourite, trashed_at, measured)
                 VALUES (?, ?, ?, ?, ?, ?, 1)",
            )
            .unwrap();
        for i in 0..n {
            add.execute(params![
                format!("/p/{i}.jpg"),
                if i % 7 == 0 { "video" } else { "photo" },
                ["Trip", "Home", "Work", "Camera Roll"][usize::try_from(i % 4).unwrap()],
                i / 3,
                i % 5 == 0,
                (i % 11 == 0).then_some(JUNE + i),
            ])
            .unwrap();
        }
    }
    tx.commit().unwrap();
    lib
}

/// Every page of `q`, `limit` at a time; with the slowest page's time.
fn pages(lib: &Library, q: &Query<'_>, limit: u32) -> (Vec<Item>, Duration) {
    let (mut all, mut from, mut slowest) = (Vec::new(), None, Duration::ZERO);
    loop {
        let start = std::time::Instant::now();
        let page = lib.query(q, from, limit).unwrap();
        slowest = slowest.max(start.elapsed());
        assert!(page.items.len() <= limit as usize);
        all.extend(page.items);
        match page.next {
            Some(next) => from = Some(next),
            None => return (all, slowest),
        }
    }
}

/// Paging 10 000 rows 100 at a time returns each matching row once, in
/// order, the same as one big page; ties on time are broken by id; the
/// slowest page stays under 50 ms (debug build), because each page starts
/// at its cursor instead of skipping rows.
#[test]
#[allow(clippy::print_stderr, reason = "the timings go in the test log")]
fn ten_thousand_rows_page_in_order() {
    let lib = big(10_000);
    let queries = [
        (
            "photos",
            Query {
                kind: Some(Kind::Photo),
                ..Query::default()
            },
        ),
        ("everything", Query::default()),
        (
            "Trip",
            Query {
                kind: Some(Kind::Photo),
                album: Some("Trip"),
                ..Query::default()
            },
        ),
        (
            "favourites",
            Query {
                favourites: true,
                ..Query::default()
            },
        ),
        (
            "trash",
            Query {
                trashed: true,
                ..Query::default()
            },
        ),
    ];
    for (name, q) in &queries {
        let whole = lib.query(q, None, 20_000).unwrap();
        assert!(whole.next.is_none());
        let (paged, slowest) = pages(&lib, q, 100);
        eprintln!(
            "{name}: {} rows, slowest page of 100 {slowest:?}",
            paged.len()
        );
        let ids = |items: &[Item]| items.iter().map(|i| i.id).collect::<Vec<_>>();
        assert_eq!(ids(&paged), ids(&whole.items), "{name}");
        assert!(slowest < Duration::from_millis(50), "{name}: {slowest:?}");
        let key = |i: &Item| {
            if q.trashed {
                i.trashed_at.unwrap()
            } else {
                i.timestamp
            }
        };
        assert!(paged
            .windows(2)
            .all(|w| (key(&w[0]), w[0].id) > (key(&w[1]), w[1].id)));
    }
    let photos = lib.query(&queries[0].1, None, 20_000).unwrap().items;
    assert_eq!(
        photos.len(),
        10_000 - 10_000 / 7 - 1 - (10_000 / 11 + 1 - 10_000 / 77 - 1)
    );
    assert!(photos
        .iter()
        .all(|p| p.kind == Kind::Photo && p.trashed_at.is_none()));
}

/// A page boundary is stable: rows added at the top after the first page
/// do not shift the next one, and an empty result has no next page.
#[test]
fn a_cursor_survives_new_rows() {
    let lib = big(300);
    let q = Query {
        kind: Some(Kind::Photo),
        ..Query::default()
    };
    let first = lib.query(&q, None, 50).unwrap();
    let expected = lib.query(&q, first.next, 50).unwrap();
    lib.db
        .execute(
            "INSERT INTO media (path, type, album, timestamp) VALUES ('/p/new.jpg', 'photo', 'Trip', 9999)",
            [],
        )
        .unwrap();
    let second = lib.query(&q, first.next, 50).unwrap();
    let ids = |p: &Page| p.items.iter().map(|i| i.id).collect::<Vec<_>>();
    assert_eq!(ids(&second), ids(&expected));
    let none = lib
        .query(
            &Query {
                album: Some("Nowhere"),
                ..Query::default()
            },
            None,
            50,
        )
        .unwrap();
    assert!(none.items.is_empty() && none.next.is_none());
    // Rows with no album are listed as "" and found by it.
    lib.db
        .execute(
            "INSERT INTO media (path, type, timestamp) VALUES ('/p/loose.jpg', 'photo', 1)",
            [],
        )
        .unwrap();
    let loose = lib
        .query(
            &Query {
                album: Some(""),
                ..Query::default()
            },
            None,
            50,
        )
        .unwrap();
    assert_eq!(loose.items.len(), 1);
    assert_eq!(loose.items[0].album, "");
}

/// The paged queries walk an index in order instead of sorting, for each
/// kind of listing, first page and later ones.
#[test]
#[allow(clippy::print_stderr, reason = "the plans go in the test log")]
fn listings_use_an_index_in_order() {
    let lib = big(10);
    let photos = Query {
        kind: Some(Kind::Photo),
        ..Query::default()
    };
    let all = Query::default();
    let album = |a| Query {
        album: Some(a),
        ..all
    };
    let queries = [
        all,
        photos,
        Query {
            kind: Some(Kind::Video),
            ..all
        },
        album("Trip"),
        Query {
            kind: Some(Kind::Photo),
            ..album("Trip")
        },
        album(""),
        Query {
            favourites: true,
            ..all
        },
        Query {
            favourites: true,
            ..photos
        },
        Query {
            trashed: true,
            ..all
        },
        Query {
            trashed: true,
            ..photos
        },
        Query {
            trashed: true,
            ..album("Trip")
        },
    ];
    for q in &queries {
        for from in [None, Some(Cursor { key: 5, id: 5 })] {
            let (sql, args) = page::sql(q, from, 10);
            let plan: Vec<String> = lib
                .db
                .prepare(&format!("EXPLAIN QUERY PLAN {sql}"))
                .unwrap()
                .query_map(rusqlite::params_from_iter(args), |r| r.get(3))
                .unwrap()
                .collect::<rusqlite::Result<_>>()
                .unwrap();
            let plan = plan.join(" / ");
            eprintln!("{q:?} from {from:?}: {plan}");
            assert!(
                !plan.contains("TEMP B-TREE") && plan.contains("USING INDEX"),
                "{plan}"
            );
        }
    }
}

/// A library with an in-memory store of `total` bytes holding `kept`
/// photos and `trashed` trashed ones (trashed oldest first), 100 bytes
/// each, and no reserve: these test the trash, not the headroom.
fn full(
    dir: &Path,
    total: u64,
    kept: usize,
    trashed: usize,
) -> (Library, MemoryStore, Vec<i64>, Vec<i64>) {
    let lib = Library::open(&dir.join("lib.db"), dir.join("thumbs"), 64).unwrap();
    let mut store = MemoryStore::with_reserve(total, 0);
    let mut add = |n: usize| {
        lib.import(
            &mut store,
            &format!("p{n}.jpg"),
            &[0; 100],
            Kind::Photo,
            JUNE,
        )
        .unwrap()
    };
    let keep: Vec<i64> = (0..kept).map(&mut add).collect();
    let bin: Vec<i64> = (kept..kept + trashed).map(&mut add).collect();
    for (age, id) in bin.iter().enumerate() {
        lib.trash(&[*id], JUNE + i64::try_from(age).unwrap())
            .unwrap();
    }
    (lib, store, keep, bin)
}

fn ids_in(lib: &Library) -> Vec<i64> {
    let mut ids: Vec<i64> = lib
        .db
        .prepare("SELECT id FROM media ORDER BY id")
        .unwrap()
        .query_map([], |r| r.get(0))
        .unwrap()
        .collect::<rusqlite::Result<_>>()
        .unwrap();
    ids.sort_unstable();
    ids
}

#[test]
fn a_store_reports_what_is_used_free_and_left() {
    let dir = tempfile::tempdir().unwrap();
    let (_, store, _, _) = full(dir.path(), 1000, 3, 1);
    let space = store.space().unwrap();
    assert_eq!((space.used, space.total, space.files), (400, 1000, 4));
    assert_eq!((space.free(), space.photos_remaining_estimate()), (600, 6));
}

#[test]
fn photos_remaining_is_estimated_above_the_reserve() {
    let dir = tempfile::tempdir().unwrap();
    let lib = Library::open(&dir.path().join("lib.db"), dir.path().join("thumbs"), 64).unwrap();
    let mut store = MemoryStore::new(RESERVE + 690_000);
    // Nothing stored yet: R1's mean frame.
    assert_eq!(store.space().unwrap().photos_remaining_estimate(), 10);
    for (n, len) in [50_000, 70_000].into_iter().enumerate() {
        lib.import(
            &mut store,
            &format!("p{n}.jpg"),
            &vec![0; len],
            Kind::Photo,
            JUNE,
        )
        .unwrap();
    }
    // 570 000 above the reserve over a mean of 60 000.
    assert_eq!(store.space().unwrap().photos_remaining_estimate(), 9);
    assert_eq!(
        MemoryStore::new(RESERVE - 1)
            .space()
            .unwrap()
            .photos_remaining_estimate(),
        0
    );
}

#[test]
fn the_reserve_always_fits_a_worst_case_frame() {
    let dir = tempfile::tempdir().unwrap();
    let lib = Library::open(&dir.path().join("lib.db"), dir.path().join("thumbs"), 64).unwrap();
    let mut store = MemoryStore::new(RESERVE + 200_000);
    let import = |store: &mut MemoryStore, name: &str, len: usize| {
        lib.import(store, name, &vec![0; len], Kind::Photo, JUNE)
    };
    let a = import(&mut store, "a.jpg", 100_000).unwrap();
    let b = import(&mut store, "b.jpg", 100_000).unwrap();
    // Exactly the reserve is free: not full, and R1's largest frame fits.
    assert!(!store.space().unwrap().is_full());
    let worst = import(&mut store, "worst.jpg", 121_000).unwrap();
    let space = store.space().unwrap();
    assert!(space.is_full());
    assert_eq!(space.photos_remaining_estimate(), 0);

    // Full with no trash: even a tiny photo is refused, nothing deleted.
    let err = import(&mut store, "tiny.jpg", 1_000).unwrap_err();
    assert!(
        matches!(
            err,
            LibraryError::StorageFull {
                needed: RESERVE,
                free: 10_072
            }
        ),
        "{err}"
    );
    assert_eq!(ids_in(&lib), [a, b, worst]);

    // One trashed photo does not bring back the reserve: still refused,
    // and the trash is left alone.
    lib.trash(&[a], JUNE).unwrap();
    assert!(import(&mut store, "tiny.jpg", 1_000).is_err());
    assert_eq!(ids_in(&lib), [a, b, worst]);

    // Two do: both go, oldest first, and the kept frame stays.
    lib.trash(&[b], JUNE + 1).unwrap();
    let tiny = import(&mut store, "tiny.jpg", 1_000).unwrap();
    assert_eq!(ids_in(&lib), [worst, tiny]);
}

#[test]
fn a_full_store_empties_the_oldest_trash_first() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, mut store, keep, bin) = full(dir.path(), 500, 2, 3);
    // 500 used of 500: a 150-byte photo needs the two oldest trashed.
    let new = lib
        .import(&mut store, "new.jpg", &[0; 150], Kind::Photo, JUNE)
        .unwrap();
    let mut left = keep;
    left.extend([bin[2], new]);
    assert_eq!(ids_in(&lib), left);
    assert_eq!(store.space().unwrap().used, 450);
}

#[test]
fn a_full_store_with_no_trash_refuses_and_deletes_nothing() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, mut store, keep, _) = full(dir.path(), 300, 3, 0);
    let err = lib
        .import(&mut store, "new.jpg", &[0; 100], Kind::Photo, JUNE)
        .unwrap_err();
    assert!(
        matches!(
            err,
            LibraryError::StorageFull {
                needed: 100,
                free: 0
            }
        ),
        "{err}"
    );
    assert!(err.to_string().starts_with(STORAGE_FULL));
    assert_eq!(ids_in(&lib), keep);
    assert!(!store.contains(Path::new("/memory/new.jpg")));
}

#[test]
fn a_photo_the_trash_cannot_make_room_for_leaves_the_trash_alone() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, mut store, keep, bin) = full(dir.path(), 400, 2, 2);
    let err = lib
        .import(&mut store, "huge.jpg", &[0; 250], Kind::Photo, JUNE)
        .unwrap_err();
    assert!(
        matches!(
            err,
            LibraryError::StorageFull {
                needed: 250,
                free: 200
            }
        ),
        "{err}"
    );
    assert_eq!(ids_in(&lib), [keep, bin].concat());
}

#[test]
fn a_directory_store_writes_new_files_and_counts_them() {
    let dir = tempfile::tempdir().unwrap();
    let mut store = DirectoryStore::new(dir.path().join("DCIM/Camera"), Some(1_000));
    let path = store.write("a.jpg", &[1; 300]).unwrap();
    assert_eq!(fs::read(&path).unwrap().len(), 300);
    let space = store.space().unwrap();
    assert_eq!((space.used, space.files, space.free()), (300, 1, 700));
    assert!(matches!(
        store.write("a.jpg", &[2; 10]),
        Err(LibraryError::Io { .. })
    ));
    assert_eq!(fs::read(&path).unwrap(), vec![1; 300]);
}

#[test]
fn trashed_at_the_same_moment_goes_in_id_order() {
    let dir = tempfile::tempdir().unwrap();
    let (lib, mut store, keep, bin) = full(dir.path(), 400, 1, 3);
    lib.restore(&bin).unwrap();
    lib.trash(&bin, JUNE).unwrap();
    lib.import(&mut store, "new.jpg", &[0; 100], Kind::Photo, JUNE)
        .unwrap();
    let left = ids_in(&lib);
    assert!(!left.contains(&bin[0]) && left.contains(&bin[1]) && left.contains(&keep[0]));
}

#[test]
fn trash_outside_the_store_is_not_counted_or_deleted() {
    let dir = tempfile::tempdir().unwrap();
    let lib = Library::open(&dir.path().join("lib.db"), dir.path().join("thumbs"), 64).unwrap();
    let elsewhere = dir.path().join("Pictures/Old/a.jpg");
    fs::create_dir_all(elsewhere.parent().unwrap()).unwrap();
    fs::write(&elsewhere, [0; 500]).unwrap();
    lib.add(&Found::new(elsewhere.to_str().unwrap(), Kind::Photo, JUNE))
        .unwrap();
    let old = ids_in(&lib);
    lib.trash(&old, JUNE).unwrap();
    let mut store = DirectoryStore::new(dir.path().join("DCIM"), Some(50));
    let err = lib
        .import(&mut store, "new.jpg", &[0; 100], Kind::Photo, JUNE)
        .unwrap_err();
    assert!(matches!(err, LibraryError::StorageFull { .. }), "{err}");
    assert_eq!(ids_in(&lib), old);
    assert!(elsewhere.exists());
}
