#![allow(
    clippy::unwrap_used,
    clippy::panic,
    clippy::cast_possible_truncation,
    clippy::cast_possible_wrap,
    reason = "tests"
)]

use std::ffi::c_void;
use std::fmt::Write as _;
use std::io;
use std::path::Path;

use sha2::{Digest, Sha256};

use crate::block::{BlockDevice, CBlockDevice, FileDevice, MemoryDevice, SECTOR};
use crate::record::{id_of, jpeg_size, path_of, Meta, Mount, RecordKind, RecordStore, VERSION};
use crate::record_v1;
use crate::{Kind, Library, LibraryError, Store, RESERVE, STORAGE_FULL, TYPICAL_PHOTO};

const EPOCH: u64 = 0x0123_4567_89ab_cdef;
const JUNE: i64 = 1_781_000_000_000;

fn meta(taken_ms: i64) -> Meta {
    Meta {
        kind: RecordKind::Camera,
        taken_ms,
        width: 360,
        height: 480,
    }
}

fn bytes(len: usize, mul: usize, add: usize) -> Vec<u8> {
    (0..len).map(|i| ((i * mul + add) & 255) as u8).collect()
}

fn ready<D: BlockDevice>(dev: D) -> RecordStore<D> {
    match RecordStore::mount(dev).unwrap() {
        Mount::Ready(store) => store,
        _ => panic!("no store on the device"),
    }
}

fn hex(bytes: &[u8]) -> String {
    Sha256::digest(bytes)
        .iter()
        .fold(String::new(), |mut hex, b| {
            write!(hex, "{b:02x}").unwrap();
            hex
        })
}

fn kind<D>(m: &Mount<D>) -> &'static str {
    match m {
        Mount::Ready(_) => "ready",
        Mount::Erased(_) => "erased",
        Mount::Forming(_) => "forming",
        Mount::Foreign(_) => "foreign",
        Mount::Corrupt(_) => "corrupt",
        Mount::Unsupported { .. } => "unsupported",
    }
}

fn mount_kind(dev: MemoryDevice) -> &'static str {
    kind(&RecordStore::mount(dev).unwrap())
}

fn remount(store: RecordStore<MemoryDevice>) -> RecordStore<MemoryDevice> {
    ready(store.into_device())
}

fn golden_payloads() -> [Vec<u8>; 6] {
    [
        (0..1000)
            .map(|i: usize| ((i * 7 + 1) & 255) as u8)
            .collect(),
        (0..3000)
            .map(|i: usize| ((i * 13 + 5) & 255) as u8)
            .collect(),
        (0..200).map(|i: usize| ((i * 3) & 255) as u8).collect(),
        (0..700).map(|i: usize| ((i & 255) as u8) ^ 0x5a).collect(),
        (0..9000)
            .map(|i: usize| ((i * 5 + 3) & 255) as u8)
            .collect(),
        (0..5000)
            .map(|i: usize| ((i * 31 + 7) & 255) as u8)
            .collect(),
    ]
}

fn golden_meta(taken_ms: i64, width: u16, height: u16) -> Meta {
    Meta {
        kind: RecordKind::Camera,
        taken_ms,
        width,
        height,
    }
}

/// The golden sequence as version 1 wrote it, with the v1 code as it
/// shipped (`record_v1.rs`): the bytes the R1 holds. `tools/r1-deploy.py`'s
/// test and the R1 shell's C++ test assert the same digest.
fn golden_v1() -> MemoryDevice {
    let [m1, m2, t2, m3, m4, m5] = golden_payloads();
    let mut s = record_v1::RecordStore::format(MemoryDevice::new(40), EPOCH).unwrap();
    let v1 = |m: Meta| record_v1::Meta {
        kind: match m.kind {
            RecordKind::Camera => record_v1::RecordKind::Camera,
            RecordKind::Screenshot => record_v1::RecordKind::Screenshot,
        },
        taken_ms: m.taken_ms,
        width: m.width,
        height: m.height,
    };
    let shot = Meta {
        kind: RecordKind::Screenshot,
        ..golden_meta(1_766_000_001_000, 480, 360)
    };
    assert_eq!(
        s.put(&m1, &[], v1(golden_meta(1_766_000_000_000, 360, 480)))
            .unwrap(),
        1
    );
    assert_eq!(s.put(&m2, &t2, v1(shot)).unwrap(), 2);
    assert_eq!(
        s.put(&m3, &[], v1(golden_meta(1_766_000_003_000, 100, 100)))
            .unwrap(),
        3
    );
    assert_eq!(
        s.put(&m4, &[], v1(golden_meta(1_766_000_004_000, 360, 480)))
            .unwrap(),
        4
    );
    assert!(s.trash(1, 1_766_000_002_000).unwrap());
    assert!(s.erase(2).unwrap());
    assert_eq!(
        s.put(&m5, &[], v1(golden_meta(1_766_000_005_000, 360, 480)))
            .unwrap(),
        5
    );
    assert!(s.trash(3, 1_766_000_006_000).unwrap() && s.restore(3).unwrap());
    s.into_device()
}

