//! The R1's photo store: JPEG records appended to a raw sector region
//! (the R1 shell keeps it in the flashinfo journal window, about 11.8 MB).
//! No filesystem: a superblock, then a log of runs, each opened by one
//! header sector. A record's header is written after its payload, so a
//! write cut off by power loss leaves free space, never a half photo.
//! Once written, a record's header is never rewritten: trash and restore
//! write a state run into free space, and erase turns the header into a
//! free run. Opening scans the headers (one sector per run) and rebuilds
//! the index.
//!
//! Layout, little-endian, CRC-32 as zlib's:
//! - Sector 0, superblock copy 0: `MRTNPHS1`, version (u32 @8), sectors
//!   (u32 @12), epoch (u64 @16), copy (u8 @24), state (u8 @25: 0 ready,
//!   1 forming), CRC of bytes 0..508 at 508.
//! - Version 2: the last sector is copy 1 (copy byte 1, always ready) and
//!   the log is the sectors between. Version 1, the first release, had
//!   no copy 1: its log runs to the last sector. [`RecordStore::upgrade`]
//!   turns a version 1 store into version 2 in place by writing copy 1
//!   into that sector, which must be free, then copy 0; no record moves.
//!   A version 2 format writes copy 0 as forming, then the log's free run,
//!   then copy 1 and copy 0 as ready.
//! - Log sector `p` is region sector `1 + p`. Every header carries version
//!   1 (u16 @8), the epoch and the CRC of bytes 0..508 at 508; the run
//!   length (header included) is the u32 at 12.
//!   - `MRTNREC1`, a record's first extent: flags u8 @10 (bit 0 trashed),
//!     kind u8 @11 (0 camera, 1 screenshot), id u64 @24, main length u32
//!     @32 and CRC @36, taken ms i64 @40, trashed ms i64 @48, width u16
//!     @56, height u16 @58, thumbnail length u32 @60 and CRC @64, extent
//!     count u8 @68 (1..=16), then extents 2..=16 as (start u32, sectors
//!     u32) from 72. Its trash state is sequence 0.
//!   - `MRTNCON1`, the first sector of extent `i`: index u8 @10 (`i - 1`),
//!     id u64 @24.
//!   - `MRTNFRE1`, a free run: next id u64 @24. In version 2 a free run
//!     written by version 1 may reach the last sector; it ends before it.
//!   - `MRTNSTA1`, one sector: a record's trash state. Flags u8 @10 (bit
//!     0 trashed), id u64 @24, trashed ms i64 @32, sequence u32 @40. The
//!     highest sequence of a record wins over its header and older states.
//! - A record's payload is the sectors after each extent's header, in
//!   extent order: the main bytes zero-padded to a sector, then the
//!   thumbnail's.
//!
//! The R1 shell's C++ copy (`storage/photo-store.h` on `r1/integrated`)
//! and `tools/r1-deploy.py photos` read and write the same bytes; the
//! golden tests pin all three to the same images.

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
const STATE: &[u8; 8] = b"MRTNSTA1";
/// The store version this build writes; it also reads and upgrades 1.
pub const VERSION: u32 = 2;
/// The run header version, the same in store versions 1 and 2.
const HEADER: u16 = 1;
const TRASHED: u8 = 1;
const READY: u8 = 0;
const FORMING: u8 = 1;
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
fn overlaps(a: (u32, u32), b: (u32, u32)) -> bool {
    a.0 < b.0 + b.1 && b.0 < a.0 + a.1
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
    /// Sequence of the trash state in force: 0 for the header's own.
    seq: u32,
    /// Log sector of the state run in force, if any.
    state: Option<u32>,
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

/// What [`RecordStore::mount`] found. Only [`Mount::Erased`] and
/// [`Mount::Forming`] are safe to format without asking: every other
/// result holds bytes that may be someone's photos.
pub enum Mount<D> {
    /// A store of version 1 or 2; see [`RecordStore::version`].
    Ready(RecordStore<D>),
    /// No superblock, and every sector reads as one erased byte (all 0x00
    /// or all 0xFF). Sector 0 may hold anything but a whole superblock:
    /// that is a format cut off in its first write.
    Erased(D),
    /// A format that did not finish: copy 0 says forming and copy 1 is not
    /// ready. Only that format's own bytes are on the device.
    Forming(D),
    /// No superblock, and the region holds other bytes.
    Foreign(D),
    /// Copy 0 is damaged and copy 1 is not ready, or the two copies name
    /// different stores.
    Corrupt(D),
    /// A whole superblock of a version this build does not read.
    Unsupported { device: D, version: u32 },
}

impl<D> Mount<D> {
    /// True for the two results a caller may format without asking.
    pub fn may_format(&self) -> bool {
        matches!(self, Mount::Erased(_) | Mount::Forming(_))
    }
}

/// Photos in records on a [`BlockDevice`]. One writer: calls take
/// `&mut self` and block on the device.
pub struct RecordStore<D> {
    dev: D,
    epoch: u64,
    version: u32,
    next_id: u64,
    /// Log sectors new runs may use: the region minus both superblock
    /// copies' sectors, in either version.
    log: u32,
    /// Log sectors a scan reads: `log`, plus the last sector in version 1.
    end: u32,
    records: BTreeMap<u64, Record>,
    /// (log start, sectors) set aside at mount because a header there was
    /// damaged or a record failed a check; never allocated.
    quarantine: Vec<(u32, u32)>,
    dropped: u32,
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
    Cont {
        id: u64,
        index: u8,
        sectors: u32,
    },
    Free {
        sectors: u32,
        next_id: u64,
    },
    State {
        id: u64,
        trashed_ms: Option<i64>,
        seq: u32,
    },
}

/// What one superblock copy says.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Super {
    Absent,
    Damaged,
    Version(u32),
    Forming,
    Ready { epoch: u64, version: u32 },
}

