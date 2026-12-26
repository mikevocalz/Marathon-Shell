//! The v1 record store exactly as it shipped (PR #95, 25ada80b), kept for
//! tests only: it writes the v1 images that the R1 holds today, so the
//! upgrade test can mount them with the current code.
//!
//! The R1's photo store: JPEG records appended to a raw sector region
//! (the R1 shell keeps it in the flashinfo journal window, about 11.8 MB).
//! No filesystem: a superblock, then a log of runs, each opened by one
//! header sector. A record's header is written after its payload, so a
//! write cut off by power loss leaves free space, never a half photo.
//! Opening scans the headers (one sector per run) and rebuilds the index.
//!
//! Layout, little-endian, CRC-32 as zlib's:
//! - Sector 0, superblock: `MRTNPHS1`, version 1 (u32 @8), sectors (u32
//!   @12), epoch (u64 @16), CRC of bytes 0..508 at 508.
//! - Log sector `p` is region sector `1 + p`. Every header carries the
//!   epoch and the CRC of bytes 0..508 at 508; the run length (header
//!   included) is the u32 at 12.
//!   - `MRTNREC1`, a record's first extent: version u16 @8, flags u8 @10
//!     (bit 0 trashed), kind u8 @11 (0 camera, 1 screenshot), id u64 @24,
//!     main length u32 @32 and CRC @36, taken ms i64 @40, trashed ms i64
//!     @48, width u16 @56, height u16 @58, thumbnail length u32 @60 and
//!     CRC @64, extent count u8 @68 (1..=16), then extents 2..=16 as
//!     (start u32, sectors u32) from 72.
//!   - `MRTNCON1`, the first sector of extent `i`: index u8 @10 (`i - 1`),
//!     id u64 @24.
//!   - `MRTNFRE1`, a free run: next id u64 @24.
//! - A record's payload is the sectors after each extent's header, in
//!   extent order: the main bytes zero-padded to a sector, then the
//!   thumbnail's.
//!
//! The R1 shell's C++ copy (`storage/photo-store.h` on `r1/integrated`)
//! and `tools/r1-deploy.py photos` read and write the same bytes; the
//! golden test below pins all three to one image.

use std::collections::BTreeMap;
use std::io;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

use crate::block::{BlockDevice, SECTOR};
use crate::store::{Space, Store, RESERVE};
use crate::LibraryError;

const SUPER: &[u8; 8] = b"MRTNPHS1";
const RECORD: &[u8; 8] = b"MRTNREC1";
const CONT: &[u8; 8] = b"MRTNCON1";
const FREE: &[u8; 8] = b"MRTNFRE1";
const VERSION: u16 = 1;
const TRASHED: u8 = 1;
/// Most extents one record may span.
pub const MAX_EXTENTS: usize = 16;
/// Where record paths live; nothing is on disk there.
const ROOT: &str = "/r1-photos";

type Sector = [u8; SECTOR];

/// zlib's CRC-32.
pub(crate) fn crc32(bytes: &[u8]) -> u32 {
    let mut crc = !0_u32;
    for &b in bytes {
        crc ^= u32::from(b);
        for _ in 0..8 {
            crc = (crc >> 1) ^ (0xedb8_8320 & (crc & 1).wrapping_neg());
        }
    }
    !crc
}

fn le16(s: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([s[at], s[at + 1]])
}
fn le32(s: &[u8], at: usize) -> u32 {
    u32::from_le_bytes([s[at], s[at + 1], s[at + 2], s[at + 3]])
}
fn le64(s: &[u8], at: usize) -> u64 {
    let mut b = [0; 8];
    b.copy_from_slice(&s[at..at + 8]);
    u64::from_le_bytes(b)
}
fn put16(s: &mut [u8], at: usize, v: u16) {
    s[at..at + 2].copy_from_slice(&v.to_le_bytes());
}
fn put32(s: &mut [u8], at: usize, v: u32) {
    s[at..at + 4].copy_from_slice(&v.to_le_bytes());
}
fn put64(s: &mut [u8], at: usize, v: u64) {
    s[at..at + 8].copy_from_slice(&v.to_le_bytes());
}
fn seal(s: &mut Sector) {
    let crc = crc32(&s[..508]);
    put32(s, 508, crc);
}
fn sealed(s: &Sector) -> bool {
    crc32(&s[..508]) == le32(s, 508)
}
fn sectors_for(bytes: usize) -> u32 {
    u32::try_from(bytes.div_ceil(SECTOR)).unwrap_or(u32::MAX)
}