const GOLDEN_V1: &str = "85335834db3eb52e83b2d28e1dacce4fd88282e60778d3936e48dc51fd422268";
const GOLDEN_V2: &str = "0bf38e86108efd7e8f6148c34317c2f3f2e3874fe31063cdaa8cf90ad72ff3ff";

#[test]
fn the_v1_golden_image_is_what_the_r1_holds() {
    assert_eq!(hex(golden_v1().bytes()), GOLDEN_V1);
}

/// What the golden sequence leaves, in any version: ids 1, 3, 4, 5, with
/// 1 in the trash.
fn assert_golden_records(s: &mut RecordStore<MemoryDevice>) {
    let [m1, _, _, m3, m4, m5] = golden_payloads();
    let ids: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
    assert_eq!(ids, [1, 3, 4, 5]);
    let trashed: Vec<Option<i64>> = s.entries().iter().map(|e| e.trashed_ms).collect();
    assert_eq!(trashed, [Some(1_766_000_002_000), None, None, None]);
    for (id, bytes) in [(1, m1), (3, m3), (4, m4), (5, m5)] {
        assert_eq!(s.read(id).unwrap(), bytes, "photo {id}");
    }
}

#[test]
fn a_v1_store_mounts_and_upgrades_in_place_keeping_every_record() {
    let v1 = golden_v1();
    let mut s = ready(v1.clone());
    assert_eq!((s.version(), s.dropped_headers()), (1, 0));
    assert_golden_records(&mut s);
    assert!(s.upgrade().unwrap());
    assert_eq!(s.version(), VERSION);
    let dev = s.into_device();
    // Only the two superblock copies changed: sector 0 and the last.
    let changed: Vec<usize> = (0..40)
        .filter(|&i| {
            dev.bytes()[i * SECTOR..(i + 1) * SECTOR] != v1.bytes()[i * SECTOR..(i + 1) * SECTOR]
        })
        .collect();
    assert_eq!(changed, [0, 39]);
    let mut s = ready(dev);
    assert_eq!(s.version(), VERSION);
    assert_golden_records(&mut s);
    // The upgraded store takes trash changes and new photos.
    assert!(s.restore(1).unwrap());
    assert!(s.erase(4).unwrap());
    let id = s.put(&bytes(600, 3, 3), &[], meta(9)).unwrap();
    let mut s = remount(s);
    assert_eq!(s.read(id).unwrap(), bytes(600, 3, 3));
    assert_eq!(s.entries()[0].trashed_ms, None);
}

#[test]
fn an_upgrade_cut_off_at_either_write_still_mounts_every_record() {
    for writes in 0..2 {
        let mut dev = Tearing::new(golden_v1(), writes);
        assert!(ready(&mut dev).upgrade().is_err());
        let mut s = ready(dev.inner);
        assert_eq!(s.version(), if writes == 0 { 1 } else { VERSION });
        assert_golden_records(&mut s);
        assert!(s.upgrade().unwrap());
        assert_golden_records(&mut remount(s));
    }
}

#[test]
fn a_torn_backup_over_the_last_free_header_allows_retry() {
    let mut old = record_v1::RecordStore::format(MemoryDevice::new(40), EPOCH).unwrap();
    let m = record_v1::Meta {
        kind: record_v1::RecordKind::Camera,
        taken_ms: 1,
        width: 1,
        height: 1,
    };
    let photo = bytes(37 * SECTOR, 1, 1);
    let id = old.put(&photo, &[], m).unwrap();
    let base = old.into_device();
    for cut in (64..SECTOR).step_by(64).chain([SECTOR - 1]) {
        let mut dev = TornSector {
            inner: base.clone(),
            left: 0,
            cut,
        };
        assert!(ready(&mut dev).upgrade().is_err());
        let mut s = ready(dev.inner);
        assert_eq!(s.read(id).unwrap(), photo);
        assert!(s.upgrade().unwrap());
        let mut s = remount(s);
        assert_eq!(s.version(), VERSION);
        assert_eq!(s.read(id).unwrap(), photo);
    }
}

#[test]
fn an_upgrade_waits_while_a_v1_photo_holds_the_last_sector() {
    // A v1 store filled to its last sector by the old code.
    let mut s = record_v1::RecordStore::format(MemoryDevice::new(40), EPOCH).unwrap();
    let m = record_v1::Meta {
        kind: record_v1::RecordKind::Camera,
        taken_ms: 1,
        width: 1,
        height: 1,
    };
    let first = s.put(&bytes(512 * 10, 1, 1), &[], m).unwrap();
    let last = s.put(&bytes(512 * 27, 1, 2), &[], m).unwrap();
    let dev = s.into_device();
    let mut s = ready(dev.clone());
    assert!(!s.upgrade().unwrap());
    assert_eq!(remount(s).version(), 1);
    let mut s = ready(dev);
    assert_eq!(s.read(last).unwrap(), bytes(512 * 27, 1, 2));
    // This build never allocates that sector; once the photo is erased
    // the upgrade goes through.
    s.erase(last).unwrap();
    let id = s.put(&bytes(512 * 26, 1, 3), &[], meta(2)).unwrap();
    assert!(s.upgrade().unwrap());
    let mut s = remount(s);
    assert_eq!(s.version(), VERSION);
    assert_eq!(s.read(first).unwrap(), bytes(512 * 10, 1, 1));
    assert_eq!(s.read(id).unwrap(), bytes(512 * 26, 1, 3));
}