fn superblock(s: &Sector, n: u32, copy: u8) -> Super {
    if &s[..8] != SUPER {
        return Super::Absent;
    }
    if !sealed(s) {
        return Super::Damaged;
    }
    let version = le32(s, 8);
    if version != 1 && version != VERSION {
        return Super::Version(version);
    }
    if le32(s, 12) != n || s[24] != copy || (version == 1 && (copy != 0 || s[25] != READY)) {
        return Super::Damaged;
    }
    match s[25] {
        READY => Super::Ready {
            epoch: le64(s, 16),
            version,
        },
        FORMING if copy == 0 => Super::Forming,
        _ => Super::Damaged,
    }
}

fn superblock_sector(n: u32, epoch: u64, copy: u8, state: u8) -> Sector {
    let mut s = [0; SECTOR];
    s[..8].copy_from_slice(SUPER);
    put32(&mut s, 8, VERSION);
    put32(&mut s, 12, n);
    put64(&mut s, 16, epoch);
    s[24] = copy;
    s[25] = state;
    seal(&mut s);
    s
}

fn too_small() -> LibraryError {
    io_error(
        0,
        io::Error::new(io::ErrorKind::InvalidInput, "a store needs three sectors"),
    )
}

impl<D: BlockDevice> RecordStore<D> {
    /// Reads the superblock copies and scans the log. Writes nothing,
    /// whatever it finds; see [`Mount`] for what each result allows.
    pub fn mount(mut dev: D) -> Result<Mount<D>, LibraryError> {
        let n = dev.sectors();
        if n < 3 {
            return Err(too_small());
        }
        let (mut a, mut b) = ([0; SECTOR], [0; SECTOR]);
        dev.read(0, &mut a).map_err(|e| io_error(0, e))?;
        dev.read(n - 1, &mut b).map_err(|e| io_error(n - 1, e))?;
        // The last sector is log data in version 1, so only a ready
        // version 2 copy there counts.
        let one = match superblock(&b, n, 1) {
            Super::Ready { epoch, .. } => Some(epoch),
            _ => None,
        };
        let (epoch, version) = match (superblock(&a, n, 0), one) {
            (Super::Ready { epoch, .. }, Some(e)) if e != epoch => {
                return Ok(Mount::Corrupt(dev));
            }
            (Super::Ready { epoch, version: 1 }, None) => (epoch, 1),
            (Super::Ready { epoch, .. }, _) | (_, Some(epoch)) => (epoch, VERSION),
            (Super::Forming, None) => return Ok(Mount::Forming(dev)),
            (Super::Version(version), None) => {
                return Ok(Mount::Unsupported {
                    device: dev,
                    version,
                })
            }
            (Super::Damaged, None) => {
                return Ok(if erased(&mut dev)? {
                    Mount::Erased(dev)
                } else {
                    Mount::Corrupt(dev)
                });
            }
            (Super::Absent, None) => {
                return Ok(if erased(&mut dev)? {
                    Mount::Erased(dev)
                } else {
                    Mount::Foreign(dev)
                });
            }
        };
        let log = n - 2;
        let mut store = Self {
            dev,
            epoch,
            version,
            next_id: 1,
            log,
            end: if version == 1 { log + 1 } else { log },
            records: BTreeMap::new(),
            quarantine: Vec::new(),
            dropped: 0,
        };
        store.scan()?;
        Ok(Mount::Ready(store))
    }