/// What a photo is.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RecordKind {
    Camera,
    Screenshot,
}

/// What a record says about its photo.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Meta {
    pub kind: RecordKind,
    /// Milliseconds since the epoch.
    pub taken_ms: i64,
    pub width: u16,
    pub height: u16,
}

/// A photo in the store.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    /// From 1; never reused, across reboots too.
    pub id: u64,
    pub meta: Meta,
    /// When it went to the trash, milliseconds since the epoch.
    pub trashed_ms: Option<i64>,
    /// Main payload bytes.
    pub length: u32,
    /// Sectors it holds on the device, headers included.
    pub sectors: u32,
}

#[derive(Clone, Debug)]
struct Record {
    id: u64,
    meta: Meta,
    trashed_ms: Option<i64>,
    length: u32,
    crc: u32,
    thumb_length: u32,
    thumb_crc: u32,
    /// (log start, sectors), header included; the first is the record's.
    extents: Vec<(u32, u32)>,
}

impl Record {
    fn payload_sectors(&self) -> u32 {
        sectors_for(self.length as usize) + sectors_for(self.thumb_length as usize)
    }

    fn entry(&self) -> Entry {
        Entry {
            id: self.id,
            meta: self.meta,
            trashed_ms: self.trashed_ms,
            length: self.length,
            sectors: self.extents.iter().map(|e| e.1).sum(),
        }
    }
}

/// A store found on a device, or a device holding none.
pub enum Mount<D> {
    Ready(RecordStore<D>),
    /// No valid superblock: never formatted, or the format was cut off.
    Blank(D),
}

/// Photos in records on a [`BlockDevice`]. One writer: calls take
/// `&mut self` and block on the device.
pub struct RecordStore<D> {
    dev: D,
    epoch: u64,
    next_id: u64,
    /// Log sectors: the region minus the superblock.
    log: u32,
    records: BTreeMap<u64, Record>,
}

fn io_error(sector: u32, source: io::Error) -> LibraryError {
    LibraryError::Io {
        path: format!("{ROOT} sector {sector}"),
        source,
    }
}

/// A parsed header.
enum Header {
    Record(Record, u32),
    Cont { id: u64, index: u8, sectors: u32 },
    Free { sectors: u32, next_id: u64 },
}

impl<D: BlockDevice> RecordStore<D> {
    /// Reads the superblock and scans the log. A device with no valid
    /// superblock comes back as [`Mount::Blank`], untouched.
    pub fn mount(mut dev: D) -> Result<Mount<D>, LibraryError> {
        let n = dev.sectors();
        let mut s = [0; SECTOR];
        if n < 2 {
            return Ok(Mount::Blank(dev));
        }
        dev.read(0, &mut s).map_err(|e| io_error(0, e))?;
        if &s[..8] != SUPER || le32(&s, 8) != u32::from(VERSION) || le32(&s, 12) != n || !sealed(&s)
        {
            return Ok(Mount::Blank(dev));
        }
        let mut store = Self {
            dev,
            epoch: le64(&s, 16),
            next_id: 1,
            log: n - 1,
            records: BTreeMap::new(),
        };
        store.scan()?;
        Ok(Mount::Ready(store))
    }