/// The golden sequence written by this build, version 2 from the format,
/// on 48 sectors: state runs need room the version 1 image did not.
#[test]
fn the_v2_golden_image_matches_the_other_writers() {
    let [m1, m2, t2, m3, m4, m5] = golden_payloads();
    let mut s = RecordStore::format(MemoryDevice::new(48), EPOCH).unwrap();
    let shot = Meta {
        kind: RecordKind::Screenshot,
        ..golden_meta(1_766_000_001_000, 480, 360)
    };
    assert_eq!(
        s.put(&m1, &[], golden_meta(1_766_000_000_000, 360, 480))
            .unwrap(),
        1
    );
    assert_eq!(s.put(&m2, &t2, shot).unwrap(), 2);
    assert_eq!(
        s.put(&m3, &[], golden_meta(1_766_000_003_000, 100, 100))
            .unwrap(),
        3
    );
    assert_eq!(
        s.put(&m4, &[], golden_meta(1_766_000_004_000, 360, 480))
            .unwrap(),
        4
    );
    assert!(s.trash(1, 1_766_000_002_000).unwrap());
    assert!(s.erase(2).unwrap());
    assert_eq!(
        s.put(&m5, &[], golden_meta(1_766_000_005_000, 360, 480))
            .unwrap(),
        5
    );
    assert!(s.trash(3, 1_766_000_006_000).unwrap() && s.restore(3).unwrap());
    assert_golden_records(&mut s);
    let dev = s.into_device();
    assert_golden_records(&mut ready(dev.clone()));
    assert_eq!(hex(dev.bytes()), GOLDEN_V2);
}

#[test]
fn mount_tells_erased_forming_foreign_corrupt_and_unsupported_apart() {
    assert_eq!(mount_kind(MemoryDevice::new(64)), "erased");
    let mut ff = MemoryDevice::new(64);
    for n in 0..64 {
        ff.write(n, &[0xff; SECTOR]).unwrap();
    }
    assert_eq!(mount_kind(ff.clone()), "erased");
    // One byte of someone else's data is not an erased region.
    let mut other = MemoryDevice::new(64);
    other
        .write(20, &{
            let mut s = [0; SECTOR];
            s[100] = 1;
            s
        })
        .unwrap();
    assert_eq!(mount_kind(other), "foreign");
    // A format cut off after each write: forming until copy 1 lands.
    for (writes, want) in [(0, "erased"), (1, "forming"), (2, "forming"), (3, "ready")] {
        let mut dev = Tearing::new(MemoryDevice::new(64), writes);
        assert!(RecordStore::format(&mut dev, EPOCH).is_err());
        assert_eq!(mount_kind(dev.inner), want, "after {writes} writes");
    }
    // A version this build does not know.
    let mut dev = RecordStore::format(MemoryDevice::new(64), EPOCH)
        .unwrap()
        .into_device();
    let mut s = [0; SECTOR];
    dev.read(0, &mut s).unwrap();
    s[8] = 3;
    let crc = crate::record::crc32(&s[..508]);
    s[508..].copy_from_slice(&crc.to_le_bytes());
    dev.write(0, &s).unwrap();
    dev.write(63, &[0; SECTOR]).unwrap();
    assert!(matches!(
        RecordStore::mount(dev).unwrap(),
        Mount::Unsupported { version: 3, .. }
    ));
}

#[test]
fn one_damaged_superblock_copy_loses_nothing_and_two_write_nothing() {
    let mut s = RecordStore::format(MemoryDevice::new(64), EPOCH).unwrap();
    let id = s.put(&bytes(3_000, 1, 1), &[], meta(1)).unwrap();
    let mut dev = s.into_device();
    let mut sector = [0; SECTOR];
    dev.read(0, &mut sector).unwrap();
    sector[30] ^= 4;
    dev.write(0, &sector).unwrap();
    assert_eq!(ready(dev.clone()).read(id).unwrap(), bytes(3_000, 1, 1));
    // Copy 1 too: the store cannot be read, and mount writes nothing.
    dev.read(63, &mut sector).unwrap();
    sector[30] ^= 4;
    dev.write(63, &sector).unwrap();
    let before = dev.clone();
    let Mount::Corrupt(after) = RecordStore::mount(dev).unwrap() else {
        panic!("not corrupt");
    };
    assert_eq!(after.bytes(), before.bytes());
    // A v1 store has one copy: damage to it is Corrupt, never Erased.
    let mut v1 = golden_v1();
    v1.read(0, &mut sector).unwrap();
    sector[20] ^= 1;
    v1.write(0, &sector).unwrap();
    assert_eq!(mount_kind(v1), "corrupt");
}

