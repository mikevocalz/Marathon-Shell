//! `org.marathonos.Shell.MediaLibrary2`: favourites and the trash, on the
//! same object as `MediaLibrary1`, which stays as the shell's gallery
//! calls it. Changes are announced with `MediaLibrary1`'s `LibraryChanged`
//! and `AlbumsChanged`.

use std::time::{SystemTime, UNIX_EPOCH};

use zbus::message::Header;
use zbus::{fdo, interface, Variant as Value};

use crate::library::{self, Item, LibraryError, TRASH_DAYS};
use crate::{failed, Core, MediaLibrary};

/// Milliseconds since the epoch, as the library stores times.
pub fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX))
}

pub struct MediaLibrary2(pub Core);

impl MediaLibrary2 {
    async fn changed(&self) -> fdo::Result<()> {
        let e = self.0.emitter();
        MediaLibrary::albums_changed(&e).await?;
        MediaLibrary::library_changed(&e).await?;
        Ok(())
    }

    async fn rows(
        &self,
        h: &Header<'_>,
        list: fn(&library::Library) -> Result<Vec<Item>, LibraryError>,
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

#[interface(name = "org.marathonos.Shell.MediaLibrary2")]
impl MediaLibrary2 {
    /// Marks or unmarks a favourite. Unknown ids are an error.
    async fn set_favourite(
        &self,
        #[zbus(header)] h: Header<'_>,
        media_id: i32,
        favourite: bool,
    ) -> fdo::Result<()> {
        self.0.admit(&h).await?;
        let id = i64::from(media_id);
        if !self
            .0
            .library
            .with(move |l| l.set_favourite(id, favourite))
            .await
            .map_err(failed)?
        {
            return Err(fdo::Error::InvalidArgs(format!("no media {media_id}")));
        }
        self.changed().await
    }

    /// Moves items to the trash, where they stay restorable for
    /// `TrashDays`; how many moved.
    async fn trash(&self, #[zbus(header)] h: Header<'_>, media_ids: Vec<i32>) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids: Vec<i64> = media_ids.into_iter().map(i64::from).collect();
        let now = now_ms();
        let n = self
            .0
            .library
            .with(move |l| l.trash(&ids, now))
            .await
            .map_err(failed)?;
        if n > 0 {
            self.changed().await?;
        }
        Ok(i32::try_from(n).unwrap_or(i32::MAX))
    }

    /// Takes items back out of the trash; how many came back.
    async fn restore(
        &self,
        #[zbus(header)] h: Header<'_>,
        media_ids: Vec<i32>,
    ) -> fdo::Result<i32> {
        self.0.admit(&h).await?;
        let ids: Vec<i64> = media_ids.into_iter().map(i64::from).collect();
        let n = self
            .0
            .library
            .with(move |l| l.restore(&ids))
            .await
            .map_err(failed)?;
        if n > 0 {
            self.changed().await?;
        }
        Ok(i32::try_from(n).unwrap_or(i32::MAX))
    }

    /// The trash, most recently trashed first.
    async fn get_trashed(&self, #[zbus(header)] h: Header<'_>) -> fdo::Result<Vec<Value<'static>>> {
        self.rows(&h, library::Library::trashed).await
    }

    /// Favourites outside the trash, newest first.
    async fn get_favourites(
        &self,
        #[zbus(header)] h: Header<'_>,
    ) -> fdo::Result<Vec<Value<'static>>> {
        self.rows(&h, library::Library::favourites).await
    }

    /// Days a trashed item stays restorable.
    #[zbus(property)]
    #[allow(clippy::unused_self, reason = "a D-Bus property")]
    fn trash_days(&self) -> i32 {
        i32::try_from(TRASH_DAYS).unwrap_or(i32::MAX)
    }
}
