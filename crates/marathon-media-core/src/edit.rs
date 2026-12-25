//! The photo editor. Geometry (crop, rotate, flip) is done here on
//! decoded pixels, after the photo's EXIF orientation. Exposure, contrast
//! and white balance are photo-engine's develop step (nitro-forge
//! `e353eff`), run through its `processPreview` command.
//!
//! `processPreview` takes at most `MAX_TILE_PIXELS` pixels and
//! `MAX_TILE_SIDE` on a side. Its loop works on each pixel alone, so an
//! export runs a full-size photo through it in tiles of that size and
//! stitches them; `tiled_develop_matches_one_pass` checks that the result
//! is the same, byte for byte, as one call.
//!
//! [`Recipe`] is the apps' `EditRecipe` (`apps/media-shared/src/native/
//! photo-editor.ts`); [`Recipe::to_edit`] turns it into an [`Edit`]. The
//! mono and vivid filters are a [`Look`] applied to each developed pixel,
//! as photo-engine has no saturation control.

use std::fs::{self, File, OpenOptions};
use std::io::{self, BufWriter, Cursor, Write};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

use ignition_core::{Command, Engine, EngineError};
use image::codecs::jpeg::JpegEncoder;
use image::imageops::{self, FilterType};
use image::metadata::Orientation;
use image::{
    DynamicImage, GenericImage, GenericImageView, ImageDecoder, ImageReader, RgbImage, RgbaImage,
};
pub use photo_engine::Develop;
use photo_engine::PhotoEngine;
use rusqlite::OptionalExtension;
use serde_json::json;
use sha2::{Digest, Sha256};

use crate::{Found, Kind, Library, LibraryError};

/// The most pixels photo-engine's `processPreview` takes in one call
/// (its `MAX_PIXELS`).
pub const MAX_TILE_PIXELS: u32 = 1_048_576;
/// The longest side photo-engine's `processPreview` takes (its
/// `MAX_SIDE`).
pub const MAX_TILE_SIDE: u32 = 4096;
/// Exports develop in squares of this side: 1024 × 1024 is
/// `MAX_TILE_PIXELS`. Previews are at most this long on either side.
pub const TILE_SIDE: u32 = 1024;
// MAX_TILE_PIXELS and MAX_TILE_SIDE copy photo-engine's limits at the rev
// pinned in Cargo.toml. A tile must fit both, or every export fails.
const _: () = assert!(TILE_SIDE * TILE_SIDE <= MAX_TILE_PIXELS && TILE_SIDE <= MAX_TILE_SIDE);
/// The only pixel format `processPreview` takes.
const FORMAT: &str = "rgba8-straight-srgb";
/// The same quality as the library's JPEG thumbnails.
const JPEG_QUALITY: u8 = 92;
/// How many "(edited N)" names an export tries before giving up.
const NAME_ATTEMPTS: u32 = 1000;

/// A clockwise turn, in quarter turns.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Rotation {
    #[default]
    None,
    Cw90,
    Cw180,
    Cw270,
}

/// A rectangle of the photo as shown (EXIF orientation applied), in
/// pixels from its top-left corner.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Crop {
    pub x: u32,
    pub y: u32,
    pub width: u32,
    pub height: u32,
}

impl Crop {
    /// Whether the rectangle is not empty and lies inside a `width` ×
    /// `height` picture.
    pub fn fits(&self, width: u32, height: u32) -> bool {
        self.width > 0
            && self.height > 0
            && self.x.checked_add(self.width).is_some_and(|r| r <= width)
            && self.y.checked_add(self.height).is_some_and(|b| b <= height)
    }
}

/// Crop, then rotate, then flip; each step sees the previous one's result.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Geometry {
    pub crop: Option<Crop>,
    pub rotation: Rotation,
    pub flip_horizontal: bool,
    pub flip_vertical: bool,
}

/// An edit: geometry, then photo-engine's develop recipe, then a look.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Edit {
    pub geometry: Geometry,
    pub develop: Develop,
    pub look: Look,
}

/// A change to each developed pixel's saturation, in sRGB, around its
/// Rec. 709 luma.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Look {
    #[default]
    None,
    /// No colour: every channel set to the luma.
    Mono,
    /// Saturation times `VIVID_SATURATION`.
    Vivid,
}

/// How much the vivid look multiplies saturation.
pub const VIVID_SATURATION: i32 = 135;

impl Look {
    fn apply(self, image: &mut RgbaImage) {
        if self == Self::None {
            return;
        }
        for pixel in image.pixels_mut() {
            let [red, green, blue, _] = pixel.0.map(i32::from);
            let luma = (2126 * red + 7152 * green + 722 * blue + 5000) / 10_000;
            for channel in &mut pixel.0[..3] {
                let value = match self {
                    Self::Mono => luma,
                    Self::Vivid | Self::None => {
                        luma + (VIVID_SATURATION * (i32::from(*channel) - luma)) / 100
                    }
                };
                *channel = u8::try_from(value.clamp(0, 255)).unwrap_or(u8::MAX);
            }
        }
    }
}

/// The apps' filters (`EditFilter`).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Filter {
    #[default]
    None,
    Mono,
    Warm,
    Cool,
    Vivid,
}

/// A rectangle of the photo as shown, in fractions 0..=1 of its width and
/// height (`CropRect`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct CropRect {
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}

/// The apps' edit recipe (`EditRecipe`), field for field.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Recipe {
    /// Clockwise quarter turns, 0..=3.
    pub rotation_quarter_turns: u8,
    /// Mirrored left to right, after the turn.
    pub flipped: bool,
    /// Cut first, from the photo as shown before the turn ("0..1 of the
    /// source" in `EditRecipe`).
    pub crop: Option<CropRect>,
    /// -1..=1: ±`EXPOSURE_EV` stops.
    pub exposure: f64,
    /// -1..=1: contrast times 2^contrast.
    pub contrast: f64,
    /// -1..=1: white balance from `NEUTRAL_KELVIN` / 2 (cooler) to
    /// `NEUTRAL_KELVIN` × 2 (warmer).
    pub warmth: f64,
    pub filter: Filter,
}

/// The stops `exposure` ±1 means.
pub const EXPOSURE_EV: f64 = 2.0;
/// photo-engine's neutral white balance (its `WB_REFERENCE_KELVIN`):
/// `warmth` 0 is no white-balance change.
pub const NEUTRAL_KELVIN: f64 = 6500.0;
/// The warmth the warm filter adds and the cool filter takes away.
pub const FILTER_WARMTH: f64 = 0.35;
/// What a crop's right and bottom edges may pass 1 by, for fractions that
/// add up to a little over 1 in floating point.
const CROP_SLACK: f64 = 1e-9;