#[test]
fn photos_survive_a_remount_in_any_order_of_trash_and_erase() {
    let mut s = RecordStore::format(MemoryDevice::new(400), EPOCH).unwrap();
    let a = s.put(&bytes(70_000, 3, 1), &[], meta(1)).unwrap();
    let b = s.put(&bytes(1, 1, 9), &[], meta(2)).unwrap();
    let c = s.put(&bytes(513, 5, 2), &[], meta(3)).unwrap();
    s.trash(b, 77).unwrap();
    s.erase(a).unwrap();
    let mut s = remount(s);
    let ids: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
    assert_eq!(ids, [b, c]);
    assert_eq!(s.entries()[0].trashed_ms, Some(77));
    assert_eq!(s.read(c).unwrap(), bytes(513, 5, 2));
    // Ids are never reused, not even the newest one after it is erased.
    s.erase(c).unwrap();
    let mut s = remount(s);
    assert_eq!(s.put(&[1], &[], meta(4)).unwrap(), c + 1);
}

#[test]
fn a_photo_spans_holes_when_no_run_fits_it() {
    let mut s = RecordStore::format(MemoryDevice::new(2 + 60), EPOCH).unwrap();
    let ids: Vec<u64> = (0..5)
        .map(|n| s.put(&bytes(5_000, 1, n), &[], meta(1)).unwrap())
        .collect();
    s.erase(ids[1]).unwrap();
    s.erase(ids[3]).unwrap();
    // Two holes of 11 sectors and a tail of 5: 24 sectors of payload in three runs.
    let big = bytes(24 * SECTOR - 100, 7, 3);
    let id = s.put(&big, &[], meta(9)).unwrap();
    assert_eq!(s.space().unwrap().free(), 0);
    let mut s = remount(s);
    assert_eq!(s.read(id).unwrap(), big);
    assert!(matches!(
        s.put(&[1], &[], meta(1)),
        Err(LibraryError::StorageFull { .. })
    ));
}

/// Writes go through until `left` runs out; then every write fails, as
/// when power is cut. The bytes already written stay.
struct Tearing<D> {
    inner: D,
    left: usize,
}

impl<D> Tearing<D> {
    fn new(inner: D, left: usize) -> Self {
        Self { inner, left }
    }
}

impl<D: BlockDevice> BlockDevice for &mut Tearing<D> {
    fn sectors(&self) -> u32 {
        self.inner.sectors()
    }
    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()> {
        self.inner.read(sector, buf)
    }
    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()> {
        if self.left == 0 {
            return Err(io::Error::other("power cut"));
        }
        self.left -= 1;
        self.inner.write(sector, buf)
    }
}

#[test]
fn a_cut_photo_that_filled_its_runs_exactly_never_lends_its_id() {
    let mut s = RecordStore::format(MemoryDevice::new(2 + 60), EPOCH).unwrap();
    let ids: Vec<u64> = (0..5)
        .map(|n| s.put(&bytes(5_000, 1, n), &[], meta(1)).unwrap())
        .collect();
    s.erase(ids[1]).unwrap();
    s.erase(ids[3]).unwrap();
    let base = s.into_device();
    // Three runs filled exactly: no free header carries the next id, only
    // the continuation headers name the photo.
    let big = bytes(24 * SECTOR - 100, 7, 3);
    let mut count = Tearing::new(base.clone(), usize::MAX);
    let cut_id = ready(&mut count).put(&big, &[], meta(9)).unwrap();
    let writes = usize::MAX - count.left;
    let mut torn = Tearing::new(base, writes - 1);
    assert!(ready(&mut torn).put(&big, &[], meta(9)).is_err());
    let mut s = ready(torn.inner);
    let id = s.put(&bytes(3_000, 2, 1), &[], meta(10)).unwrap();
    assert!(
        id > cut_id,
        "id {id} reused after a cut write named {cut_id}"
    );
    let mut s = remount(s);
    assert_eq!(s.read(id).unwrap(), bytes(3_000, 2, 1));
}

#[test]
fn a_sector_that_is_no_header_is_set_aside_not_reused() {
    let mut s = RecordStore::format(MemoryDevice::new(1 + 300), EPOCH).unwrap();
    let a = s.put(&bytes(9_000, 3, 1), &[], meta(1)).unwrap();
    let b = s.put(&bytes(4_000, 1, 1), &[], meta(2)).unwrap();
    let mut dev = s.into_device();
    // b's header (log sector 19, store sector 20) reads back as zeros.
    dev.write(20, &[0; SECTOR]).unwrap();
    let mut s = ready(dev);
    let ids: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
    assert_eq!(ids, vec![a]);
    assert_eq!(s.dropped_headers(), 0);
    assert_eq!(
        s.quarantined_sectors(),
        9,
        "b's sectors stay out of the free space"
    );
    // The rest of the log is one free run; b's sectors are not part of it.
    let room = usize::try_from(s.space().unwrap().free()).unwrap();
    assert!(matches!(
        s.put(&bytes(room + 1, 5, 1), &[], meta(3)),
        Err(LibraryError::StorageFull { .. })
    ));
    let c = s.put(&bytes(room, 5, 1), &[], meta(3)).unwrap();
    let mut dev = s.into_device();
    let mut raw = [0; SECTOR];
    dev.read(21, &mut raw).unwrap();
    assert_eq!(
        raw[..],
        bytes(4_000, 1, 1)[..SECTOR],
        "b's first payload sector untouched"
    );
    assert!(c > b);
}

