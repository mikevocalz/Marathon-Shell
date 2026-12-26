//! Favourites and the trash. Trash is a flag with the time it was set:
//! the file stays where it is, out of every listing but `trashed()`, until
//! it is restored or `TRASH_DAYS` pass and `purge_expired` deletes it.

use rusqlite::{params, OptionalExtension};

use crate::{Item, Library, LibraryError, ITEM_COLUMNS};

/// How long a trashed item can be restored, on every target (PHASE0 §6a).
pub const TRASH_DAYS: i64 = 30;
pub(crate) const TRASH_MS: i64 = TRASH_DAYS * 24 * 60 * 60 * 1000;

/// 2026-01-01T00:00:00Z. A clock before this has not been set.
pub const CLOCK_FLOOR_MS: i64 = 1_767_225_600_000;

/// What `purge_expired` did: the ids it deleted, and the items it could
/// not (their rows stay, still trashed, for the next purge).
#[derive(Debug, Default)]
pub struct Purged {
    pub deleted: Vec<i64>,
    pub failed: Vec<(i64, LibraryError)>,
}

impl Library {
    /// Marks or unmarks favourites; how many changed. One transaction.
    pub fn set_favourite(&self, ids: &[i64], on: bool) -> Result<usize, LibraryError> {
        self.each(ids, |tx, id| {
            tx.execute(
                "UPDATE media SET favourite = ?1 WHERE id = ?2 AND favourite != ?1",
                params![on, id],
            )
        })
    }

    /// Moves items to the trash at `now_ms` (milliseconds since the
    /// epoch); how many were not there already. One transaction: all or
    /// none.
    pub fn trash(&self, ids: &[i64], now_ms: i64) -> Result<usize, LibraryError> {
        self.each(ids, |tx, id| {
            tx.execute(
                "UPDATE media SET trashed_at = ? WHERE id = ? AND trashed_at IS NULL",
                params![now_ms, id],
            )
        })
    }

    /// Takes items back out of the trash; how many were in it.
    pub fn restore(&self, ids: &[i64]) -> Result<usize, LibraryError> {
        self.each(ids, |tx, id| {
            tx.execute(
                "UPDATE media SET trashed_at = NULL WHERE id = ? AND trashed_at IS NOT NULL",
                [id],
            )
        })
    }

    fn each(
        &self,
        ids: &[i64],
        f: impl Fn(&rusqlite::Transaction<'_>, i64) -> rusqlite::Result<usize>,
    ) -> Result<usize, LibraryError> {
        let tx = self.db.unchecked_transaction()?;
        let mut changed = 0;
        for &id in ids {
            changed += f(&tx, id)?;
        }
        tx.commit()?;
        Ok(changed)
    }

    /// Photos and videos in the trash, the most recently trashed first.
    pub fn trashed(&self) -> Result<Vec<Item>, LibraryError> {
        let mut query = self.db.prepare(&format!(
            "SELECT {ITEM_COLUMNS} FROM media
             WHERE trashed_at IS NOT NULL AND type IN ('photo', 'video')
             ORDER BY trashed_at DESC, id DESC"
        ))?;
        let rows = query.query_map([], Item::from_row)?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// Favourites not in the trash, newest first.
    pub fn favourites(&self) -> Result<Vec<Item>, LibraryError> {
        let mut query = self.db.prepare(&format!(
            "SELECT {ITEM_COLUMNS} FROM media
             WHERE favourite AND trashed_at IS NULL AND type IN ('photo', 'video')
             ORDER BY timestamp DESC, id DESC"
        ))?;
        let rows = query.query_map([], Item::from_row)?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// Deletes, as `delete` does, every item trashed `TRASH_DAYS` or more
    /// before `now_ms`.
    ///
    /// A device without a battery-backed clock can start in 1970 and trash
    /// items before the network sets the time. Times before
    /// `CLOCK_FLOOR_MS` are not trusted: such items get `now_ms` as their
    /// trash time (a fresh 30 days) once the clock is past the floor, and
    /// nothing is purged while it is not.
    pub fn purge_expired(&self, now_ms: i64) -> Result<Purged, LibraryError> {
        if now_ms < CLOCK_FLOOR_MS {
            return Ok(Purged::default());
        }
        self.db.execute(
            "UPDATE media SET trashed_at = ?1 WHERE trashed_at < ?2",
            params![now_ms, CLOCK_FLOOR_MS],
        )?;
        let expired: Vec<i64> = self
            .db
            .prepare("SELECT id FROM media WHERE trashed_at <= ?")?
            .query_map([now_ms.saturating_sub(TRASH_MS)], |r| r.get(0))?
            .collect::<rusqlite::Result<_>>()?;
        Ok(self.delete_each(expired))
    }

    /// Deletes trashed items now, as `delete` does; ids not in the trash
    /// are left alone.
    pub fn delete_trashed(&self, ids: &[i64]) -> Result<Purged, LibraryError> {
        let mut trashed = Vec::with_capacity(ids.len());
        for &id in ids {
            let found: Option<i64> = self
                .db
                .query_row(
                    "SELECT id FROM media WHERE id = ? AND trashed_at IS NOT NULL",
                    [id],
                    |r| r.get(0),
                )
                .optional()?;
            trashed.extend(found);
        }
        Ok(self.delete_each(trashed))
    }

    fn delete_each(&self, ids: Vec<i64>) -> Purged {
        let mut purged = Purged::default();
        for id in ids {
            match self.delete(id) {
                Ok(_) => purged.deleted.push(id),
                Err(e) => purged.failed.push((id, e)),
            }
        }
        purged
    }
}