    /// Makes an empty store on `dev`, whatever it held: one free run over
    /// the whole log, then the superblock. `epoch` tells this store's
    /// headers from any older bytes on the device; pick it at random.
    pub fn format(dev: D, epoch: u64) -> Result<Self, LibraryError> {
        let n = dev.sectors();
        if n < 2 {
            return Err(io_error(
                0,
                io::Error::new(io::ErrorKind::InvalidInput, "a store needs two sectors"),
            ));
        }
        let mut store = Self {
            dev,
            epoch,
            next_id: 1,
            log: n - 1,
            records: BTreeMap::new(),
        };
        store.write_free(0, store.log, 1)?;
        let mut s = [0; SECTOR];
        s[..8].copy_from_slice(SUPER);
        put32(&mut s, 8, u32::from(VERSION));
        put32(&mut s, 12, n);
        put64(&mut s, 16, epoch);
        seal(&mut s);
        store.dev.write(0, &s).map_err(|e| io_error(0, e))?;
        Ok(store)
    }

    /// The device, to hand back to its owner.
    pub fn into_device(self) -> D {
        self.dev
    }

    fn read_log(&mut self, p: u32, s: &mut Sector) -> Result<(), LibraryError> {
        self.dev.read(1 + p, s).map_err(|e| io_error(1 + p, e))
    }

    fn write_log(&mut self, p: u32, s: &Sector) -> Result<(), LibraryError> {
        self.dev.write(1 + p, s).map_err(|e| io_error(1 + p, e))
    }

    fn parse(&self, p: u32, s: &Sector) -> Option<Header> {
        if !sealed(s) || le16(s, 8) != VERSION || le64(s, 16) != self.epoch {
            return None;
        }
        let sectors = le32(s, 12);
        if sectors == 0 || sectors > self.log - p {
            return None;
        }
        match &s[..8] {
            m if m == RECORD => {
                let count = s[68] as usize;
                let kind = match s[11] {
                    0 => RecordKind::Camera,
                    1 => RecordKind::Screenshot,
                    _ => return None,
                };
                if !(1..=MAX_EXTENTS).contains(&count) || s[10] & !TRASHED != 0 {
                    return None;
                }
                let mut extents = vec![(p, sectors)];
                for i in 1..count {
                    let at = 72 + 8 * (i - 1);
                    let (start, len) = (le32(s, at), le32(s, at + 4));
                    if len < 2 || start >= self.log || len > self.log - start {
                        return None;
                    }
                    extents.push((start, len));
                }
                let trashed = s[10] & TRASHED != 0;
                let record = Record {
                    id: le64(s, 24),
                    meta: Meta {
                        kind,
                        taken_ms: le64(s, 40).cast_signed(),
                        width: le16(s, 56),
                        height: le16(s, 58),
                    },
                    trashed_ms: trashed.then(|| le64(s, 48).cast_signed()),
                    length: le32(s, 32),
                    crc: le32(s, 36),
                    thumb_length: le32(s, 60),
                    thumb_crc: le32(s, 64),
                    extents,
                };
                (record.id != 0 && record.length != 0).then_some(Header::Record(record, sectors))
            }
            m if m == CONT => {
                (s[10] != 0 && (s[10] as usize) < MAX_EXTENTS).then(|| Header::Cont {
                    id: le64(s, 24),
                    index: s[10],
                    sectors,
                })
            }
            m if m == FREE => Some(Header::Free {
                sectors,
                next_id: le64(s, 24),
            }),
            _ => None,
        }
    }

    /// Walks the log one run at a time and keeps the records whose every
    /// extent checks out. A sector that is no header is skipped alone.
    fn scan(&mut self) -> Result<(), LibraryError> {
        let mut s = [0; SECTOR];
        let mut found: Vec<Record> = Vec::new();
        let mut conts: BTreeMap<(u64, u8), (u32, u32)> = BTreeMap::new();
        let mut next_id = 1_u64;
        let mut p = 0;
        while p < self.log {
            self.read_log(p, &mut s)?;
            p += match self.parse(p, &s) {
                Some(Header::Record(r, sectors)) => {
                    next_id = next_id.max(r.id.saturating_add(1));
                    found.push(r);
                    sectors
                }
                Some(Header::Cont { id, index, sectors }) => {
                    conts.entry((id, index)).or_insert((p, sectors));
                    sectors
                }
                Some(Header::Free {
                    sectors,
                    next_id: n,
                }) => {
                    next_id = next_id.max(n);
                    sectors
                }
                None => 1,
            };
        }
        found.sort_by_key(|r| (r.id, r.extents[0].0));
        let mut owned: Vec<(u32, u32)> = Vec::new();
        for r in found {
            let whole = r.extents[1..]
                .iter()
                .enumerate()
                .all(|(i, e)| conts.get(&(r.id, u8::try_from(i + 1).unwrap_or(0))) == Some(e));
            let holds: u32 = r.extents.iter().map(|e| e.1 - 1).sum();
            let clash = r.extents.iter().enumerate().any(|(i, a)| {
                owned
                    .iter()
                    .chain(&r.extents[..i])
                    .any(|b| a.0 < b.0 + b.1 && b.0 < a.0 + a.1)
            });
            if whole && holds >= r.payload_sectors() && !clash && !self.records.contains_key(&r.id)
            {
                owned.extend(&r.extents);
                self.records.insert(r.id, r);
            }
        }
        self.next_id = next_id;
        Ok(())
    }