/// `v` if it is a number in -1..=1.
fn unit(name: &str, v: f64) -> Result<f64, EditError> {
    if (-1.0..=1.0).contains(&v) {
        Ok(v)
    } else {
        Err(EditError::Recipe(format!("{name} {v} is not in -1..1")))
    }
}

/// The pixel edge at fraction `f` (0..=1) of `side`.
#[allow(
    clippy::cast_possible_truncation,
    clippy::cast_sign_loss,
    reason = "f is in 0..=1, so the rounded product is in 0..=side"
)]
fn edge(f: f64, side: u32) -> u32 {
    (f.clamp(0.0, 1.0) * f64::from(side)).round() as u32
}

impl CropRect {
    /// The rectangle in pixels of a `width` × `height` photo as shown.
    ///
    /// # Errors
    /// `Recipe` if it is not inside 0..1 or is empty; `CropOutOfRange` if
    /// it rounds to no pixels.
    pub fn to_pixels(&self, width: u32, height: u32) -> Result<Crop, EditError> {
        let fits = |at: f64, len: f64| at >= 0.0 && len > 0.0 && at + len <= 1.0 + CROP_SLACK;
        if !(fits(self.x, self.width) && fits(self.y, self.height)) {
            return Err(EditError::Recipe(format!(
                "crop {self:?} is not inside 0..1"
            )));
        }
        let (left, top) = (edge(self.x, width), edge(self.y, height));
        let crop = Crop {
            x: left,
            y: top,
            width: edge(self.x + self.width, width) - left,
            height: edge(self.y + self.height, height) - top,
        };
        if crop.fits(width, height) {
            Ok(crop)
        } else {
            Err(EditError::CropOutOfRange {
                crop,
                width,
                height,
            })
        }
    }
}

impl Recipe {
    /// The edit this recipe means for a photo shown `width` × `height`.
    ///
    /// # Errors
    /// `Recipe` for a value out of its range, NaN or infinite; the crop's
    /// errors as in [`CropRect::to_pixels`].
    pub fn to_edit(&self, width: u32, height: u32) -> Result<Edit, EditError> {
        let exposure = unit("exposure", self.exposure)?;
        let contrast = unit("contrast", self.contrast)?;
        let shift = match self.filter {
            Filter::Warm => FILTER_WARMTH,
            Filter::Cool => -FILTER_WARMTH,
            _ => 0.0,
        };
        // The input is checked; only the filter's shift is held to the
        // range, so warm on top of warmth 1 stays at warmth 1.
        let warmth = (unit("warmth", self.warmth)? + shift).clamp(-1.0, 1.0);
        let rotation = match self.rotation_quarter_turns {
            0 => Rotation::None,
            1 => Rotation::Cw90,
            2 => Rotation::Cw180,
            3 => Rotation::Cw270,
            n => {
                return Err(EditError::Recipe(format!(
                    "rotation {n} quarter turns is not in 0..3"
                )))
            }
        };
        Ok(Edit {
            geometry: Geometry {
                crop: self.crop.map(|c| c.to_pixels(width, height)).transpose()?,
                rotation,
                flip_horizontal: self.flipped,
                flip_vertical: false,
            },
            develop: Develop {
                exposure_ev: EXPOSURE_EV * exposure,
                contrast: contrast.exp2(),
                temperature_kelvin: (warmth != 0.0).then(|| NEUTRAL_KELVIN * warmth.exp2()),
                ..Develop::default()
            },
            look: match self.filter {
                Filter::Mono => Look::Mono,
                Filter::Vivid => Look::Vivid,
                _ => Look::None,
            },
        })
    }
}

/// Why an edit could not be applied.
#[derive(Debug, thiserror::Error)]
#[non_exhaustive]
pub enum EditError {
    /// The crop is empty or reaches past the photo as shown.
    #[error("crop {crop:?} does not fit the {width}x{height} photo")]
    CropOutOfRange { crop: Crop, width: u32, height: u32 },
    /// A preview was asked for at 0 pixels.
    #[error("a preview needs a size above 0")]
    PreviewSize,
    /// A recipe value is out of its range.
    #[error("edit recipe: {0}")]
    Recipe(String),
    /// A JPEG quality outside 1..=100.
    #[error("JPEG quality {0} is not in 1..100")]
    Quality(u8),
    /// An export was asked to fit 0 pixels.
    #[error("an export's longest edge needs to be above 0")]
    ExportSize,
    /// photo-engine refused the recipe or the pixels.
    #[error("photo-engine: {0}")]
    Engine(#[from] EngineError),
}

/// Crops, rotates and flips `image`.
pub fn apply_geometry(image: RgbaImage, geometry: &Geometry) -> Result<RgbaImage, EditError> {
    let image = match geometry.crop {
        None => image,
        Some(crop) if crop.fits(image.width(), image.height()) => crop_in_place(image, crop),
        Some(crop) => {
            return Err(EditError::CropOutOfRange {
                crop,
                width: image.width(),
                height: image.height(),
            })
        }
    };
    // A quarter turn needs a second buffer; a half turn does not.
    let mut image = match geometry.rotation {
        Rotation::None => image,
        Rotation::Cw90 => imageops::rotate90(&image),
        Rotation::Cw180 => {
            let mut image = image;
            imageops::rotate180_in_place(&mut image);
            image
        }
        Rotation::Cw270 => imageops::rotate270(&image),
    };
    if geometry.flip_horizontal {
        imageops::flip_horizontal_in_place(&mut image);
    }
    if geometry.flip_vertical {
        imageops::flip_vertical_in_place(&mut image);
    }
    Ok(image)
}

/// Cuts `crop` out of `image` inside its own buffer, so a full-size photo
/// is never held twice. `crop` must fit (`Crop::fits`).
fn crop_in_place(image: RgbaImage, crop: Crop) -> RgbaImage {
    const CHANNELS: usize = 4;
    let stride = image.width() as usize * CHANNELS;
    let row = crop.width as usize * CHANNELS;
    let left = crop.x as usize * CHANNELS;
    let mut raw = image.into_raw();
    for y in 0..crop.height as usize {
        let from = (crop.y as usize + y) * stride + left;
        raw.copy_within(from..from + row, y * row);
    }
    raw.truncate(row * crop.height as usize);
    RgbaImage::from_raw(crop.width, crop.height, raw)
        .unwrap_or_else(|| unreachable!("the buffer is exactly width x height x 4"))
}

/// One pixel over opaque white, as a JPEG has no alpha.
fn over_white(p: [u8; 4]) -> [u8; 3] {
    let a = u32::from(p[3]);
    let mix = |c: u8| {
        let v = (u32::from(c) * a + 255 * (255 - a) + 127) / 255;
        u8::try_from(v).unwrap_or(u8::MAX)
    };
    [mix(p[0]), mix(p[1]), mix(p[2])]
}

/// A photo-engine catalog holding one original, whose version carries the
/// recipe; `processPreview` runs against that version.
pub(crate) struct Developer {
    engine: PhotoEngine,
    original_id: String,
    version_id: String,
    sha256: String,
    develop: Develop,
    /// Applied to each tile after `processPreview`.
    pub(crate) look: Look,
}

/// A string field of a photo-engine reply.
fn field(data: &serde_json::Value, key: &str) -> Result<String, EngineError> {
    data.get(key)
        .and_then(serde_json::Value::as_str)
        .map(str::to_owned)
        .ok_or_else(|| EngineError::internal(format!("photo-engine reply has no {key}")))
}

impl Developer {
    /// A catalog for the original whose bytes hash to `sha256` (lowercase
    /// hex) and are `byte_length` long, developed with `develop`.
    pub(crate) fn new(
        develop: &Develop,
        sha256: &str,
        byte_length: u64,
    ) -> Result<Self, EditError> {
        let mut engine = PhotoEngine::new();
        let added = engine.apply(Command::new(
            "addOriginal",
            json!({
                "sha256": sha256,
                "asset_ref": "marathon:media",
                "byte_length": byte_length,
                "camera_make": "",
                "camera_model": "",
            }),
        ))?;
        let original_id = field(&added.data, "original_id")?;
        let version_id = field(&added.data, "version_id")?;
        engine.apply(Command::new(
            "setDevelop",
            json!({ "id": version_id, "develop": develop }),
        ))?;
        Ok(Self {
            engine,
            original_id,
            version_id,
            sha256: sha256.to_owned(),
            develop: develop.clone(),
            look: Look::None,
        })
    }

