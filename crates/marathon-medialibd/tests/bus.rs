//! marathon-medialibd on a private bus, as Gallery calls it.

#![allow(clippy::unwrap_used, reason = "tests")]

use std::collections::HashMap;
use std::time::Duration;

use futures_lite::StreamExt;
use marathon_rt::testing::PrivateBus;
use zbus::OwnedVariant as OwnedValue;
use zbus::{Connection, MatchRule, MessageStream};

const BUS: &str = "org.marathonos.MediaLibrary";
const PATH: &str = "/org/marathonos/Shell/MediaLibrary";
const INTERFACE: &str = "org.marathonos.Shell.MediaLibrary1";

async fn call<R: serde::de::DeserializeOwned + zbus::Type>(
    bus: &Connection,
    method: &str,
    body: &(impl serde::Serialize + zbus::DynamicType),
) -> zbus::Result<R> {
    bus.call_method(Some(BUS), PATH, Some(INTERFACE), method, body)
        .await?
        .body()
        .deserialize()
}

/// Waits up to ten seconds for the next message on `stream`.
async fn next(stream: &mut MessageStream) -> bool {
    futures_lite::future::or(async { stream.next().await.is_some() }, async {
        async_io::Timer::after(Duration::from_secs(10)).await;
        false
    })
    .await
}

/// New photos in an album folder of Pictures and in a DCIM folder made
/// while the daemon runs are found without anyone asking for a scan.
#[test]
fn new_photos_in_album_folders_and_dcim_are_found() {
    let Some(mut bus) = PrivateBus::start() else {
        return;
    };
    let home = tempfile::tempdir().unwrap();
    let trip = home.path().join("Pictures/Trip");
    std::fs::create_dir_all(&trip).unwrap();
    async_io::block_on(async {
        let _shell = bus.shell(&[]).await.unwrap();
        bus.run(env!("CARGO_BIN_EXE_marathon-medialibd"), home.path(), BUS)
            .await
            .unwrap();
        let app = bus.connect().await.unwrap();
        let rule = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .interface(INTERFACE)
            .member("ScanComplete")
            .build();
        let mut done = MessageStream::for_match_rule(rule.unwrap(), &app, None)
            .await
            .unwrap();
        // The daemon is up once it answers; its watches are set before it
        // takes its bus name.
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 0);

        image::RgbImage::new(64, 48)
            .save(trip.join("a.png"))
            .unwrap();
        assert!(
            next(&mut done).await,
            "no scan after a photo in Pictures/Trip"
        );
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 1);

        let camera = home.path().join("DCIM/Camera");
        std::fs::create_dir_all(&camera).unwrap();
        image::RgbImage::new(64, 48)
            .save(camera.join("b.png"))
            .unwrap();
        loop {
            assert!(
                next(&mut done).await,
                "no scan after a photo in DCIM/Camera"
            );
            if call::<i32>(&app, "PhotoCount", &()).await.unwrap() == 2 {
                break;
            }
        }
    });
}

#[test]
fn a_scan_finds_the_pictures() {
    let Some(mut bus) = PrivateBus::start() else {
        return;
    };
    let home = tempfile::tempdir().unwrap();
    let pictures = home.path().join("Pictures/Trip");
    std::fs::create_dir_all(&pictures).unwrap();
    image::RgbImage::new(64, 48)
        .save(pictures.join("a.png"))
        .unwrap();
    async_io::block_on(async {
        let _shell = bus.shell(&[]).await.unwrap();
        bus.run(env!("CARGO_BIN_EXE_marathon-medialibd"), home.path(), BUS)
            .await
            .unwrap();
        let app = bus.connect().await.unwrap();
        let rule = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .interface(INTERFACE)
            .member("ScanComplete")
            .build();
        let mut done = MessageStream::for_match_rule(rule.unwrap(), &app, None)
            .await
            .unwrap();
        call::<()>(&app, "ScanLibraryAsync", &()).await.unwrap();
        let finished = futures_lite::future::or(async { done.next().await.is_some() }, async {
            async_io::Timer::after(Duration::from_secs(10)).await;
            false
        });
        assert!(finished.await);
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 1);
        let photos: Vec<OwnedValue> = call(&app, "GetPhotos", &("Trip",)).await.unwrap();
        let photo =
            HashMap::<String, OwnedValue>::try_from(photos.into_iter().next().unwrap()).unwrap();
        let path = String::try_from(photo["path"].try_clone().unwrap()).unwrap();
        assert!(path.starts_with("file://") && path.ends_with("Trip/a.png"));
    });
}

