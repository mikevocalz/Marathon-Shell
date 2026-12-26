//! Raw 512-byte sectors under a [`crate::RecordStore`]. A host test runs
//! the store over a file or memory; on the R1 the same store runs over C
//! read and write hooks that reach the eMMC through the shell's MSDC0
//! driver, inside the flashinfo journal window only.

use std::ffi::c_void;
use std::fs::{File, OpenOptions};
use std::io;
use std::os::unix::fs::FileExt;
use std::path::Path;

/// Bytes in a sector.
pub const SECTOR: usize = 512;

/// A region of sectors, numbered from 0. A write that returns `Ok` is
/// durable: the store orders its writes so that a write cut off by power
/// loss leaves the last record unwritten, never a half record.
pub trait BlockDevice: Send {
    /// How many sectors the region has.
    fn sectors(&self) -> u32;
    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()>;
    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()>;
}

fn out_of_range(sector: u32, sectors: u32) -> io::Error {
    io::Error::new(
        io::ErrorKind::InvalidInput,
        format!("sector {sector} is outside a region of {sectors}"),
    )
}

/// Sectors in memory, zeroed: for tests and for a store that lives only
/// until the process ends.
#[derive(Clone, Debug)]
pub struct MemoryDevice {
    bytes: Vec<u8>,
}

/// Byte offset of `sector`, or `None` where it does not fit a `usize`
/// (a 32-bit target with a region of 8 Mi sectors or more).
fn offset(sector: u32) -> Option<usize> {
    usize::try_from(sector).ok()?.checked_mul(SECTOR)
}

impl MemoryDevice {
    /// `sectors` zeroed sectors. `None` when the region does not fit in
    /// this target's address space.
    pub fn try_new(sectors: u32) -> Option<Self> {
        Some(Self {
            bytes: vec![0; offset(sectors)?],
        })
    }

    /// `sectors` zeroed sectors.
    ///
    /// # Panics
    /// When the region does not fit in this target's address space; see
    /// [`Self::try_new`].
    #[allow(
        clippy::expect_used,
        reason = "documented panic; try_new is the checked form"
    )]
    pub fn new(sectors: u32) -> Self {
        Self::try_new(sectors).expect("memory region larger than the address space")
    }

    /// The whole region, as written.
    pub fn bytes(&self) -> &[u8] {
        &self.bytes
    }

    fn range(&self, sector: u32) -> io::Result<std::ops::Range<usize>> {
        match offset(sector) {
            Some(start) if start < self.bytes.len() && self.bytes.len() - start >= SECTOR => {
                Ok(start..start + SECTOR)
            }
            _ => Err(out_of_range(sector, self.sectors())),
        }
    }
}

impl BlockDevice for MemoryDevice {
    fn sectors(&self) -> u32 {
        u32::try_from(self.bytes.len() / SECTOR).unwrap_or(u32::MAX)
    }

    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()> {
        let range = self.range(sector)?;
        buf.copy_from_slice(&self.bytes[range]);
        Ok(())
    }

    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()> {
        let range = self.range(sector)?;
        self.bytes[range].copy_from_slice(buf);
        Ok(())
    }
}

/// Sectors in a file of `sectors` * 512 bytes, made (sparse, zeroed) if
/// it is missing or shorter. Each write is flushed before it returns.
#[derive(Debug)]
pub struct FileDevice {
    file: File,
    sectors: u32,
}

impl FileDevice {
    pub fn open(path: &Path, sectors: u32) -> io::Result<Self> {
        let file = OpenOptions::new()
            .read(true)
            .write(true)
            .create(true)
            .truncate(false)
            .open(path)?;
        let len = u64::from(sectors) * SECTOR as u64;
        if file.metadata()?.len() < len {
            file.set_len(len)?;
        }
        Ok(Self { file, sectors })
    }
}

impl BlockDevice for FileDevice {
    fn sectors(&self) -> u32 {
        self.sectors
    }

    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()> {
        if sector >= self.sectors {
            return Err(out_of_range(sector, self.sectors));
        }
        self.file
            .read_exact_at(buf, u64::from(sector) * SECTOR as u64)
    }

    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()> {
        if sector >= self.sectors {
            return Err(out_of_range(sector, self.sectors));
        }
        self.file
            .write_all_at(buf, u64::from(sector) * SECTOR as u64)?;
        self.file.sync_data()
    }
}

/// Reads or writes one sector of a C region: 1 on success, 0 on failure.
/// The same convention as the R1's `internal_read`/`internal_write`.
pub type SectorRead = unsafe extern "C" fn(ctx: *mut c_void, sector: u32, dst: *mut u8) -> i32;
pub type SectorWrite = unsafe extern "C" fn(ctx: *mut c_void, sector: u32, src: *const u8) -> i32;

/// A region served by C hooks. On the R1 the hooks map region sectors
/// onto the photo extents of the flashinfo journal window and write
/// through `msdc.c`, whose `r1_window_lba` check refuses anything outside
/// flashinfo [1 MiB, 16 MiB).
#[derive(Debug)]
pub struct CBlockDevice {
    ctx: *mut c_void,
    sectors: u32,
    read: SectorRead,
    write: SectorWrite,
}

impl CBlockDevice {
    /// # Safety
    /// For as long as the device lives, `read` and `write` may be called
    /// with `ctx` and any sector below `sectors`, from whichever thread
    /// owns the store (one at a time), with a 512-byte buffer.
    pub unsafe fn new(
        ctx: *mut c_void,
        sectors: u32,
        read: SectorRead,
        write: SectorWrite,
    ) -> Self {
        Self {
            ctx,
            sectors,
            read,
            write,
        }
    }
}

// SAFETY: `new`'s contract makes the hooks callable from the thread that
// owns the store; the store is used by one thread at a time (`&mut self`).
unsafe impl Send for CBlockDevice {}

impl BlockDevice for CBlockDevice {
    fn sectors(&self) -> u32 {
        self.sectors
    }

    fn read(&mut self, sector: u32, buf: &mut [u8; SECTOR]) -> io::Result<()> {
        if sector >= self.sectors {
            return Err(out_of_range(sector, self.sectors));
        }
        // SAFETY: `new`'s contract; `buf` is 512 writable bytes.
        if unsafe { (self.read)(self.ctx, sector, buf.as_mut_ptr()) } == 1 {
            Ok(())
        } else {
            Err(io::Error::other(format!("sector {sector}: read failed")))
        }
    }

    fn write(&mut self, sector: u32, buf: &[u8; SECTOR]) -> io::Result<()> {
        if sector >= self.sectors {
            return Err(out_of_range(sector, self.sectors));
        }
        // SAFETY: `new`'s contract; `buf` is 512 readable bytes.
        if unsafe { (self.write)(self.ctx, sector, buf.as_ptr()) } == 1 {
            Ok(())
        } else {
            Err(io::Error::other(format!("sector {sector}: write failed")))
        }
    }
}