    /// One `processPreview` call over packed RGBA pixels.
    pub(crate) fn process(
        &mut self,
        rgba: Vec<u8>,
        width: u32,
        height: u32,
    ) -> Result<Vec<u8>, EditError> {
        let command = Command::new(
            "processPreview",
            json!({
                "version_id": self.version_id,
                "original_id": self.original_id,
                "original_sha256": self.sha256,
                "expected_develop": self.develop,
                "format": FORMAT,
                "width": width,
                "height": height,
            }),
        )
        .with_binary(Some(rgba));
        self.engine
            .apply(command)?
            .output
            .ok_or_else(|| EngineError::internal("processPreview returned no pixels").into())
    }

    /// Develops `image`, `tile` × `tile` pixels per call (the last row and
    /// column of tiles may be smaller), handing each developed tile and its
    /// top-left corner to `put`.
    fn develop_tiles(
        &mut self,
        image: &RgbaImage,
        tile: u32,
        mut put: impl FnMut(u32, u32, &RgbaImage) -> Result<(), EditError>,
    ) -> Result<(), EditError> {
        let (width, height) = image.dimensions();
        let mut y = 0;
        while y < height {
            let rows = tile.min(height - y);
            let mut x = 0;
            while x < width {
                let columns = tile.min(width - x);
                let part = image.view(x, y, columns, rows).to_image().into_raw();
                let mut done =
                    RgbaImage::from_raw(columns, rows, self.process(part, columns, rows)?)
                        .ok_or_else(|| EngineError::internal("processPreview changed the size"))?;
                self.look.apply(&mut done);
                put(x, y, &done)?;
                x += columns;
            }
            y += rows;
        }
        Ok(())
    }

    /// Develops `image` in place, `tile` × `tile` pixels per call.
    pub(crate) fn develop(&mut self, image: &mut RgbaImage, tile: u32) -> Result<(), EditError> {
        let source = std::mem::take(image);
        let mut out = RgbaImage::new(source.width(), source.height());
        self.develop_tiles(&source, tile, |x, y, done| {
            out.copy_from(done, x, y)
                .map_err(|e| EngineError::internal(e.to_string()).into())
        })?;
        *image = out;
        Ok(())
    }