    /// Makes an empty version 2 store on `dev`, whatever it held: copy 0
    /// as forming, one free run over the whole log, then copy 1 and copy 0
    /// as ready. `epoch` tells this store's headers from any older bytes
    /// on the device; pick it at random. Call it only on a device that
    /// mount found [`Mount::Erased`] or [`Mount::Forming`], or on the
    /// owner's explicit word: it destroys whatever the region held.
    pub fn format(mut dev: D, epoch: u64) -> Result<Self, LibraryError> {
        let n = dev.sectors();
        if n < 3 {
            return Err(too_small());
        }
        dev.write(0, &superblock_sector(n, epoch, 0, FORMING))
            .map_err(|e| io_error(0, e))?;
        let mut store = Self {
            dev,
            epoch,
            version: VERSION,
            next_id: 1,
            log: n - 2,
            end: n - 2,
            records: BTreeMap::new(),
            quarantine: Vec::new(),
            dropped: 0,
        };
        store.write_free(0, store.log, 1)?;
        store.write_super(1)?;
        store.write_super(0)?;
        Ok(store)
    }

    fn write_super(&mut self, copy: u8) -> Result<(), LibraryError> {
        let n = self.log + 2;
        let at = if copy == 0 { 0 } else { n - 1 };
        self.dev
            .write(at, &superblock_sector(n, self.epoch, copy, READY))
            .map_err(|e| io_error(at, e))
    }

    /// The store's version: 1 until [`Self::upgrade`], else 2.
    pub fn version(&self) -> u32 {
        self.version
    }

    /// Turns a version 1 store into version 2 in place: copy 1 goes into
    /// the last sector, then copy 0 is rewritten. No record moves. True
    /// when the store is version 2 afterwards; false, with nothing
    /// written, while a version 1 record or a quarantined sector still
    /// holds the last sector (this build never allocates it, so erasing
    /// that photo makes room). A write cut off at either step leaves a
    /// store that mounts, as version 1 or 2.
    pub fn upgrade(&mut self) -> Result<bool, LibraryError> {
        if self.version == VERSION {
            return Ok(true);
        }
        let last = (self.log, 1);
        if self.taken().any(|e| overlaps(e, last)) {
            return Ok(false);
        }
        self.write_super(1)?;
        self.write_super(0)?;
        self.version = VERSION;
        self.end = self.log;
        Ok(true)
    }

    /// The device, to hand back to its owner.
    pub fn into_device(self) -> D {
        self.dev
    }

    /// Headers mount found damaged (bytes of this store that no longer
    /// check out), plus records it had to refuse. Their sectors are set
    /// aside, not reused.
    pub fn dropped_headers(&self) -> u32 {
        self.dropped
    }

    /// Log sectors set aside at mount; see [`Self::dropped_headers`].
    pub fn quarantined_sectors(&self) -> u32 {
        let mut ranges = self.quarantine.clone();
        ranges.sort_unstable();
        let (mut total, mut at) = (0, 0);
        for (start, len) in ranges {
            let end = start + len;
            if end > at {
                total += end - start.max(at);
                at = end;
            }
        }
        total
    }

