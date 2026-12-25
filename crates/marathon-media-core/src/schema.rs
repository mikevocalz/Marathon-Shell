//! The index's schema, versioned with `PRAGMA user_version`. Version 0 is
//! every database made before versioning, including the one the shell's
//! medialibd wrote: the `media` table only. Each migration runs in its own
//! transaction, with the version bump, so a crash leaves the database at
//! one version or the next.

use rusqlite::{Connection, TransactionBehavior};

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
];

/// The version this build writes.
#[allow(clippy::cast_possible_truncation, reason = "a handful of migrations")]
pub const VERSION: u32 = MIGRATIONS.len() as u32;

/// The database's schema version.
pub fn version(db: &Connection) -> Result<u32, LibraryError> {
    Ok(db.pragma_query_value(None, "user_version", |r| r.get(0))?)
}

/// Brings `db` to [`VERSION`]. A database from a newer build is refused
/// rather than written with an older schema.
pub fn migrate(db: &mut Connection) -> Result<(), LibraryError> {
    let found = version(db)?;
    if found > VERSION {
        return Err(LibraryError::Schema {
            found,
            supported: VERSION,
        });
    }
    for (done, sql) in (found..).zip(&MIGRATIONS[found as usize..]) {
        let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        tx.execute_batch(sql)?;
        tx.pragma_update(None, "user_version", done + 1)?;
        tx.commit()?;
    }
    Ok(())
}