    /// Develops `image`, `tile` × `tile` pixels per call, and lays each
    /// tile over white into an RGB picture for a JPEG. Takes `image` so it
    /// is freed before the JPEG is encoded.
    pub(crate) fn develop_over_white(
        &mut self,
        image: RgbaImage,
        tile: u32,
    ) -> Result<RgbImage, EditError> {
        let mut out = RgbImage::new(image.width(), image.height());
        self.develop_tiles(&image, tile, |x, y, done| {
            for (dx, dy, p) in done.enumerate_pixels() {
                out.put_pixel(x + dx, y + dy, image::Rgb(over_white(p.0)));
            }
            Ok(())
        })?;
        drop(image);
        Ok(out)
    }
}

/// Decodes a photo with its EXIF orientation applied; an unreadable
/// orientation counts as none, as for thumbnails.
fn decode_oriented(bytes: &[u8]) -> Result<RgbaImage, image::ImageError> {
    let mut decoder = ImageReader::new(Cursor::new(bytes))
        .with_guessed_format()?
        .into_decoder()?;
    let orientation = decoder.orientation().unwrap_or(Orientation::NoTransforms);
    let mut image = DynamicImage::from_decoder(decoder)?;
    image.apply_orientation(orientation);
    Ok(image.into_rgba8())
}

fn sha256_hex(bytes: &[u8]) -> String {
    const HEX: &[u8; 16] = b"0123456789abcdef";
    Sha256::digest(bytes)
        .iter()
        .flat_map(|b| [HEX[usize::from(b >> 4)], HEX[usize::from(b & 0xf)]])
        .map(char::from)
        .collect()
}

/// Makes a new file next to `source`: "<stem> (edited).jpg", or
/// "<stem> (edited N).jpg" if that is taken. Never opens an existing file.
fn new_file_next_to(source: &Path) -> Result<(PathBuf, File), LibraryError> {
    let dir = source.parent().unwrap_or_else(|| Path::new(""));
    let stem = source
        .file_stem()
        .map_or_else(|| "photo".into(), |s| s.to_string_lossy());
    let mut last = io::Error::from(io::ErrorKind::AlreadyExists);
    for n in 1..=NAME_ATTEMPTS {
        let name = if n == 1 {
            format!("{stem} (edited).jpg")
        } else {
            format!("{stem} (edited {n}).jpg")
        };
        let path = dir.join(name);
        match OpenOptions::new().write(true).create_new(true).open(&path) {
            Ok(file) => return Ok((path, file)),
            Err(e) if e.kind() == io::ErrorKind::AlreadyExists => last = e,
            Err(source) => {
                return Err(LibraryError::Write {
                    path: path.to_string_lossy().into_owned(),
                    source,
                })
            }
        }
    }
    Err(LibraryError::Write {
        path: dir
            .join(format!("{stem} (edited).jpg"))
            .to_string_lossy()
            .into_owned(),
        source: last,
    })
}

/// Encodes `rgb` as a JPEG into `file` and makes it durable: the buffer is
/// flushed and the file synced, so a full disk is an error here and not a
/// truncated file later.
fn write_jpeg(file: File, rgb: RgbImage, name: &str, quality: u8) -> Result<(), LibraryError> {
    let write_error = |source| LibraryError::Write {
        path: name.to_owned(),
        source,
    };
    let mut writer = BufWriter::new(file);
    encode_jpeg(&mut writer, &rgb, name, quality)?;
    drop(rgb);
    writer.flush().map_err(write_error)?;
    let file = writer
        .into_inner()
        .map_err(|e| write_error(e.into_error()))?;
    file.sync_all().map_err(write_error)
}

/// Encodes `rgb` as a JPEG into `writer`. The encoder writes as it goes,
/// so a full disk usually fails here, as an I/O error: it is reported as
/// `Write` with its kind kept, not as a bad image.
fn encode_jpeg(
    writer: &mut impl Write,
    rgb: &RgbImage,
    name: &str,
    quality: u8,
) -> Result<(), LibraryError> {
    rgb.write_with_encoder(JpegEncoder::new_with_quality(writer, quality))
        .map_err(|e| match e {
            image::ImageError::IoError(source) => LibraryError::Write {
                path: name.to_owned(),
                source,
            },
            source => LibraryError::Image {
                path: name.to_owned(),
                source,
            },
        })
}

/// How an export is written (`ExportOptions`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ExportOptions {
    /// JPEG quality, 1..=100.
    pub quality: u8,
    /// Scaled down to fit this many pixels on its longer side; `None` keeps
    /// the edited size.
    pub max_edge: Option<u32>,
}

impl Default for ExportOptions {
    fn default() -> Self {
        Self {
            quality: JPEG_QUALITY,
            max_edge: None,
        }
    }
}

/// `image` scaled down to fit `side` on its longer side; as it is if it
/// already fits.
///
/// `image` resizes straight alpha as it is, so the hidden colour of a
/// transparent pixel would bleed into its neighbours. A picture with any
/// transparency is resized premultiplied, in floating point, instead.
fn fit(image: RgbaImage, side: u32, filter: FilterType) -> RgbaImage {
    if image.width() <= side && image.height() <= side {
        return image;
    }
    if image.pixels().all(|p| p.0[3] == u8::MAX) {
        return DynamicImage::ImageRgba8(image)
            .resize(side, side, filter)
            .into_rgba8();
    }
    let mut linear = DynamicImage::ImageRgba8(image).into_rgba32f();
    for p in linear.pixels_mut() {
        let a = p.0[3];
        for c in &mut p.0[..3] {
            *c *= a;
        }
    }
    let mut small = DynamicImage::ImageRgba32F(linear)
        .resize(side, side, filter)
        .into_rgba32f();
    for p in small.pixels_mut() {
        let a = p.0[3];
        for c in &mut p.0[..3] {
            *c = if a > 0.0 {
                (*c / a).clamp(0.0, 1.0)
            } else {
                0.0
            };
        }
    }
    DynamicImage::ImageRgba32F(small).into_rgba8()
}

impl Library {
    /// The size of photo `id` as shown (EXIF orientation applied), read
    /// from its header.
    ///
    /// # Errors
    /// `NotFound`, `NotAPhoto`, or `Read` if its header cannot be read.
    pub fn photo_size(&self, id: i64) -> Result<(u32, u32), LibraryError> {
        let path = self.photo_path(id)?;
        crate::oriented_dimensions(Path::new(&path)).ok_or_else(|| LibraryError::Read {
            path,
            source: io::Error::new(io::ErrorKind::InvalidData, "not a decodable image"),
        })
    }

    fn photo_path(&self, id: i64) -> Result<String, LibraryError> {
        let row: Option<(String, String)> = self
            .db
            .query_row("SELECT path, type FROM media WHERE id = ?", [id], |r| {
                Ok((r.get(0)?, r.get(1)?))
            })
            .optional()?;
        let Some((path, kind)) = row else {
            return Err(LibraryError::NotFound(id));
        };
        if Kind::parse(&kind) != Some(Kind::Photo) {
            return Err(LibraryError::NotAPhoto(id));
        }
        Ok(path)
    }

    /// The photo `id` decoded, oriented and put through `edit`'s geometry,
    /// with a developer for its recipe.
    fn edited(&self, id: i64, edit: &Edit) -> Result<(String, RgbaImage, Developer), LibraryError> {
        let path = self.photo_path(id)?;
        let bytes = fs::read(&path).map_err(|source| LibraryError::Read {
            path: path.clone(),
            source,
        })?;
        let image = decode_oriented(&bytes).map_err(|source| LibraryError::Image {
            path: path.clone(),
            source,
        })?;
        let length = u64::try_from(bytes.len()).unwrap_or(u64::MAX);
        let mut developer = Developer::new(&edit.develop, &sha256_hex(&bytes), length)?;
        developer.look = edit.look;
        drop(bytes);
        let image = apply_geometry(image, &edit.geometry)?;
        Ok((path, image, developer))
    }

    /// Photo `id` with `edit` applied, scaled down to fit `max_side`
    /// pixels (at most `TILE_SIDE`) on its longer side, developed in one
    /// `processPreview` call.
    pub fn render_preview(
        &self,
        id: i64,
        edit: &Edit,
        max_side: u32,
    ) -> Result<RgbaImage, LibraryError> {
        if max_side == 0 {
            return Err(EditError::PreviewSize.into());
        }
        let side = max_side.min(TILE_SIDE);
        let (_, image, mut developer) = self.edited(id, edit)?;
        let mut image = fit(image, side, FilterType::Triangle);
        developer.develop(&mut image, TILE_SIDE)?;
        Ok(image)
    }