    fn read_log(&mut self, p: u32, s: &mut Sector) -> Result<(), LibraryError> {
        self.dev.read(1 + p, s).map_err(|e| io_error(1 + p, e))
    }

    fn write_log(&mut self, p: u32, s: &Sector) -> Result<(), LibraryError> {
        self.dev.write(1 + p, s).map_err(|e| io_error(1 + p, e))
    }

    fn parse(&self, p: u32, s: &Sector) -> Option<Header> {
        if !sealed(s) || le16(s, 8) != HEADER || le64(s, 16) != self.epoch {
            return None;
        }
        let sectors = le32(s, 12);
        if sectors == 0 {
            return None;
        }
        // A version 1 free run may reach the sector copy 1 now holds.
        if &s[..8] == FREE && self.end < self.log + 1 && sectors == self.log + 1 - p {
            return Some(Header::Free {
                sectors: sectors - 1,
                next_id: le64(s, 24),
            });
        }
        if sectors > self.end - p {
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
                    if len < 2 || start >= self.end || len > self.end - start {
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
                    seq: 0,
                    state: None,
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
            m if m == STATE => {
                (sectors == 1 && s[10] & !TRASHED == 0 && le64(s, 24) != 0).then(|| Header::State {
                    id: le64(s, 24),
                    trashed_ms: (s[10] & TRASHED != 0).then(|| le64(s, 32).cast_signed()),
                    seq: le32(s, 40),
                })
            }
            _ => None,
        }
    }

    /// Bytes that were a header of this store: the family magic and this
    /// store's epoch, in a sector that is no header that checks out.
    fn damaged(&self, s: &Sector) -> bool {
        &s[..4] == b"MRTN" && le64(s, 16) == self.epoch
    }

    /// Walks the log one run at a time and keeps the records whose every
    /// extent checks out. Every write keeps the walk on headers, so a sector
    /// that is no header is damage: it and the sectors walked after it, up
    /// to the next good header, go to the quarantine, as do records that
    /// fail a check. One with this store's magic family and epoch also
    /// counts as a dropped header. A photo whose header rotted keeps its
    /// sectors until someone decides.
    fn scan(&mut self) -> Result<(), LibraryError> {
        let mut s = [0; SECTOR];
        let mut found: Vec<Record> = Vec::new();
        // By (record id, extent index, start), so a cut-off write's leftover
        // with the same id never stands in for the record's own.
        let mut conts: BTreeMap<(u64, u8, u32), u32> = BTreeMap::new();
        let mut states: BTreeMap<u64, (u32, Option<i64>, u32)> = BTreeMap::new();
        let mut next_id = 1_u64;
        let mut open: Option<u32> = None;
        let mut p = 0;
        while p < self.end {
            self.read_log(p, &mut s)?;
            // A power cut during upgrade can leave the start of copy 1
            // where the final v1 free header was. Only skip an isolated
            // tail sector with this store's exact backup identity. Never
            // shorten a quarantine that began at an earlier header.
            if self.version == 1 && p == self.log && open.is_none() {
                let backup = superblock_sector(self.log + 2, self.epoch, 1, READY);
                if s[..26] == backup[..26] {
                    break;
                }
            }
            let step = match self.parse(p, &s) {
                Some(Header::Record(r, sectors)) => {
                    next_id = next_id.max(r.id.saturating_add(1));
                    found.push(r);
                    Some(sectors)
                }
                Some(Header::Cont { id, index, sectors }) => {
                    conts.insert((id, index, p), sectors);
                    next_id = next_id.max(id.saturating_add(1));
                    Some(sectors)
                }
                Some(Header::Free {
                    sectors,
                    next_id: n,
                }) => {
                    next_id = next_id.max(n);
                    Some(sectors)
                }
                Some(Header::State {
                    id,
                    trashed_ms,
                    seq,
                }) => {
                    let newer = states.get(&id).is_none_or(|old| seq > old.0);
                    if newer {
                        states.insert(id, (seq, trashed_ms, p));
                    }
                    next_id = next_id.max(id.saturating_add(1));
                    Some(1)
                }
                None => {
                    if self.damaged(&s) {
                        self.dropped += 1;
                    }
                    open.get_or_insert(p);
                    None
                }
            };
            if let Some(len) = step {
                if let Some(q) = open.take() {
                    self.quarantine.push((q, p - q));
                }
                p += len;
            } else {
                p += 1;
            }
        }
        if let Some(q) = open {
            self.quarantine.push((q, self.end - q));
        }
        self.resolve(found, &conts);
        for (id, (seq, trashed_ms, at)) in states {
            let clear = !self.taken().any(|e| overlaps(e, (at, 1)));
            if let Some(r) = self.records.get_mut(&id).filter(|_| clear) {
                r.seq = seq;
                r.trashed_ms = trashed_ms;
                r.state = Some(at);
            }
        }
        self.next_id = next_id;
        Ok(())
    }

    /// Keeps the records whose every extent checks out and that overlap no
    /// record with a lower id; the rest are refused and quarantined.
    fn resolve(&mut self, mut found: Vec<Record>, conts: &BTreeMap<(u64, u8, u32), u32>) {
        found.sort_by_key(|r| (r.id, r.extents[0].0));
        let mut owned: Vec<(u32, u32)> = Vec::new();
        let mut used: Vec<(u64, u8, u32)> = Vec::new();
        let mut refused = Vec::new();
        for r in found {
            let whole = r.extents[1..].iter().enumerate().all(|(i, e)| {
                conts.get(&(r.id, u8::try_from(i + 1).unwrap_or(0), e.0)) == Some(&e.1)
            });
            let holds: u32 = r.extents.iter().map(|e| e.1 - 1).sum();
            let clash = r
                .extents
                .iter()
                .enumerate()
                .any(|(i, &a)| owned.iter().chain(&r.extents[..i]).any(|&b| overlaps(a, b)));
            if whole && holds >= r.payload_sectors() && !clash && !self.records.contains_key(&r.id)
            {
                owned.extend(&r.extents);
                used.extend(
                    r.extents
                        .iter()
                        .enumerate()
                        .skip(1)
                        .map(|(i, e)| (r.id, u8::try_from(i).unwrap_or(0), e.0)),
                );
                self.records.insert(r.id, r);
            } else {
                refused.push(r);
            }
        }
        for r in refused {
            self.dropped += 1;
            self.quarantine.extend(&r.extents);
        }
        // Continuation runs of no record are what a cut-off write leaves;
        // with a damaged header in the log they may be a lost photo's.
        if self.dropped > 0 {
            for (key, &sectors) in conts {
                if !used.contains(key) {
                    self.quarantine.push((key.2, sectors));
                }
            }
        }
    }

    /// Every (start, sectors) held: records, their state runs, the
    /// quarantine.
    fn taken(&self) -> impl Iterator<Item = (u32, u32)> + '_ {
        self.held(&[])
    }