async fn call2<R: serde::de::DeserializeOwned + zbus::Type>(
    bus: &Connection,
    method: &str,
    body: &(impl serde::Serialize + zbus::DynamicType),
) -> zbus::Result<R> {
    bus.call_method(
        Some(BUS),
        PATH,
        Some("org.marathonos.Shell.MediaLibrary2"),
        method,
        body,
    )
    .await?
    .body()
    .deserialize()
}

fn rows(values: Vec<OwnedValue>) -> Vec<HashMap<String, OwnedValue>> {
    values
        .into_iter()
        .map(|v| HashMap::try_from(v).unwrap())
        .collect()
}

fn int(row: &HashMap<String, OwnedValue>, key: &str) -> i64 {
    match &*row[key] {
        zbus::Variant::I32(n) => i64::from(*n),
        zbus::Variant::I64(n) => *n,
        _ => i64::MIN,
    }
}

/// `MediaLibrary2`: a trashed photo leaves `MediaLibrary1`'s lists and
/// comes back on restore; favourites are listed; `MediaLibrary1` rows keep
/// their shape.
#[test]
fn favourites_and_the_trash_over_the_bus() {
    let Some(mut bus) = PrivateBus::start() else {
        return;
    };
    let home = tempfile::tempdir().unwrap();
    let trip = home.path().join("Pictures/Trip");
    std::fs::create_dir_all(&trip).unwrap();
    for name in ["a.png", "b.png"] {
        image::RgbImage::new(8, 8).save(trip.join(name)).unwrap();
    }
    async_io::block_on(async {
        let _shell = bus.shell(&[]).await.unwrap();
        bus.run(env!("CARGO_BIN_EXE_marathon-medialibd"), home.path(), BUS)
            .await
            .unwrap();
        let app = bus.connect().await.unwrap();
        let rule = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .interface(INTERFACE)
            .member("ScanComplete")
            .build();
        let mut done = MessageStream::for_match_rule(rule.unwrap(), &app, None)
            .await
            .unwrap();
        call::<()>(&app, "ScanLibraryAsync", &()).await.unwrap();
        assert!(next(&mut done).await);
        let all = rows(call(&app, "GetAllPhotos", &()).await.unwrap());
        assert_eq!(all.len(), 2);
        let mut keys: Vec<&str> = all[0].keys().map(String::as_str).collect();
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
            ],
            "MediaLibrary1 rows changed shape"
        );
        let (a, b) = (int(&all[0], "id"), int(&all[1], "id"));
        let (a, b) = (i32::try_from(a).unwrap(), i32::try_from(b).unwrap());

        let days: OwnedValue = app
            .call_method(
                Some(BUS),
                PATH,
                Some("org.freedesktop.DBus.Properties"),
                "Get",
                &("org.marathonos.Shell.MediaLibrary2", "TrashDays"),
            )
            .await
            .unwrap()
            .body()
            .deserialize()
            .unwrap();
        assert_eq!(i32::try_from(days).unwrap(), 30);

        assert_eq!(
            call2::<i32>(&app, "SetFavourite", &(vec![a, 99_999], true))
                .await
                .unwrap(),
            1
        );
        let favs = rows(call2(&app, "GetFavourites", &()).await.unwrap());
        assert_eq!(int(&favs[0], "id"), i64::from(a));

        assert_eq!(call2::<i32>(&app, "Trash", &(vec![a],)).await.unwrap(), 1);
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 1);
        let left = rows(call(&app, "GetPhotos", &("Trip",)).await.unwrap());
        assert_eq!(int(&left[0], "id"), i64::from(b));
        let trashed = rows(call2(&app, "GetTrashed", &()).await.unwrap());
        assert_eq!(trashed.len(), 1);
        assert!(int(&trashed[0], "trashedAt") > 0);
        assert_eq!(
            String::try_from(trashed[0]["type"].try_clone().unwrap()).unwrap(),
            "photo"
        );
        assert!(bool::try_from(trashed[0]["favourite"].try_clone().unwrap()).unwrap());

        assert_eq!(
            call2::<i32>(&app, "Restore", &(vec![a, b],)).await.unwrap(),
            1
        );
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 2);
        assert_eq!(rows(call2(&app, "GetTrashed", &()).await.unwrap()), []);
        assert!(!rows(call(&app, "GetAllPhotos", &()).await.unwrap())
            .iter()
            .any(|r| r.contains_key("trashedAt")));

        assert_eq!(call2::<i32>(&app, "Trash", &(vec![b],)).await.unwrap(), 1);
        assert_eq!(call2::<i32>(&app, "EmptyTrash", &()).await.unwrap(), 1);
        assert_eq!(call::<i32>(&app, "PhotoCount", &()).await.unwrap(), 1);
        assert!(!trip.join("b.png").exists() || !trip.join("a.png").exists());
        let too_many = vec![a; 10_001];
        assert!(call2::<i32>(&app, "Trash", &(too_many,)).await.is_err());
    });
}