    /// Free runs, (start, sectors), in log order.
    fn free_runs(&self) -> Vec<(u32, u32)> {
        let mut used: Vec<(u32, u32)> = self
            .records
            .values()
            .flat_map(|r| r.extents.iter().copied())
            .collect();
        used.sort_unstable();
        let mut runs = Vec::new();
        let mut at = 0;
        for (start, len) in used {
            if start > at {
                runs.push((at, start - at));
            }
            at = at.max(start + len);
        }
        if at < self.log {
            runs.push((at, self.log - at));
        }
        runs
    }

    fn header(&self, magic: [u8; 8], sectors: u32, id: u64) -> Sector {
        let mut s = [0; SECTOR];
        s[..8].copy_from_slice(&magic);
        put16(&mut s, 8, VERSION);
        put32(&mut s, 12, sectors);
        put64(&mut s, 16, self.epoch);
        put64(&mut s, 24, id);
        s
    }

    fn write_free(&mut self, at: u32, sectors: u32, next_id: u64) -> Result<(), LibraryError> {
        let mut s = self.header(*FREE, sectors, next_id);
        seal(&mut s);
        self.write_log(at, &s)
    }

    fn record_header(&self, r: &Record) -> Sector {
        let mut s = self.header(*RECORD, r.extents[0].1, r.id);
        s[10] = u8::from(r.trashed_ms.is_some());
        s[11] = match r.meta.kind {
            RecordKind::Camera => 0,
            RecordKind::Screenshot => 1,
        };
        put32(&mut s, 32, r.length);
        put32(&mut s, 36, r.crc);
        put64(&mut s, 40, r.meta.taken_ms.cast_unsigned());
        put64(&mut s, 48, r.trashed_ms.unwrap_or(0).cast_unsigned());
        put16(&mut s, 56, r.meta.width);
        put16(&mut s, 58, r.meta.height);
        put32(&mut s, 60, r.thumb_length);
        put32(&mut s, 64, r.thumb_crc);
        s[68] = u8::try_from(r.extents.len()).unwrap_or(0);
        for (i, &(start, len)) in r.extents[1..].iter().enumerate() {
            put32(&mut s, 72 + 8 * i, start);
            put32(&mut s, 76 + 8 * i, len);
        }
        seal(&mut s);
        s
    }

    /// Extents for `payload` sectors: the first free run that fits whole,
    /// else runs in log order, at most [`MAX_EXTENTS`].
    fn allocate(&self, payload: u32) -> Option<Vec<((u32, u32), u32)>> {
        let runs = self.free_runs();
        if let Some(&run) = runs.iter().find(|r| r.1 > payload) {
            return Some(vec![((run.0, payload + 1), run.1)]);
        }
        let mut left = payload;
        let mut out = Vec::new();
        for &(start, len) in runs.iter().filter(|r| r.1 >= 2) {
            if left == 0 || out.len() == MAX_EXTENTS {
                break;
            }
            let take = len.min(left + 1);
            out.push(((start, take), len));
            left -= take - 1;
        }
        (left == 0).then_some(out)
    }

