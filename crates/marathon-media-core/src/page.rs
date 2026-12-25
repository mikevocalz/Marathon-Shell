//! Paged listing: one page at a time, newest first, from where the last
//! page ended. The cursor is the sort key and id of the last item, so a
//! page costs the same at row 10 000 as at row 0, and items added or
//! removed meanwhile neither repeat nor skip the rest.

use rusqlite::params_from_iter;
use rusqlite::types::Value;

use crate::{Item, Kind, Library, LibraryError, ITEM_COLUMNS};

/// What to list. The default is every photo and video outside the trash.
#[derive(Clone, Copy, Debug, Default)]
pub struct Query<'a> {
    /// Photos or videos; both when `None`.
    pub kind: Option<Kind>,
    /// One album (photos only); all when `None`.
    pub album: Option<&'a str>,
    /// Favourites only.
    pub favourites: bool,
    /// The trash instead of the library, ordered by when each item was
    /// trashed rather than when it was taken.
    pub trashed: bool,
}

/// Where the next page starts: the last item's sort key and id.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Cursor {
    pub key: i64,
    pub id: i64,
}

/// One page, and where the next starts (`None` after the last).
#[derive(Debug)]
pub struct Page {
    pub items: Vec<Item>,
    pub next: Option<Cursor>,
}

/// The SQL and arguments for one page of `q` after `from`, `limit + 1`
/// rows. Only the conditions in use, so SQLite walks an index in order.
pub(crate) fn sql(q: &Query<'_>, from: Option<Cursor>, limit: u32) -> (String, Vec<Value>) {
    let key = if q.trashed { "trashed_at" } else { "timestamp" };
    let mut sql = format!("SELECT {ITEM_COLUMNS}, {key} FROM media WHERE ");
    let mut args: Vec<Value> = Vec::new();
    // Exactly one index leads, the one whose order is the listing's: the
    // partial trashed_at index in the trash, else the album's, else the
    // kind's, else time alone. `+` keeps SQLite from leading with another.
    let kind_leads = !q.trashed && q.album.is_none() && q.kind.is_some();
    sql.push_str(if kind_leads { "type" } else { "+type" });
    if let Some(k) = q.kind {
        sql.push_str(" = ?");
        args.push(k.as_str().to_owned().into());
    } else {
        sql.push_str(" IN ('photo', 'video')");
    }
    let album = if q.trashed {
        " AND +album"
    } else {
        " AND album"
    };
    match q.album {
        // Items with no album read as "".
        Some("") => {
            sql.push_str(album);
            sql.push_str(" IS NULL");
        }
        Some(a) => {
            sql.push_str(album);
            sql.push_str(" = ?");
            args.push(a.to_owned().into());
        }
        None => {}
    }
    if q.favourites {
        sql.push_str(" AND favourite");
    }
    sql.push_str(if q.trashed {
        " AND trashed_at IS NOT NULL"
    } else {
        " AND trashed_at IS NULL"
    });
    if let Some(c) = from {
        sql.push_str(" AND (");
        sql.push_str(key);
        sql.push_str(", id) < (?, ?)");
        args.extend([Value::from(c.key), Value::from(c.id)]);
    }
    // One more than asked tells whether another page follows.
    sql.push_str(" ORDER BY ");
    sql.push_str(key);
    sql.push_str(" DESC, id DESC LIMIT ?");
    args.push(Value::from(i64::from(limit) + 1));
    (sql, args)
}

impl Library {
    /// Up to `limit` items matching `q`, newest first, after `from` (the
    /// start when `None`).
    pub fn query(
        &self,
        q: &Query<'_>,
        from: Option<Cursor>,
        limit: u32,
    ) -> Result<Page, LibraryError> {
        let (sql, args) = sql(q, from, limit);
        let mut query = self.db.prepare_cached(&sql)?;
        let mut rows = query
            .query_map(params_from_iter(args), |r| {
                Ok((Item::from_row(r)?, r.get::<_, i64>(10)?))
            })?
            .collect::<rusqlite::Result<Vec<_>>>()?;
        let limit = limit as usize;
        let more = rows.len() > limit;
        rows.truncate(limit);
        let next = rows.last().filter(|_| more).map(|(item, key)| Cursor {
            key: *key,
            id: item.id,
        });
        Ok(Page {
            items: rows.into_iter().map(|(item, _)| item).collect(),
            next,
        })
    }
}
