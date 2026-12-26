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
use crate::record::{id_of, jpeg_size, path_of, Meta, Mount, RecordKind, RecordStore};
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
        Mount::Blank(_) => panic!("no store on the device"),
    }
}

fn remount(store: RecordStore<MemoryDevice>) -> RecordStore<MemoryDevice> {
    ready(store.into_device())
}

/// FORMAT.md's golden sequence; `tools/r1-deploy.py`'s test and the R1
/// shell's C++ test assert the same digest.
#[test]
fn the_golden_image_matches_the_other_writers() {
    let mut s = RecordStore::format(MemoryDevice::new(40), EPOCH).unwrap();
    let m = |taken_ms, width, height| Meta {
        kind: RecordKind::Camera,
        taken_ms,
        width,
        height,
    };
    let main1: Vec<u8> = (0..1000)
        .map(|i: usize| ((i * 7 + 1) & 255) as u8)
        .collect();
    assert_eq!(
        s.put(&main1, &[], m(1_766_000_000_000, 360, 480)).unwrap(),
        1
    );
    let main2: Vec<u8> = (0..3000)
        .map(|i: usize| ((i * 13 + 5) & 255) as u8)
        .collect();
    let thumb2: Vec<u8> = (0..200).map(|i: usize| ((i * 3) & 255) as u8).collect();
    let shot = Meta {
        kind: RecordKind::Screenshot,
        ..m(1_766_000_001_000, 480, 360)
    };
    assert_eq!(s.put(&main2, &thumb2, shot).unwrap(), 2);
    let main3: Vec<u8> = (0..700).map(|i: usize| ((i & 255) as u8) ^ 0x5a).collect();
    assert_eq!(
        s.put(&main3, &[], m(1_766_000_003_000, 100, 100)).unwrap(),
        3
    );
    let main4: Vec<u8> = (0..9000)
        .map(|i: usize| ((i * 5 + 3) & 255) as u8)
        .collect();
    assert_eq!(
        s.put(&main4, &[], m(1_766_000_004_000, 360, 480)).unwrap(),
        4
    );
    assert!(s.trash(1, 1_766_000_002_000).unwrap());
    assert!(s.erase(2).unwrap());
    let main5: Vec<u8> = (0..5000)
        .map(|i: usize| ((i * 31 + 7) & 255) as u8)
        .collect();
    assert_eq!(
        s.put(&main5, &[], m(1_766_000_005_000, 360, 480)).unwrap(),
        5
    );
    assert!(s.trash(3, 1_766_000_006_000).unwrap() && s.restore(3).unwrap());
    let five = s.entries().into_iter().find(|e| e.id == 5).unwrap();
    assert_eq!(five.sectors, 12);
    assert_eq!(s.read(5).unwrap(), main5);
    let digest = Sha256::digest(s.into_device().bytes());
    let hex = digest.iter().fold(String::new(), |mut hex, b| {
        write!(hex, "{b:02x}").unwrap();
        hex
    });
    assert_eq!(
        hex,
        "85335834db3eb52e83b2d28e1dacce4fd88282e60778d3936e48dc51fd422268"
    );
}

#[test]
fn a_blank_or_torn_format_is_not_a_store() {
    assert!(matches!(
        RecordStore::mount(MemoryDevice::new(64)).unwrap(),
        Mount::Blank(_)
    ));
    // The superblock goes last: a format cut off before it leaves no store.
    let mut dev = Tearing::new(MemoryDevice::new(64), 1);
    assert!(RecordStore::format(&mut dev, EPOCH).is_err());
    assert!(matches!(
        RecordStore::mount(dev.inner).unwrap(),
        Mount::Blank(_)
    ));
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
    let mut s = RecordStore::format(MemoryDevice::new(1 + 60), EPOCH).unwrap();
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

fn library(dir: &Path) -> Library {
    Library::open(&dir.join("lib.db"), dir.join("thumbs"), 64).unwrap()
}

/// A region holding the reserve plus `payload` bytes of photos in one run.
fn region(payload: u64) -> MemoryDevice {
    let sectors = (RESERVE + payload).div_ceil(SECTOR as u64) + 2;
    MemoryDevice::new(u32::try_from(sectors).unwrap())
}

#[test]
fn photos_left_is_estimated_before_the_first_photo_and_after() {
    let s = RecordStore::format(region(10 * TYPICAL_PHOTO), EPOCH).unwrap();
    assert_eq!(s.space().unwrap().photos_remaining_estimate(), 10);
    // The real window: 23,036 sectors in the flashinfo journal window.
    let r1 = RecordStore::format(MemoryDevice::new(23_036), EPOCH).unwrap();
    let space = r1.space().unwrap();
    assert_eq!((space.total, space.free()), (11_793_920, 11_793_408));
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
    if sector == 63 {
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
    // The hook refuses sector 63 (log 62): a photo reaching it fails, and
    // the store stays as it was.
    let fill = bytes(57 * SECTOR, 1, 2);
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