    /// Writes a photo: `main` (the JPEG), `thumb` (empty for none) and its
    /// meta; its id. When no free space holds it, `StorageFull` and
    /// nothing is written. Makes no room: see [`Library::import`].
    ///
    /// [`Library::import`]: crate::Library::import
    pub fn put(&mut self, main: &[u8], thumb: &[u8], meta: Meta) -> Result<u64, LibraryError> {
        let (Ok(length), Ok(thumb_length)) =
            (u32::try_from(main.len()), u32::try_from(thumb.len()))
        else {
            return Err(self.full(main.len() as u64 + thumb.len() as u64));
        };
        if length == 0 {
            return Err(io_error(
                0,
                io::Error::new(io::ErrorKind::InvalidInput, "a photo has bytes"),
            ));
        }
        let payload = sectors_for(main.len()).saturating_add(sectors_for(thumb.len()));
        let Some(plan) = self.allocate(payload) else {
            return Err(self.full(u64::from(payload) * SECTOR as u64));
        };
        let id = self.next_id;
        let record = Record {
            id,
            meta,
            trashed_ms: None,
            length,
            crc: crc32(main),
            thumb_length,
            thumb_crc: if thumb.is_empty() { 0 } else { crc32(thumb) },
            extents: plan.iter().map(|p| p.0).collect(),
        };
        for &((start, len), run) in &plan {
            if len < run {
                self.write_free(start + len, run - len, id + 1)?;
            }
        }
        let mut stream = main
            .chunks(SECTOR)
            .chain(thumb.chunks(SECTOR))
            .map(|chunk| {
                let mut s = [0; SECTOR];
                s[..chunk.len()].copy_from_slice(chunk);
                s
            });
        for &(start, len) in &record.extents {
            for p in start + 1..start + len {
                if let Some(s) = stream.next() {
                    self.write_log(p, &s)?;
                }
            }
        }
        for (i, &(start, len)) in record.extents.iter().enumerate().skip(1) {
            let mut s = self.header(*CONT, len, id);
            s[10] = u8::try_from(i).unwrap_or(0);
            seal(&mut s);
            self.write_log(start, &s)?;
        }
        let header = self.record_header(&record);
        self.write_log(record.extents[0].0, &header)?;
        self.next_id = id + 1;
        self.records.insert(id, record);
        Ok(id)
    }

    fn full(&self, needed: u64) -> LibraryError {
        LibraryError::StorageFull {
            needed,
            free: self.space_now().free(),
        }
    }

    /// The main bytes of `id`, checked against their CRC.
    pub fn read(&mut self, id: u64) -> Result<Vec<u8>, LibraryError> {
        let r = self
            .records
            .get(&id)
            .cloned()
            .ok_or(LibraryError::NotFound(id.cast_signed()))?;
        let mut out = Vec::with_capacity(sectors_for(r.length as usize) as usize * SECTOR);
        let mut s = [0; SECTOR];
        'extents: for &(start, len) in &r.extents {
            for p in start + 1..start + len {
                if out.len() >= r.length as usize {
                    break 'extents;
                }
                self.read_log(p, &mut s)?;
                out.extend_from_slice(&s);
            }
        }
        out.truncate(r.length as usize);
        if out.len() != r.length as usize || crc32(&out) != r.crc {
            return Err(LibraryError::Read {
                path: path_of(id).to_string_lossy().into_owned(),
                source: io::Error::new(io::ErrorKind::InvalidData, "payload CRC mismatch"),
            });
        }
        Ok(out)
    }

    fn rewrite(&mut self, id: u64, trashed_ms: Option<i64>) -> Result<bool, LibraryError> {
        let Some(mut r) = self.records.get(&id).cloned() else {
            return Ok(false);
        };
        if r.trashed_ms == trashed_ms {
            return Ok(true);
        }
        r.trashed_ms = trashed_ms;
        let header = self.record_header(&r);
        self.write_log(r.extents[0].0, &header)?;
        self.records.insert(id, r);
        Ok(true)
    }

    /// Moves `id` to the trash at `at_ms`; false if there is no such
    /// photo. One header sector is rewritten; the photo stays readable.
    pub fn trash(&mut self, id: u64, at_ms: i64) -> Result<bool, LibraryError> {
        self.rewrite(id, Some(at_ms))
    }

    /// Takes `id` out of the trash; false if there is no such photo.
    pub fn restore(&mut self, id: u64) -> Result<bool, LibraryError> {
        self.rewrite(id, None)
    }

    /// Deletes `id` for good: its first header becomes a free run, which
    /// is the moment it is gone, then its other extents do. False if
    /// there was no such photo.
    pub fn erase(&mut self, id: u64) -> Result<bool, LibraryError> {
        let Some(r) = self.records.get(&id).cloned() else {
            return Ok(false);
        };
        let next = self.next_id;
        self.write_free(r.extents[0].0, r.extents[0].1, next)?;
        self.records.remove(&id);
        for &(start, len) in &r.extents[1..] {
            self.write_free(start, len, next)?;
        }
        Ok(true)
    }

    /// Every photo, trashed ones too, by id.
    pub fn entries(&self) -> Vec<Entry> {
        self.records.values().map(Record::entry).collect()
    }

    /// How full the store is: a free run of `n` sectors holds `n - 1`
    /// sectors of payload (one is its header).
    fn space_now(&self) -> Space {
        let total = u64::from(self.log) * SECTOR as u64;
        let free: u64 = self
            .free_runs()
            .iter()
            .map(|r| u64::from(r.1 - 1) * SECTOR as u64)
            .sum();
        Space {
            used: total - free,
            total,
            files: self.records.len() as u64,
            reserve: RESERVE,
        }
    }
}

