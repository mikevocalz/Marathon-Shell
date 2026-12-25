//! The index's schema, versioned with `PRAGMA user_version`. Version 0 is
//! every database made before versioning, including the one the shell's
//! medialibd wrote: the `media` table only. Each migration runs in its own
//! transaction, with the version bump, so a crash leaves the database at
//! one version or the next.

use std::thread::sleep;
use std::time::{Duration, Instant};

use rusqlite::{Connection, ErrorCode, TransactionBehavior};

use crate::LibraryError;

/// Migration `n` (counting from 1) takes the database from version `n - 1`
/// to `n`. Append only: a released migration never changes.
const MIGRATIONS: &[&str] = &[
    // 1: the table medialibd has always made, for new databases; the
    // indexes the listing queries use.
    "CREATE TABLE IF NOT EXISTS media (id INTEGER PRIMARY KEY AUTOINCREMENT,
         path TEXT NOT NULL UNIQUE, type TEXT NOT NULL, album TEXT, timestamp INTEGER NOT NULL,
         width INTEGER DEFAULT 0, height INTEGER DEFAULT 0, thumbnail_path TEXT);
     CREATE INDEX IF NOT EXISTS media_type_time ON media (type, timestamp DESC);
     CREATE INDEX IF NOT EXISTS media_album ON media (type, album);",
    // 2: whether width and height are as shown (EXIF orientation applied).
    // Rows from before are measured again by the next scan.
    "ALTER TABLE media ADD COLUMN measured INTEGER NOT NULL DEFAULT 0;",
    // 3: favourites, and the trash as a flag with the time it was set.
    "ALTER TABLE media ADD COLUMN favourite INTEGER NOT NULL DEFAULT 0;
     ALTER TABLE media ADD COLUMN trashed_at INTEGER;
     CREATE INDEX media_trashed ON media (trashed_at) WHERE trashed_at IS NOT NULL;",
    // 4: indexes in the paged listing's order, one per way in: all items,
    // one kind, one album. Ascending, so a backward walk gives (time, id)
    // newest first; migration 1's DESC index left ties in ascending id and
    // made SQLite sort them. A medialibd from before versioning opening
    // the database puts migration 1's two back (CREATE IF NOT EXISTS);
    // they cost writes, not answers.
    "DROP INDEX IF EXISTS media_type_time;
     DROP INDEX IF EXISTS media_album;
     CREATE INDEX media_time ON media (timestamp);
     CREATE INDEX media_kind_time ON media (type, timestamp);
     CREATE INDEX media_album_time ON media (album, timestamp);",
];

/// The version this build writes.
#[allow(clippy::cast_possible_truncation, reason = "a handful of migrations")]
pub const VERSION: u32 = MIGRATIONS.len() as u32;

/// Puts `db` in WAL mode. Switching a database from a rollback journal
/// can deadlock with another connection's write, and SQLite then answers
/// busy without waiting; so this retries for as long as the busy timeout
/// rusqlite sets (5 s).
pub fn wal(db: &Connection) -> Result<(), LibraryError> {
    let deadline = Instant::now() + Duration::from_secs(5);
    loop {
        match db.pragma_update_and_check(None, "journal_mode", "WAL", |_| Ok(())) {
            Err(rusqlite::Error::SqliteFailure(e, _))
                if e.code == ErrorCode::DatabaseBusy && Instant::now() < deadline =>
            {
                sleep(Duration::from_millis(5));
            }
            done => return Ok(done?),
        }
    }
}

/// The database's schema version.
pub fn version(db: &Connection) -> Result<u32, LibraryError> {
    Ok(db.pragma_query_value(None, "user_version", |r| r.get(0))?)
}

/// Brings `db` to [`VERSION`]. A database from a newer build is refused
/// rather than written with an older schema. Each step reads the version
/// inside its write lock, so a second process opening the same database
/// at the same time skips the steps the first one already ran.
pub fn migrate(db: &mut Connection) -> Result<(), LibraryError> {
    loop {
        let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        let found = version(&tx)?;
        if found > VERSION {
            return Err(LibraryError::Schema {
                found,
                supported: VERSION,
            });
        }
        let Some(sql) = MIGRATIONS.get(found as usize) else {
            return Ok(());
        };
        tx.execute_batch(sql)?;
        tx.pragma_update(None, "user_version", found + 1)?;
        tx.commit()?;
    }
}