/// A store with a kept photo, a trashed one and a hole between them.
fn populated() -> MemoryDevice {
    let mut s = RecordStore::format(MemoryDevice::new(1 + 300), EPOCH).unwrap();
    let kept = s.put(&bytes(9_000, 3, 1), &[], meta(1)).unwrap();
    let gap = s.put(&bytes(4_000, 1, 1), &[], meta(2)).unwrap();
    let bin = s.put(&bytes(6_000, 5, 1), &[], meta(3)).unwrap();
    s.erase(gap).unwrap();
    s.trash(bin, 50).unwrap();
    assert_eq!((kept, bin), (1, 3));
    s.into_device()
}

#[test]
fn a_photo_cut_off_at_any_write_is_never_half_there() {
    let before = populated();
    let free_before = ready(before.clone()).space().unwrap().free();
    // 30 sectors of payload: one remainder header, the payload in two
    // extents, one continuation header, the record header last.
    let photo = bytes(30 * SECTOR - 7, 11, 5);
    let mut writes = 0;
    loop {
        let mut dev = Tearing::new(before.clone(), writes);
        let done = ready(&mut dev).put(&photo, &[], meta(9)).is_ok();
        let mut s = ready(dev.inner);
        let ids: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
        assert_eq!(s.read(1).unwrap(), bytes(9_000, 3, 1));
        assert_eq!(s.read(3).unwrap(), bytes(6_000, 5, 1));
        if done {
            assert_eq!(ids, [1, 3, 4]);
            assert_eq!(s.read(4).unwrap(), photo);
            break;
        }
        assert_eq!(ids, [1, 3], "after {writes} writes");
        assert_eq!(
            s.space().unwrap().free(),
            free_before,
            "after {writes} writes"
        );
        // The space is usable again at once, and the id is not reused wrongly.
        let id = s.put(&photo, &[], meta(9)).unwrap();
        assert_eq!(remount(s).read(id).unwrap(), photo);
        writes += 1;
    }
    assert!(writes >= 4, "the photo took {writes} writes");
}

#[test]
fn an_erase_cut_off_at_any_write_leaves_the_photo_or_nothing() {
    let mut s = ready(populated());
    let photo = bytes(30 * SECTOR, 11, 5);
    let id = s.put(&photo, &[], meta(9)).unwrap();
    let before = s.into_device();
    for writes in 0..3 {
        let mut dev = Tearing::new(before.clone(), writes);
        let erased = ready(&mut dev).erase(id).is_ok();
        let mut s = ready(dev.inner);
        let present = s.entries().iter().any(|e| e.id == id);
        if writes == 0 {
            assert!(present && !erased);
            assert_eq!(s.read(id).unwrap(), photo);
        } else {
            assert!(!present, "after {writes} writes");
        }
        assert_eq!(s.read(1).unwrap(), bytes(9_000, 3, 1));
    }
}

#[test]
fn a_damaged_header_or_payload_is_caught() {
    let mut dev = populated();
    // Record 1's header is log sector 0, region sector 1.
    dev.write(1, &[0xa5; SECTOR]).unwrap();
    let s = ready(dev);
    assert_eq!(s.entries().iter().map(|e| e.id).collect::<Vec<_>>(), [3]);
    // Payload damage shows on read, not as a different photo.
    let mut dev = s.into_device();
    let start = 1 + 1 + 18 + 1 + 1 + 8;
    let mut sector = [0; SECTOR];
    dev.read(start, &mut sector).unwrap();
    sector[0] ^= 1;
    dev.write(start, &sector).unwrap();
    let mut s = ready(dev);
    assert!(matches!(s.read(3), Err(LibraryError::Read { .. })));
}

#[test]
fn a_rotted_header_is_counted_and_its_photo_is_never_written_over() {
    let mut dev = populated();
    let before = dev.clone();
    // One bit of record 1's header (log 0, region 1): its CRC fails.
    let mut sector = [0; SECTOR];
    dev.read(1, &mut sector).unwrap();
    sector[40] ^= 0x10;
    dev.write(1, &sector).unwrap();
    let mut s = ready(dev);
    assert_eq!(s.entries().iter().map(|e| e.id).collect::<Vec<_>>(), [3]);
    assert_eq!(s.dropped_headers(), 1);
    // Header and payload, up to the free run that follows: 19 sectors.
    assert_eq!(s.quarantined_sectors(), 19);
    // Fill every free sector: the photo's bytes stay as they were.
    while s.put(&bytes(1_000, 3, 7), &[], meta(5)).is_ok() {}
    let after = s.into_device();
    assert_eq!(
        after.bytes()[2 * SECTOR..20 * SECTOR],
        before.bytes()[2 * SECTOR..20 * SECTOR]
    );
    // A remount finds it set aside again.
    let s = ready(after);
    assert_eq!((s.dropped_headers(), s.quarantined_sectors()), (1, 19));
}