/// The path the library indexes for record `id`.
pub fn path_of(id: u64) -> PathBuf {
    Path::new(ROOT).join(format!("{id}.jpg"))
}

/// The record id a path from [`path_of`] names.
pub fn id_of(path: &Path) -> Option<u64> {
    let rest = path.strip_prefix(ROOT).ok()?.to_str()?;
    rest.strip_suffix(".jpg")?.parse().ok().filter(|&id| id > 0)
}

/// A JPEG's width and height from its frame header, if it has one.
pub fn jpeg_size(bytes: &[u8]) -> Option<(u16, u16)> {
    if bytes.get(..2)? != [0xff, 0xd8] {
        return None;
    }
    let mut at = 2;
    loop {
        let marker = *bytes.get(at + 1)?;
        if bytes[at] != 0xff {
            return None;
        }
        if marker == 0xff {
            at += 1;
            continue;
        }
        let len = usize::from(u16::from_be_bytes([
            *bytes.get(at + 2)?,
            *bytes.get(at + 3)?,
        ]));
        if matches!(marker, 0xc0..=0xcf) && !matches!(marker, 0xc4 | 0xc8 | 0xcc) {
            let h = u16::from_be_bytes([*bytes.get(at + 5)?, *bytes.get(at + 6)?]);
            let w = u16::from_be_bytes([*bytes.get(at + 7)?, *bytes.get(at + 8)?]);
            return Some((w, h));
        }
        if len < 2 || marker == 0xda {
            return None;
        }
        at += 2 + len;
    }
}

impl<D: BlockDevice> Store for RecordStore<D> {
    fn space(&self) -> Result<Space, LibraryError> {
        Ok(self.space_now())
    }

    /// Writes a camera photo taken now; `name` is not kept (the path is
    /// made from the record id).
    fn write(&mut self, name: &str, bytes: &[u8]) -> Result<PathBuf, LibraryError> {
        let _ = name;
        let taken_ms = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX));
        let (width, height) = jpeg_size(bytes).unwrap_or((0, 0));
        let meta = Meta {
            kind: RecordKind::Camera,
            taken_ms,
            width,
            height,
        };
        self.put(bytes, &[], meta).map(path_of)
    }

    fn remove(&mut self, path: &Path) -> Result<(), LibraryError> {
        if let Some(id) = id_of(path) {
            self.erase(id)?;
        }
        Ok(())
    }

    /// The payload sectors `path` holds: what erasing it frees at least.
    fn len(&self, path: &Path) -> Option<u64> {
        let r = self.records.get(&id_of(path)?)?;
        Some(u64::from(r.payload_sectors()) * SECTOR as u64)
    }
}