    fn held<'a>(&'a self, skip: &'a [u64]) -> impl Iterator<Item = (u32, u32)> + 'a {
        self.records
            .values()
            .filter(move |r| !skip.contains(&r.id))
            .flat_map(|r| r.extents.iter().copied().chain(r.state.map(|s| (s, 1))))
            .chain(self.quarantine.iter().copied())
    }

    /// Free runs, (start, sectors), in log order, as if the records in
    /// `skip` were gone.
    fn free_runs(&self, skip: &[u64]) -> Vec<(u32, u32)> {
        let mut used: Vec<(u32, u32)> = self.held(skip).collect();
        used.sort_unstable();
        let mut runs = Vec::new();
        let mut at = 0;
        for (start, len) in used {
            if start > at && at < self.log {
                runs.push((at, start.min(self.log) - at));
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
        put16(&mut s, 8, HEADER);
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

    /// Extents for `payload` sectors, as if the records in `skip` were
    /// gone: the first free run that fits whole, else runs in log order,
    /// at most [`MAX_EXTENTS`].
    fn allocate(&self, payload: u32, skip: &[u64]) -> Option<Vec<((u32, u32), u32)>> {
        let runs = self.free_runs(skip);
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

    /// Whether a photo of `len` main bytes would find room if the records
    /// in `skip` were erased first: free space split into more pieces than
    /// one record may span does not count.
    pub fn fits(&self, len: usize, skip: &[u64]) -> bool {
        len > 0 && self.allocate(sectors_for(len), skip).is_some()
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
        let Some(plan) = self.allocate(payload, &[]) else {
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
            seq: 0,
            state: None,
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
        let mut out = Vec::with_capacity((r.length as usize).saturating_add(SECTOR));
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

    /// Records a new trash state for `id` as a state run in free space:
    /// the shortest free run, the first of equals; a remainder becomes a
    /// free run first. The header and the state in force are not touched,
    /// so a write torn anywhere leaves the old state.
    fn rewrite(&mut self, id: u64, trashed_ms: Option<i64>) -> Result<bool, LibraryError> {
        let Some(mut r) = self.records.get(&id).cloned() else {
            return Ok(false);
        };
        if r.trashed_ms == trashed_ms {
            return Ok(true);
        }
        let Some(seq) = r.seq.checked_add(1) else {
            return Err(io_error(
                0,
                io::Error::other("trash state sequence exhausted"),
            ));
        };
        let runs = self.free_runs(&[]);
        let Some(&(at, len)) = runs.iter().min_by_key(|r| r.1) else {
            return Err(self.full(SECTOR as u64));
        };
        if len > 1 {
            self.write_free(at + 1, len - 1, self.next_id)?;
        }
        let mut s = self.header(*STATE, 1, id);
        s[10] = u8::from(trashed_ms.is_some());
        put64(&mut s, 32, trashed_ms.unwrap_or(0).cast_unsigned());
        put32(&mut s, 40, seq);
        seal(&mut s);
        self.write_log(at, &s)?;
        r.trashed_ms = trashed_ms;
        r.seq = seq;
        r.state = Some(at);
        self.records.insert(id, r);
        Ok(true)
    }

    /// Moves `id` to the trash at `at_ms`; false if there is no such
    /// photo. One state sector is written into free space (two when it
    /// splits a run); the photo stays readable.
    pub fn trash(&mut self, id: u64, at_ms: i64) -> Result<bool, LibraryError> {
        self.rewrite(id, Some(at_ms))
    }

    /// Takes `id` out of the trash; false if there is no such photo.
    pub fn restore(&mut self, id: u64) -> Result<bool, LibraryError> {
        self.rewrite(id, None)
    }

    /// Deletes `id` for good: its first header becomes a free run, which
    /// is the moment it is gone, then its other extents do. Its state run,
    /// if any, names an id that is never reused and becomes free space.
    /// False if there was no such photo.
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
    /// sectors of payload (one is its header). Quarantined sectors count
    /// as used.
    fn space_now(&self) -> Space {
        let total = u64::from(self.log) * SECTOR as u64;
        let free: u64 = self
            .free_runs(&[])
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

/// True when every sector but sector 0 reads as one erased byte (all 0x00
/// or all 0xFF). Sector 0 is left out: a format cut off in its first write
/// leaves only that sector changed.
fn erased<D: BlockDevice>(dev: &mut D) -> Result<bool, LibraryError> {
    let mut s = [0; SECTOR];
    dev.read(1, &mut s).map_err(|e| io_error(1, e))?;
    let fill = s[0];
    if !(fill == 0x00 || fill == 0xff) {
        return Ok(false);
    }
    for sector in 1..dev.sectors() {
        dev.read(sector, &mut s).map_err(|e| io_error(sector, e))?;
        if s.iter().any(|&x| x != fill) {
            return Ok(false);
        }
    }
    Ok(true)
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

    /// A photo of `len` bytes finds room once the records at `removing`
    /// are erased; see [`RecordStore::fits`].
    fn can_place(&self, len: u64, removing: &[&Path]) -> bool {
        let skip: Vec<u64> = removing.iter().filter_map(|p| id_of(p)).collect();
        usize::try_from(len).is_ok_and(|len| self.fits(len, &skip))
    }

    /// The payload sectors `path` holds: what erasing it frees at least.
    fn len(&self, path: &Path) -> Option<u64> {
        let r = self.records.get(&id_of(path)?)?;
        Some(u64::from(r.payload_sectors()) * SECTOR as u64)
    }
}