/// Writes go through until `left` runs out; that write lands only its
/// first `cut` bytes over the old sector, and every later write fails:
/// power cut inside a sector.
struct TornSector<D> {
    inner: D,
    left: usize,
    cut: usize,
}

impl<D: BlockDevice> BlockDevice for &mut TornSector<D> {
    fn sectors(&self) -> u32 {
        self.inner.sectors()
    }
    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()> {
        self.inner.read(sector, buf)
    }
    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()> {
        if self.left == 0 {
            if self.cut > 0 {
                let mut old = [0; SECTOR];
                self.inner.read(sector, &mut old)?;
                old[..self.cut].copy_from_slice(&buf[..self.cut]);
                self.inner.write(sector, &old)?;
                self.cut = 0;
            }
            return Err(io::Error::other("power cut"));
        }
        self.left -= 1;
        self.inner.write(sector, buf)
    }
}

#[test]
fn trash_and_restore_torn_inside_any_sector_keep_the_photo_and_a_state() {
    // Record 1 kept, record 3 trashed at 50.
    let before = populated();
    for (op, writes) in [("trash", 2), ("restore", 2)] {
        for at in 0..writes {
            for cut in (0..SECTOR).step_by(64).chain([SECTOR - 1]) {
                let mut dev = TornSector {
                    inner: before.clone(),
                    left: at,
                    cut,
                };
                let mut s = ready(&mut dev);
                let done = if op == "trash" {
                    s.trash(1, 99)
                } else {
                    s.restore(3)
                }
                .is_ok();
                assert!(!done, "{op} needs more than {at} writes");
                let mut s = ready(dev.inner);
                let state: Vec<Option<i64>> = s.entries().iter().map(|e| e.trashed_ms).collect();
                let (old, new) = if op == "trash" {
                    ([None, Some(50)], [Some(99), Some(50)])
                } else {
                    ([None, Some(50)], [None, None])
                };
                assert!(
                    state == old || state == new,
                    "{op} write {at} cut {cut}: {state:?}"
                );
                assert_eq!(s.read(1).unwrap(), bytes(9_000, 3, 1));
                assert_eq!(s.read(3).unwrap(), bytes(6_000, 5, 1));
                // The store keeps working.
                assert!(s.trash(1, 7).unwrap() && s.restore(1).unwrap());
                assert_eq!(remount(s).entries()[0].trashed_ms, None);
            }
        }
    }
}

#[test]
fn a_photo_or_erase_torn_inside_any_sector_never_costs_a_kept_photo() {
    let before = populated();
    let photo = bytes(30 * SECTOR - 7, 11, 5);
    for at in 0..34 {
        for cut in (0..SECTOR).step_by(64) {
            let mut dev = TornSector {
                inner: before.clone(),
                left: at,
                cut,
            };
            let done = ready(&mut dev).put(&photo, &[], meta(9)).is_ok();
            let mut s = ready(dev.inner);
            assert_eq!(
                s.read(1).unwrap(),
                bytes(9_000, 3, 1),
                "put write {at} cut {cut}"
            );
            assert_eq!(s.read(3).unwrap(), bytes(6_000, 5, 1));
            if let Some(e) = s.entries().iter().find(|e| e.id == 4) {
                assert_eq!(e.length as usize, photo.len());
                assert_eq!(s.read(4).unwrap(), photo);
            } else {
                assert!(!done);
            }
        }
    }
    let mut s = ready(before);
    s.put(&photo, &[], meta(9)).unwrap();
    let with = s.into_device();
    for at in 0..3 {
        for cut in (0..SECTOR).step_by(64) {
            let mut dev = TornSector {
                inner: with.clone(),
                left: at,
                cut,
            };
            let done = ready(&mut dev).erase(4).is_ok();
            let mut s = ready(dev.inner);
            assert_eq!(
                s.read(1).unwrap(),
                bytes(9_000, 3, 1),
                "erase write {at} cut {cut}"
            );
            if s.entries().iter().any(|e| e.id == 4) {
                assert!(!done, "erased photo came back");
                assert_eq!(s.read(4).unwrap(), photo);
            }
        }
    }
}

fn library(dir: &Path) -> Library {
    Library::open(&dir.join("lib.db"), dir.join("thumbs"), 64).unwrap()
}

/// A region holding the reserve plus `payload` bytes of photos in one run.
fn region(payload: u64) -> MemoryDevice {
    // Two superblock copies and one run header.
    let sectors = (RESERVE + payload).div_ceil(SECTOR as u64) + 3;
    MemoryDevice::new(u32::try_from(sectors).unwrap())
}

#[test]
fn photos_left_is_estimated_before_the_first_photo_and_after() {
    let s = RecordStore::format(region(10 * TYPICAL_PHOTO), EPOCH).unwrap();
    assert_eq!(s.space().unwrap().photos_remaining_estimate(), 10);
    // The real window: 23,036 sectors in the flashinfo journal window.
    let r1 = RecordStore::format(MemoryDevice::new(23_036), EPOCH).unwrap();
    let space = r1.space().unwrap();
    assert_eq!((space.total, space.free()), (11_793_408, 11_792_896));
    assert_eq!(space.photos_remaining_estimate(), 169);
}

