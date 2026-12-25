//! `org.marathonos.Shell.MediaLibrary2`: favourites and the trash, on the
//! same object as `MediaLibrary1`, which stays as the shell's gallery
//! calls it. Its own signals say what changed; a change to what
//! `MediaLibrary1` lists also sends `MediaLibrary1`'s `LibraryChanged` and
//! `AlbumsChanged`.

use std::time::{SystemTime, UNIX_EPOCH};

use marathon_rt::log;
use zbus::message::Header;
use zbus::object_server::SignalEmitter;
use zbus::{fdo, interface, Variant as Value};

use crate::library::{self, Item, Library, LibraryError, Purged, TRASH_DAYS};
use crate::{failed, Core, MediaLibrary};

/// The most ids one call takes.
const MAX_IDS: usize = 10_000;

/// Milliseconds since the epoch, as the library stores times; 0 if the
/// clock reads before 1970, which the library treats as unset.
pub fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX))
}

fn ids(media_ids: Vec<i32>) -> fdo::Result<Vec<i64>> {
    if media_ids.len() > MAX_IDS {
        return Err(fdo::Error::InvalidArgs(format!(
            "at most {MAX_IDS} ids per call"
        )));
    }
    Ok(media_ids.into_iter().map(i64::from).collect())
}

fn count(n: usize) -> i32 {
    i32::try_from(n).unwrap_or(i32::MAX)
}

/// Logs what a purge could not delete, and announces what it did.
pub async fn report(core: &Core, purged: Purged) -> usize {
    for (id, e) in purged.failed {
        log::warn(
            "MediaLibrary",
            format_args!("cannot delete {id} from the trash: {e}"),
        );
    }
    let n = purged.deleted.len();
    if n > 0 {
        MediaLibrary2::trash_changed(&core.emitter()).await.ok();
    }
    n
}

pub struct MediaLibrary2(pub Core);

impl MediaLibrary2 {
    /// After a change to what `MediaLibrary1` lists.
    async fn listed_changed(&self) -> fdo::Result<()> {
        let e = self.0.emitter();
        Self::trash_changed(&e).await?;
        MediaLibrary::albums_changed(&e).await?;
        MediaLibrary::library_changed(&e).await?;
        Ok(())
    }

    async fn rows(
        &self,
        h: &Header<'_>,
        list: fn(&Library) -> Result<Vec<Item>, LibraryError>,
    ) -> fdo::Result<Vec<Value<'static>>> {
        self.0.admit(h).await?;
        let items = self
            .0
            .library
            .with(move |l| list(l))
            .await
            .map_err(failed)?;
        items
            .iter()
            .map(|i| library::item_row2(i).map(Value::from))
            .collect::<Result<_, _>>()
            .map_err(failed)
    }
}

/// Every call that takes ids skips those it does not apply to (unknown,
/// or already so) and returns how many it changed.
#[interface(name = "org.marathonos.Shell.MediaLibrary2")]
impl MediaLibrary2 {
    /// Marks or unmarks favourites.
    async fn set_favourite(
        &self,
        #[zbus(header)] h: Header<'_>,
        media_ids: Vec<i32>,
        favourite: bool,
    ) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids = ids(media_ids)?;
        let n = self
            .0
            .library
            .with(move |l| l.set_favourite(&ids, favourite))
            .await
            .map_err(failed)?;
        if n > 0 {
            Self::favourites_changed(&self.0.emitter()).await?;
        }
        Ok(count(n))
    }

    /// Moves items to the trash, where they stay restorable for
    /// `TrashDays`.
    async fn trash(&self, #[zbus(header)] h: Header<'_>, media_ids: Vec<i32>) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids = ids(media_ids)?;
        let now = now_ms();
        let n = self
            .0
            .library
            .with(move |l| l.trash(&ids, now))
            .await
            .map_err(failed)?;
        if n > 0 {
            self.listed_changed().await?;
        }
        Ok(count(n))
    }

    /// Takes items back out of the trash.
    async fn restore(
        &self,
        #[zbus(header)] h: Header<'_>,
        media_ids: Vec<i32>,
    ) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids = ids(media_ids)?;
        let n = self
            .0
            .library
            .with(move |l| l.restore(&ids))
            .await
            .map_err(failed)?;
        if n > 0 {
            self.listed_changed().await?;
        }
        Ok(count(n))
    }

    /// Deletes trashed items now: file, thumbnail and row. Items it could
    /// not remove stay in the trash and are logged.
    async fn delete_trashed(
        &self,
        #[zbus(header)] h: Header<'_>,
        media_ids: Vec<i32>,
    ) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids = ids(media_ids)?;
        let purged = self
            .0
            .library
            .with(move |l| l.delete_trashed(&ids))
            .await
            .map_err(failed)?;
        Ok(count(report(&self.0, purged).await))
    }

    /// Deletes everything in the trash now.
    async fn empty_trash(&self, #[zbus(header)] h: Header<'_>) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let purged = self
            .0
            .library
            .with(|l| {
                let ids: Vec<i64> = l.trashed()?.iter().map(|i| i.id).collect();
                l.delete_trashed(&ids)
            })
            .await
            .map_err(failed)?;
        Ok(count(report(&self.0, purged).await))
    }

    /// The trash, most recently trashed first.
    async fn get_trashed(&self, #[zbus(header)] h: Header<'_>) -> fdo::Result<Vec<Value<'static>>> {
        self.rows(&h, Library::trashed).await
    }

    /// Favourites outside the trash, newest first.
    async fn get_favourites(
        &self,
        #[zbus(header)] h: Header<'_>,
    ) -> fdo::Result<Vec<Value<'static>>> {
        self.rows(&h, Library::favourites).await
    }

    /// Days a trashed item stays restorable.
    #[zbus(property)]
    #[allow(clippy::unused_self, reason = "a D-Bus property")]
    fn trash_days(&self) -> i32 {
        i32::try_from(TRASH_DAYS).unwrap_or(i32::MAX)
    }

    /// Favourites were marked or unmarked.
    #[zbus(signal)]
    async fn favourites_changed(e: &SignalEmitter<'_>) -> zbus::Result<()>;
    /// Items went into or out of the trash, or were deleted from it.
    #[zbus(signal)]
    async fn trash_changed(e: &SignalEmitter<'_>) -> zbus::Result<()>;
}