/// `MediaLibrary2.Query` pages through the library with the cursor it
/// hands back, and refuses filters and limits it does not take.
#[test]
fn query_pages_over_the_bus() {
    let Some(mut bus) = PrivateBus::start() else {
        return;
    };
    let home = tempfile::tempdir().unwrap();
    let trip = home.path().join("Pictures/Trip");
    std::fs::create_dir_all(&trip).unwrap();
    for i in 0..5 {
        image::RgbImage::new(4, 4)
            .save(trip.join(format!("{i}.png")))
            .unwrap();
    }
    async_io::block_on(async {
        let _shell = bus.shell(&[]).await.unwrap();
        bus.run(env!("CARGO_BIN_EXE_marathon-medialibd"), home.path(), BUS)
            .await
            .unwrap();
        let app = bus.connect().await.unwrap();
        let rule = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .interface(INTERFACE)
            .member("ScanComplete")
            .build();
        let mut done = MessageStream::for_match_rule(rule.unwrap(), &app, None)
            .await
            .unwrap();
        call::<()>(&app, "ScanLibraryAsync", &()).await.unwrap();
        assert!(next(&mut done).await);

        let filter = HashMap::from([("album", zbus::Variant::from("Trip"))]);
        let (mut seen, mut key, mut id) = (Vec::new(), 0_i64, 0_i64);
        loop {
            let (items, k, i): (Vec<OwnedValue>, i64, i64) =
                call2(&app, "Query", &(&filter, key, id, 2_u32))
                    .await
                    .unwrap();
            assert!(items.len() <= 2);
            seen.extend(rows(items).iter().map(|r| int(r, "id")));
            if i == 0 {
                break;
            }
            (key, id) = (k, i);
        }
        let mut unique = seen.clone();
        unique.sort_unstable();
        unique.dedup();
        assert_eq!((seen.len(), unique.len()), (5, 5));

        let odd = HashMap::from([("colour", zbus::Variant::from("red"))]);
        assert!(
            call2::<(Vec<OwnedValue>, i64, i64)>(&app, "Query", &(&odd, 0_i64, 0_i64, 2_u32))
                .await
                .is_err()
        );
        assert!(call2::<(Vec<OwnedValue>, i64, i64)>(
            &app,
            "Query",
            &(&filter, 0_i64, 0_i64, 0_u32)
        )
        .await
        .is_err());
    });
}

#[test]
fn thumbnails_are_made_only_under_the_roots() {
    let Some(mut bus) = PrivateBus::start() else {
        return;
    };
    let home = tempfile::tempdir().unwrap();
    let pictures = home.path().join("Pictures");
    std::fs::create_dir_all(&pictures).unwrap();
    image::RgbImage::new(64, 48)
        .save(pictures.join("in.png"))
        .unwrap();
    image::RgbImage::new(64, 48)
        .save(home.path().join("out.png"))
        .unwrap();
    // A link inside Pictures to a file outside is still outside.
    std::os::unix::fs::symlink(home.path().join("out.png"), pictures.join("link.png")).unwrap();
    async_io::block_on(async {
        let _shell = bus.shell(&[]).await.unwrap();
        bus.run(env!("CARGO_BIN_EXE_marathon-medialibd"), home.path(), BUS)
            .await
            .unwrap();
        let app = bus.connect().await.unwrap();
        let thumb = |p: std::path::PathBuf| {
            let app = app.clone();
            async move {
                call::<String>(
                    &app,
                    "GenerateThumbnail",
                    &(format!("file://{}", p.display()),),
                )
                .await
            }
        };
        assert_ne!(thumb(pictures.join("in.png")).await.unwrap(), "");
        for outside in [
            home.path().join("out.png"),
            pictures.join("link.png"),
            pictures.join("../out.png"),
        ] {
            let err = thumb(outside.clone()).await.unwrap_err();
            assert!(
                err.to_string().contains("AccessDenied"),
                "{}: {err}",
                outside.display()
            );
        }
    });
}