#[test]
fn a_full_store_refuses_with_the_storage_full_code_and_keeps_every_photo() {
    let dir = tempfile::tempdir().unwrap();
    let lib = library(dir.path());
    let mut s = RecordStore::format(region(5 * 69_000), EPOCH).unwrap();
    let estimate = s.space().unwrap().photos_remaining_estimate();
    let mut ids = Vec::new();
    let err = loop {
        match lib.import(
            &mut s,
            "p.jpg",
            &bytes(69_000, 1, ids.len()),
            Kind::Photo,
            JUNE,
        ) {
            Ok(id) => ids.push(id),
            Err(e) => break e,
        }
    };
    assert!(err.to_string().starts_with(STORAGE_FULL), "{err}");
    assert!(matches!(err, LibraryError::StorageFull { .. }));
    // The estimate keeps the reserve back; the last photo may use it.
    let n = ids.len() as u64;
    assert!(
        n == estimate || n == estimate + 1,
        "{n} photos, estimate {estimate}"
    );
    let space = s.space().unwrap();
    assert!(space.is_full() && space.photos_remaining_estimate() == 0);
    let s = remount(s);
    assert_eq!(s.entries().len(), ids.len());
}

#[test]
fn a_full_store_evicts_the_oldest_trash_and_never_a_kept_photo() {
    let dir = tempfile::tempdir().unwrap();
    let lib = library(dir.path());
    let mut s = RecordStore::format(region(6 * 69_000), EPOCH).unwrap();
    let add = |s: &mut RecordStore<MemoryDevice>, n: usize| {
        lib.import(s, "p.jpg", &bytes(69_000, 1, n), Kind::Photo, JUNE)
            .unwrap()
    };
    let rows: Vec<i64> = (0..6).map(|n| add(&mut s, n)).collect();
    // Rows 1, 4 and 2 go to the trash in that order; 0, 3 and 5 are kept.
    for (age, row) in [rows[1], rows[4], rows[2]].into_iter().enumerate() {
        lib.trash(&[row], JUNE + age as i64).unwrap();
        let path = lib.item(row).unwrap().unwrap().path;
        s.trash(id_of(Path::new(&path)).unwrap(), JUNE + age as i64)
            .unwrap();
    }
    let paths: Vec<String> = rows
        .iter()
        .map(|&r| lib.item(r).unwrap().unwrap().path)
        .collect();
    add(&mut s, 6);
    let left: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
    let id = |n: usize| id_of(Path::new(&paths[n])).unwrap();
    assert_eq!(left, [id(0), id(2), id(3), id(4), id(5), 7]);
    add(&mut s, 7);
    add(&mut s, 8);
    let mut s = remount(s);
    let left: Vec<u64> = s.entries().iter().map(|e| e.id).collect();
    assert_eq!(left, [id(0), id(3), id(5), 7, 8, 9]);
    // The trash is empty now: the next photo is refused and nothing goes.
    let err = lib
        .import(&mut s, "p.jpg", &bytes(69_000, 1, 9), Kind::Photo, JUNE)
        .unwrap_err();
    assert!(err.to_string().starts_with(STORAGE_FULL), "{err}");
    assert_eq!(s.entries().iter().map(|e| e.id).collect::<Vec<_>>(), left);
}

#[test]
fn import_evicts_trash_when_free_space_is_too_scattered_to_hold_the_photo() {
    let dir = tempfile::tempdir().unwrap();
    let lib = library(dir.path());
    // 600 one-sector photos and a 50 KB one in the trash. Every other
    // small photo is erased: 300 holes of two sectors, about 150 KB free,
    // more than the reserve, yet 16 holes hold 8 KB of a photo at most.
    let mut s = RecordStore::format(MemoryDevice::new(2 + 1200 + 101), EPOCH).unwrap();
    let small: Vec<u64> = (0..600)
        .map(|n| s.put(&bytes(SECTOR, 1, n), &[], meta(1)).unwrap())
        .collect();
    let big = s.put(&bytes(100 * SECTOR, 1, 1), &[], meta(2)).unwrap();
    for &id in small.iter().step_by(2) {
        s.erase(id).unwrap();
    }
    let path = path_of(big).to_string_lossy().into_owned();
    lib.add(&crate::Found::new(path, Kind::Photo, JUNE))
        .unwrap();
    let row = lib.items(Kind::Photo, None).unwrap()[0].id;
    lib.trash(&[row], JUNE).unwrap();
    s.trash(big, JUNE).unwrap();
    let photo = bytes(20 * 1024, 1, 9);
    assert!(s.space().unwrap().free() >= RESERVE);
    assert!(!s.fits(photo.len(), &[]));
    assert!(s.fits(photo.len(), &[big]));
    let row = lib
        .import(&mut s, "p.jpg", &photo, Kind::Photo, JUNE)
        .unwrap_or_else(|e| panic!("{e}"));
    let path = lib.item(row).unwrap().unwrap().path;
    let mut s = remount(s);
    assert_eq!(s.read(id_of(Path::new(&path)).unwrap()).unwrap(), photo);
    assert!(
        !s.entries().iter().any(|e| e.id == big),
        "the trashed photo made the room"
    );
    assert_eq!(s.entries().len(), 300 + 1);
}