    /// `render_preview` written to `path` as a JPEG over white, at the
    /// default export quality; its size. The file is written beside `path`
    /// and renamed over it, so a reader sees the old preview or the new one,
    /// never part of one.
    ///
    /// # Errors
    /// As `render_preview`, and `Write` if the file cannot be made.
    pub fn write_preview(
        &self,
        id: i64,
        edit: &Edit,
        max_side: u32,
        path: &Path,
    ) -> Result<(u32, u32), LibraryError> {
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let image = self.render_preview(id, edit, max_side)?;
        let size = image.dimensions();
        let rgb = RgbImage::from_fn(size.0, size.1, |x, y| {
            image::Rgb(over_white(image.get_pixel(x, y).0))
        });
        drop(image);
        // Unique to this process and call, and never an existing file, so
        // two writers to one path cannot share a partial file.
        let mut partial = path.as_os_str().to_owned();
        partial.push(format!(
            ".{}-{}.partial",
            std::process::id(),
            NEXT.fetch_add(1, Ordering::Relaxed)
        ));
        let partial = PathBuf::from(partial);
        let name = path.to_string_lossy().into_owned();
        let write_error = |source| LibraryError::Write {
            path: name.clone(),
            source,
        };
        let file = OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&partial)
            .map_err(write_error)?;
        let written = write_jpeg(file, rgb, &name, JPEG_QUALITY)
            .and_then(|()| fs::rename(&partial, path).map_err(write_error));
        if written.is_err() {
            fs::remove_file(&partial).ok();
        }
        written.map(|()| size)
    }

    /// Applies `edit` to photo `id` at full size and saves the result as
    /// a new JPEG next to it, added to the library; the new item's id. The
    /// original file and its row are left as they were.
    pub fn export_edit(&self, id: i64, edit: &Edit) -> Result<i64, LibraryError> {
        self.export_edit_with(id, edit, ExportOptions::default())
    }

    /// `export_edit` at `options`' quality, scaled down to its
    /// `max_edge` after the geometry and before develop.
    ///
    /// # Errors
    /// `Quality` or `ExportSize` for options out of range; otherwise as
    /// `export_edit`.
    pub fn export_edit_with(
        &self,
        id: i64,
        edit: &Edit,
        options: ExportOptions,
    ) -> Result<i64, LibraryError> {
        if !(1..=100).contains(&options.quality) {
            return Err(EditError::Quality(options.quality).into());
        }
        if options.max_edge == Some(0) {
            return Err(EditError::ExportSize.into());
        }
        let (source, image, mut developer) = self.edited(id, edit)?;
        let image = match options.max_edge {
            Some(side) => fit(image, side, FilterType::Lanczos3),
            None => image,
        };
        let rgb = developer.develop_over_white(image, TILE_SIDE)?;
        let (path, file) = new_file_next_to(Path::new(&source))?;
        let name = path.to_string_lossy().into_owned();
        let saved = write_jpeg(file, rgb, &name, options.quality).and_then(|()| {
            let now = SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX));
            self.add(&Found::new(name.clone(), Kind::Photo, now))?;
            Ok(self
                .db
                .query_row("SELECT id FROM media WHERE path = ?", [&name], |r| r.get(0))?)
        });
        if saved.is_err() {
            // The new file is ours to remove, whether it is partial or
            // just not indexed. If that fails too, the first error is
            // still the one to report.
            fs::remove_file(&path).ok();
        }
        saved
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, reason = "tests")]

    use super::*;

    /// A pixel hashed from its full coordinates, so no two tiles of a test
    /// picture are alike.
    fn pixel(x: u32, y: u32) -> image::Rgba<u8> {
        let mut h = (u64::from(x) << 32 | u64::from(y)).wrapping_add(0x9e37_79b9_7f4a_7c15);
        h = (h ^ (h >> 30)).wrapping_mul(0xbf58_476d_1ce4_e5b9);
        h = (h ^ (h >> 27)).wrapping_mul(0x94d0_49bb_1331_11eb);
        h ^= h >> 31;
        let b = h.to_le_bytes();
        image::Rgba([b[0], b[1], b[2], b[3]])
    }

    fn recipe() -> Develop {
        Develop {
            exposure_ev: 0.7,
            contrast: 1.3,
            rgb_gain: [1.1, 0.9, 1.0],
            temperature_kelvin: Some(4200.0),
            tint: 0.2,
            ..Develop::default()
        }
    }

    fn sha_of(bytes: &[u8]) -> String {
        sha256_hex(bytes)
    }

    /// R7: tiles of 512, stitched, are byte-identical to one
    /// `processPreview` call over the whole image: four equal tiles of a
    /// 1024 × 1024 picture, and 1000 × 700, whose last column and row of
    /// tiles are 488 wide and 188 high.
    #[test]
    fn tiled_develop_matches_one_pass() {
        for (width, height) in [(1024, 1024), (1000, 700)] {
            let source = RgbaImage::from_fn(width, height, pixel);
            let sha = sha_of(source.as_raw());
            let mut developer = Developer::new(&recipe(), &sha, 1).unwrap();
            let mut whole = RgbaImage::from_raw(
                width,
                height,
                developer
                    .process(source.as_raw().clone(), width, height)
                    .unwrap(),
            )
            .unwrap();
            Look::Vivid.apply(&mut whole);
            let whole = whole.into_raw();
            developer.look = Look::Vivid;
            let mut tiled = source.clone();
            developer.develop(&mut tiled, 512).unwrap();
            assert_ne!(&whole, source.as_raw(), "the recipe changed nothing");
            assert!(
                whole == *tiled.as_raw(),
                "{width}x{height}: tiled output differs from one pass"
            );
        }
    }

    /// A 3 × 2 picture with one marked pixel at its top-left corner.
    fn marked() -> RgbaImage {
        let mut image = RgbaImage::from_pixel(3, 2, image::Rgba([0, 0, 0, 255]));
        image.put_pixel(0, 0, image::Rgba([255, 0, 0, 255]));
        image
    }

    fn mark(image: &RgbaImage) -> (u32, u32) {
        image
            .enumerate_pixels()
            .find(|(_, _, p)| p.0[0] == 255)
            .map(|(x, y, _)| (x, y))
            .unwrap()
    }

    #[test]
    fn rotations_and_flips_move_a_known_pixel() {
        for (geometry, size, at) in [
            (Geometry::default(), (3, 2), (0, 0)),
            (
                Geometry {
                    rotation: Rotation::Cw90,
                    ..Geometry::default()
                },
                (2, 3),
                (1, 0),
            ),
            (
                Geometry {
                    rotation: Rotation::Cw180,
                    ..Geometry::default()
                },
                (3, 2),
                (2, 1),
            ),
            (
                Geometry {
                    rotation: Rotation::Cw270,
                    ..Geometry::default()
                },
                (2, 3),
                (0, 2),
            ),
            (
                Geometry {
                    flip_horizontal: true,
                    ..Geometry::default()
                },
                (3, 2),
                (2, 0),
            ),
            (
                Geometry {
                    flip_vertical: true,
                    ..Geometry::default()
                },
                (3, 2),
                (0, 1),
            ),
        ] {
            let out = apply_geometry(marked(), &geometry).unwrap();
            assert_eq!(out.dimensions(), size, "{geometry:?}");
            assert_eq!(mark(&out), at, "{geometry:?}");
        }
    }

    #[test]
    fn a_crop_keeps_its_rectangle() {
        let source = RgbaImage::from_fn(40, 30, pixel);
        let crop = Crop {
            x: 5,
            y: 7,
            width: 20,
            height: 10,
        };
        let geometry = Geometry {
            crop: Some(crop),
            ..Geometry::default()
        };
        let out = apply_geometry(source.clone(), &geometry).unwrap();
        assert_eq!(out.dimensions(), (20, 10));
        assert_eq!(out.get_pixel(0, 0), source.get_pixel(5, 7));
        assert_eq!(out.get_pixel(19, 9), source.get_pixel(24, 16));
    }

    #[test]
    fn a_crop_outside_the_photo_is_refused() {
        for crop in [
            Crop {
                x: 0,
                y: 0,
                width: 0,
                height: 10,
            },
            Crop {
                x: 0,
                y: 0,
                width: 41,
                height: 10,
            },
            Crop {
                x: 30,
                y: 0,
                width: 11,
                height: 10,
            },
            Crop {
                x: 0,
                y: 25,
                width: 10,
                height: 6,
            },
            Crop {
                x: u32::MAX,
                y: 0,
                width: 2,
                height: 1,
            },
        ] {
            let geometry = Geometry {
                crop: Some(crop),
                ..Geometry::default()
            };
            assert!(
                matches!(
                    apply_geometry(RgbaImage::new(40, 30), &geometry),
                    Err(EditError::CropOutOfRange {
                        width: 40,
                        height: 30,
                        ..
                    })
                ),
                "{crop:?} was accepted"
            );
        }
    }

    fn library(dir: &Path) -> Library {
        Library::open(&dir.join("media.db"), dir.join("thumbs"), 64).unwrap()
    }

    fn add(lib: &Library, path: &Path) -> i64 {
        lib.add(&Found::new(path.to_string_lossy(), Kind::Photo, 1))
            .unwrap();
        lib.items(Kind::Photo, None)
            .unwrap()
            .into_iter()
            .find(|i| Path::new(&i.path) == path)
            .unwrap()
            .id
    }

    #[test]
    fn export_adds_a_new_photo_and_leaves_the_original() {
        let dir = tempfile::tempdir().unwrap();
        let pictures = dir.path().join("Pictures");
        fs::create_dir_all(&pictures).unwrap();
        let original = pictures.join("a.png");
        RgbaImage::from_fn(300, 200, pixel).save(&original).unwrap();
        let before = fs::read(&original).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let edit = Edit {
            geometry: Geometry {
                crop: Some(Crop {
                    x: 10,
                    y: 20,
                    width: 120,
                    height: 80,
                }),
                rotation: Rotation::Cw90,
                ..Geometry::default()
            },
            develop: recipe(),
            look: Look::None,
        };
        let new = lib.export_edit(id, &edit).unwrap();
        assert_ne!(new, id);
        assert_eq!(fs::read(&original).unwrap(), before, "the original changed");
        let items = lib.items(Kind::Photo, None).unwrap();
        assert_eq!(items.len(), 2);
        let made = items.iter().find(|i| i.id == new).unwrap();
        assert_eq!(Path::new(&made.path), pictures.join("a (edited).jpg"));
        assert_eq!((made.width, made.height), (80, 120));
        assert_eq!(image::image_dimensions(&made.path).unwrap(), (80, 120));
        let again = lib.export_edit(id, &edit).unwrap();
        let path = |id| {
            lib.items(Kind::Photo, None)
                .unwrap()
                .into_iter()
                .find(|i| i.id == id)
                .unwrap()
                .path
        };
        assert_eq!(Path::new(&path(again)), pictures.join("a (edited 2).jpg"));
    }

    /// A fully transparent PNG exports as white, not as the RGB hidden
    /// under its alpha.
    #[test]
    fn transparent_pixels_export_white() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("clear.png");
        RgbaImage::from_pixel(32, 32, image::Rgba([0, 0, 0, 0]))
            .save(&original)
            .unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let new = lib.export_edit(id, &Edit::default()).unwrap();
        let made = lib
            .items(Kind::Photo, None)
            .unwrap()
            .into_iter()
            .find(|i| i.id == new)
            .unwrap();
        let out = image::open(&made.path).unwrap().into_rgb8();
        assert!(
            out.pixels().all(|p| p.0.iter().all(|&c| c >= 250)),
            "a transparent pixel did not come out white: {:?}",
            out.get_pixel(16, 16)
        );
    }

    /// If the new file cannot be indexed, it is removed.
    #[test]
    fn an_export_that_cannot_be_indexed_leaves_no_file() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("a.png");
        RgbaImage::from_fn(40, 30, pixel).save(&original).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        lib.db
            .execute_batch(
                "CREATE TRIGGER refuse BEFORE INSERT ON media BEGIN SELECT RAISE(ABORT, 'refused'); END;",
            )
            .unwrap();
        assert!(matches!(
            lib.export_edit(id, &Edit::default()),
            Err(LibraryError::Db(_))
        ));
        assert!(!dir.path().join("a (edited).jpg").exists());
    }

    #[test]
    fn an_out_of_range_crop_exports_nothing() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("a.png");
        RgbaImage::from_fn(40, 30, pixel).save(&original).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let edit = Edit {
            geometry: Geometry {
                crop: Some(Crop {
                    x: 0,
                    y: 0,
                    width: 41,
                    height: 30,
                }),
                ..Geometry::default()
            },
            ..Edit::default()
        };
        assert!(matches!(
            lib.export_edit(id, &edit),
            Err(LibraryError::Edit(EditError::CropOutOfRange { .. }))
        ));
        assert_eq!(lib.count(Kind::Photo).unwrap(), 1);
        assert!(!dir.path().join("a (edited).jpg").exists());
    }

    /// A JPEG stored 120 × 80 with EXIF orientation 6 shows as 80 × 120;
    /// crops are in the shown pixels, so an 80 × 100 crop fits.
    #[test]
    fn a_crop_is_in_the_photos_shown_pixels() {
        let dir = tempfile::tempdir().unwrap();
        let mut jpeg = Vec::new();
        DynamicImage::ImageRgb8(image::RgbImage::new(120, 80))
            .write_to(&mut Cursor::new(&mut jpeg), image::ImageFormat::Jpeg)
            .unwrap();
        let exif: &[u8] = &[
            0xff, 0xe1, 0x00, 0x22, b'E', b'x', b'i', b'f', 0, 0, b'M', b'M', 0, 0x2a, 0, 0, 0, 8,
            0, 1, 0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0,
        ];
        jpeg.splice(2..2, exif.iter().copied());
        let path = dir.path().join("portrait.jpg");
        fs::write(&path, &jpeg).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &path);
        let edit = Edit {
            geometry: Geometry {
                crop: Some(Crop {
                    x: 0,
                    y: 0,
                    width: 80,
                    height: 100,
                }),
                ..Geometry::default()
            },
            ..Edit::default()
        };
        assert_eq!(
            lib.render_preview(id, &edit, 1024).unwrap().dimensions(),
            (80, 100)
        );
    }

    #[test]
    fn a_preview_fits_its_size() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("wide.png");
        RgbaImage::from_fn(2000, 500, pixel)
            .save(&original)
            .unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let edit = Edit {
            develop: recipe(),
            ..Edit::default()
        };
        assert_eq!(
            lib.render_preview(id, &edit, 400).unwrap().dimensions(),
            (400, 100)
        );
        assert_eq!(
            lib.render_preview(id, &edit, 9000).unwrap().dimensions(),
            (1024, 256)
        );
        assert!(matches!(
            lib.render_preview(id, &edit, 0),
            Err(LibraryError::Edit(EditError::PreviewSize))
        ));
    }

    #[test]
    fn the_neutral_recipe_is_no_edit() {
        assert_eq!(Recipe::default().to_edit(40, 30).unwrap(), Edit::default());
    }

    #[test]
    fn a_recipe_maps_field_by_field() {
        let recipe = Recipe {
            rotation_quarter_turns: 1,
            flipped: true,
            crop: Some(CropRect {
                x: 0.25,
                y: 0.5,
                width: 0.5,
                height: 0.5,
            }),
            exposure: 0.5,
            contrast: -1.0,
            warmth: 1.0,
            filter: Filter::Vivid,
        };
        let edit = recipe.to_edit(400, 200).unwrap();
        assert_eq!(
            edit.geometry,
            Geometry {
                crop: Some(Crop {
                    x: 100,
                    y: 100,
                    width: 200,
                    height: 100,
                }),
                rotation: Rotation::Cw90,
                flip_horizontal: true,
                flip_vertical: false,
            }
        );
        assert_eq!(
            (
                edit.develop.exposure_ev,
                edit.develop.contrast,
                edit.develop.temperature_kelvin,
                edit.look
            ),
            (1.0, 0.5, Some(13_000.0), Look::Vivid)
        );
        let kelvin = |warmth, filter| {
            Recipe {
                warmth,
                filter,
                ..Recipe::default()
            }
            .to_edit(1, 1)
            .unwrap()
            .develop
            .temperature_kelvin
        };
        assert_eq!(kelvin(0.9, Filter::Warm), Some(13_000.0), "clamped at 1");
        assert_eq!(
            kelvin(0.0, Filter::Cool),
            Some(NEUTRAL_KELVIN * (-FILTER_WARMTH).exp2())
        );
        assert_eq!(kelvin(-FILTER_WARMTH, Filter::Warm), None, "they cancel");
        // 0.1 + 0.9 is a little over 1 in f64.
        let edge = CropRect {
            x: 0.1,
            y: 0.0,
            width: 0.9,
            height: 1.0,
        };
        assert_eq!(
            edge.to_pixels(10, 10).unwrap(),
            Crop {
                x: 1,
                y: 0,
                width: 9,
                height: 10
            }
        );
    }

    #[test]
    fn a_recipe_out_of_range_is_refused() {
        let crop = |x, width| Recipe {
            crop: Some(CropRect {
                x,
                y: 0.0,
                width,
                height: 1.0,
            }),
            ..Recipe::default()
        };
        let bad = [
            Recipe {
                rotation_quarter_turns: 4,
                ..Recipe::default()
            },
            Recipe {
                exposure: 1.5,
                ..Recipe::default()
            },
            Recipe {
                contrast: f64::NAN,
                ..Recipe::default()
            },
            Recipe {
                warmth: -2.0,
                ..Recipe::default()
            },
            crop(0.6, 0.5),
            crop(0.2, 0.0),
            crop(-0.1, 0.5),
            crop(0.0, f64::INFINITY),
        ];
        for recipe in bad {
            assert!(
                matches!(recipe.to_edit(100, 100), Err(EditError::Recipe(_))),
                "{recipe:?}"
            );
        }
        assert!(matches!(
            crop(0.5, 0.001).to_edit(100, 100),
            Err(EditError::CropOutOfRange { .. })
        ));
    }

    /// Rendered through photo-engine: warmth +1 makes a grey photo redder
    /// than blue and -1 the reverse; mono leaves no colour and vivid more.
    #[test]
    fn warmth_and_the_filters_change_the_pixels() {
        let dir = tempfile::tempdir().unwrap();
        let grey = dir.path().join("grey.png");
        RgbaImage::from_pixel(8, 8, image::Rgba([128, 128, 128, 255]))
            .save(&grey)
            .unwrap();
        let tan = dir.path().join("tan.png");
        RgbaImage::from_pixel(8, 8, image::Rgba([200, 120, 60, 255]))
            .save(&tan)
            .unwrap();
        let lib = library(dir.path());
        let (grey, tan) = (add(&lib, &grey), add(&lib, &tan));
        let render = |id, warmth, filter| {
            let edit = Recipe {
                warmth,
                filter,
                ..Recipe::default()
            }
            .to_edit(8, 8)
            .unwrap();
            lib.render_preview(id, &edit, 8).unwrap().get_pixel(4, 4).0
        };
        let [r, _, b, _] = render(grey, 1.0, Filter::None);
        assert!(r > b, "warmth 1 gave {r} red, {b} blue");
        let [r, _, b, _] = render(grey, -1.0, Filter::None);
        assert!(b > r, "warmth -1 gave {r} red, {b} blue");
        let [r, g, b, _] = render(tan, 0.0, Filter::Mono);
        assert!(r == g && g == b, "mono left colour: {r} {g} {b}");
        let spread = |p: [u8; 4]| p[0] - p[2];
        let plain = render(tan, 0.0, Filter::None);
        assert_eq!(plain, [200, 120, 60, 255], "neutral changed the photo");
        assert!(spread(render(tan, 0.0, Filter::Vivid)) > spread(plain));
    }

    /// The recipe's order: crop the photo as shown, turn, then mirror. A
    /// mark at (2, 1) of 4 × 2 is at (1, 1) of the 3 × 2 crop, (0, 1) of
    /// the 2 × 3 turn, and (1, 1) once mirrored; mirroring before the turn
    /// would leave it at (0, 1).
    #[test]
    fn a_recipe_crops_then_turns_then_mirrors() {
        let mut image = RgbaImage::from_pixel(4, 2, image::Rgba([0, 0, 0, 255]));
        image.put_pixel(2, 1, image::Rgba([255, 0, 0, 255]));
        let edit = Recipe {
            rotation_quarter_turns: 1,
            flipped: true,
            crop: Some(CropRect {
                x: 0.25,
                y: 0.0,
                width: 0.75,
                height: 1.0,
            }),
            ..Recipe::default()
        }
        .to_edit(4, 2)
        .unwrap();
        let out = apply_geometry(image, &edit.geometry).unwrap();
        assert_eq!((out.dimensions(), mark(&out)), ((2, 3), (1, 1)));
    }

    /// Export options: the quality reaches the encoder, `max_edge` fits
    /// the export, and values out of range export nothing.
    #[test]
    fn export_options_set_quality_and_size() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("a.png");
        RgbaImage::from_fn(300, 200, pixel).save(&original).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let export = |quality, max_edge| {
            lib.export_edit_with(id, &Edit::default(), ExportOptions { quality, max_edge })
        };
        let size = |new: i64| {
            let path = lib.item(new).unwrap().unwrap().path;
            (
                image::image_dimensions(&path).unwrap(),
                fs::metadata(&path).unwrap().len(),
            )
        };
        let (small, low) = size(export(10, Some(60)).unwrap());
        let (full, high) = size(export(100, None).unwrap());
        assert_eq!((small, full), ((60, 40), (300, 200)));
        let (_, same_size_low) = size(export(10, None).unwrap());
        assert!(same_size_low < high && low < high);
        assert!(matches!(
            export(0, None),
            Err(LibraryError::Edit(EditError::Quality(0)))
        ));
        assert!(matches!(
            export(101, None),
            Err(LibraryError::Edit(EditError::Quality(101)))
        ));
        assert!(matches!(
            export(90, Some(0)),
            Err(LibraryError::Edit(EditError::ExportSize))
        ));
        assert_eq!(lib.count(Kind::Photo).unwrap(), 4);
        assert_eq!(lib.photo_size(id).unwrap(), (300, 200));
        assert!(matches!(
            lib.photo_size(id + 100),
            Err(LibraryError::NotFound(_))
        ));
    }

    /// A full disk while encoding is a `Write` error with the I/O kind
    /// kept, so the C ABI reports it as `r1/storage-full`.
    #[test]
    fn a_full_disk_is_a_write_error() {
        /// A disk with no room: every write fails as ENOSPC does.
        struct Full;
        impl Write for Full {
            fn write(&mut self, _: &[u8]) -> io::Result<usize> {
                Err(io::ErrorKind::StorageFull.into())
            }
            fn flush(&mut self) -> io::Result<()> {
                Ok(())
            }
        }
        let rgb = RgbImage::from_fn(64, 64, |x, y| {
            let p = pixel(x, y).0;
            image::Rgb([p[0], p[1], p[2]])
        });
        let result = encode_jpeg(&mut Full, &rgb, "full.jpg", 90);
        assert!(
            matches!(&result, Err(LibraryError::Write { source, .. })
                if source.kind() == io::ErrorKind::StorageFull),
            "{result:?}"
        );
    }

    /// Writing a preview leaves no partial file behind, keeps an unrelated
    /// file named like the old fixed partial, and reports a missing folder.
    #[test]
    fn a_preview_file_leaves_nothing_behind() {
        let dir = tempfile::tempdir().unwrap();
        let original = dir.path().join("a.png");
        RgbaImage::from_fn(40, 30, pixel).save(&original).unwrap();
        let lib = library(dir.path());
        let id = add(&lib, &original);
        let out = dir.path().join("p.jpg");
        fs::write(dir.path().join("p.jpg.partial"), b"keep").unwrap();
        assert_eq!(
            lib.write_preview(id, &Edit::default(), 20, &out).unwrap(),
            (20, 15)
        );
        let mut names: Vec<_> = fs::read_dir(dir.path())
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .filter(|n| n.starts_with("p.jpg"))
            .collect();
        names.sort();
        assert_eq!(names, ["p.jpg", "p.jpg.partial"]);
        assert_eq!(fs::read(dir.path().join("p.jpg.partial")).unwrap(), b"keep");
        assert!(matches!(
            lib.write_preview(id, &Edit::default(), 20, &dir.path().join("no/p.jpg")),
            Err(LibraryError::Write { .. })
        ));
    }

    /// Scaling down a picture with transparency does not darken the
    /// edges: transparent black next to opaque white averages to white at
    /// half alpha, not to grey.
    #[test]
    fn fitting_keeps_transparent_edges_clean() {
        let image = RgbaImage::from_fn(4, 4, |x, _| {
            if x < 2 {
                image::Rgba([255, 255, 255, 255])
            } else {
                image::Rgba([0, 0, 0, 0])
            }
        });
        let small = fit(image, 1, FilterType::Triangle);
        let [r, g, b, a] = small.get_pixel(0, 0).0;
        assert!((120..=135).contains(&a), "alpha {a}");
        assert!(
            r >= 250 && g >= 250 && b >= 250,
            "edge darkened: {r} {g} {b}"
        );
        let opaque = RgbaImage::from_pixel(4, 4, image::Rgba([10, 20, 30, 255]));
        assert_eq!(
            fit(opaque, 2, FilterType::Triangle).get_pixel(1, 1).0,
            [10, 20, 30, 255]
        );
    }
}