#[test]
fn import_needs_the_reserve_or_the_photo_whichever_is_larger() {
    let dir = tempfile::tempdir().unwrap();
    let lib = library(dir.path());
    // Exactly the reserve free: a small photo fits, then nothing does.
    let mut s = RecordStore::format(region(0), EPOCH).unwrap();
    assert_eq!(s.space().unwrap().free(), RESERVE);
    lib.import(&mut s, "a.jpg", &[1; 100], Kind::Photo, JUNE)
        .unwrap();
    let err = lib
        .import(&mut s, "b.jpg", &[1; 100], Kind::Photo, JUNE)
        .unwrap_err();
    assert!(matches!(err, LibraryError::StorageFull { needed, .. } if needed == RESERVE));
    // A photo larger than the reserve needs its own size.
    let mut s = RecordStore::format(region(RESERVE), EPOCH).unwrap();
    let huge = vec![1; usize::try_from(RESERVE * 2 + 1).unwrap()];
    let err = lib
        .import(&mut s, "c.jpg", &huge, Kind::Photo, JUNE)
        .unwrap_err();
    assert!(matches!(err, LibraryError::StorageFull { needed, .. } if needed == RESERVE * 2 + 1));
}

#[test]
fn a_file_device_keeps_photos_across_opens() {
    let dir = tempfile::tempdir().unwrap();
    let file = dir.path().join("photos.img");
    let mut s = RecordStore::format(FileDevice::open(&file, 200).unwrap(), EPOCH).unwrap();
    let path = s.write("x.jpg", &bytes(3_000, 1, 1)).unwrap();
    drop(s);
    let Mount::Ready(mut s) = RecordStore::mount(FileDevice::open(&file, 200).unwrap()).unwrap()
    else {
        panic!("store lost");
    };
    assert_eq!(s.read(id_of(&path).unwrap()).unwrap(), bytes(3_000, 1, 1));
    assert_eq!(s.len(&path), Some(6 * SECTOR as u64));
    s.remove(&path).unwrap();
    assert_eq!(s.len(&path), None);
}

static mut REGION: [u8; 64 * SECTOR] = [0; 64 * SECTOR];

unsafe extern "C" fn c_read(ctx: *mut c_void, sector: u32, dst: *mut u8) -> i32 {
    let base = ctx.cast::<u8>();
    // SAFETY: the test's region is 64 sectors and `sector` is checked by the device.
    unsafe { std::ptr::copy_nonoverlapping(base.add(sector as usize * SECTOR), dst, SECTOR) };
    1
}

unsafe extern "C" fn c_write(ctx: *mut c_void, sector: u32, src: *const u8) -> i32 {
    if sector == 62 {
        return 0;
    }
    let base = ctx.cast::<u8>();
    // SAFETY: as in `c_read`.
    unsafe { std::ptr::copy_nonoverlapping(src, base.add(sector as usize * SECTOR), SECTOR) };
    1
}

#[test]
fn c_hooks_carry_a_store_and_their_failures() {
    // REGION is used by this test only, through these hooks only.
    let ctx = (&raw mut REGION).cast::<c_void>();
    // SAFETY: the hooks touch 64 sectors from ctx; the device stops at 64.
    let dev = unsafe { CBlockDevice::new(ctx, 64, c_read, c_write) };
    let mut s = RecordStore::format(dev, EPOCH).unwrap();
    let id = s.put(&bytes(2_000, 1, 1), &[], meta(1)).unwrap();
    // SAFETY: as above.
    let dev = unsafe { CBlockDevice::new(ctx, 64, c_read, c_write) };
    let mut s2 = ready(dev);
    assert_eq!(s2.read(id).unwrap(), bytes(2_000, 1, 1));
    // The hook refuses sector 62 (log 61, the last before copy 1): a photo
    // reaching it fails, and the store stays as it was.
    let fill = bytes(56 * SECTOR, 1, 2);
    assert!(matches!(
        s.put(&fill, &[], meta(2)),
        Err(LibraryError::Io { .. })
    ));
    // SAFETY: as above.
    let dev = unsafe { CBlockDevice::new(ctx, 64, c_read, c_write) };
    assert_eq!(ready(dev).entries().len(), 1);
}

#[test]
fn paths_and_jpeg_sizes() {
    assert_eq!(id_of(&path_of(42)), Some(42));
    assert_eq!(id_of(Path::new("/r1-photos/0.jpg")), None);
    assert_eq!(id_of(Path::new("/elsewhere/4.jpg")), None);
    let mut jpeg = Vec::new();
    image::codecs::jpeg::JpegEncoder::new_with_quality(&mut jpeg, 85)
        .encode(&[128; 36 * 48 * 3], 36, 48, image::ExtendedColorType::Rgb8)
        .unwrap();
    assert_eq!(jpeg_size(&jpeg), Some((36, 48)));
    assert_eq!(jpeg_size(&jpeg[..10]), None);
    assert_eq!(jpeg_size(b"not a jpeg"), None);
}
