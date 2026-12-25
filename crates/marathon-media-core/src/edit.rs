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

use std::fs::{self, File, OpenOptions};
use std::io::{self, BufWriter, Cursor};
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

use ignition_core::{Command, Engine, EngineError};
use image::codecs::jpeg::JpegEncoder;
use image::imageops::{self, FilterType};
use image::metadata::Orientation;
use image::{DynamicImage, GenericImage, GenericImageView, ImageDecoder, ImageReader, RgbaImage};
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

/// An edit: geometry, then photo-engine's develop recipe.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Edit {
    pub geometry: Geometry,
    pub develop: Develop,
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
    /// photo-engine refused the recipe or the pixels.
    #[error("photo-engine: {0}")]
    Engine(#[from] EngineError),
}

/// Crops, rotates and flips `image`.
pub fn apply_geometry(image: RgbaImage, geometry: &Geometry) -> Result<RgbaImage, EditError> {
    let image = match geometry.crop {
        None => image,
        Some(crop) if crop.fits(image.width(), image.height()) => {
            imageops::crop_imm(&image, crop.x, crop.y, crop.width, crop.height).to_image()
        }
        Some(crop) => {
            return Err(EditError::CropOutOfRange {
                crop,
                width: image.width(),
                height: image.height(),
            })
        }
    };
    let mut image = match geometry.rotation {
        Rotation::None => image,
        Rotation::Cw90 => imageops::rotate90(&image),
        Rotation::Cw180 => imageops::rotate180(&image),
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

/// A photo-engine catalog holding one original, whose version carries the
/// recipe; `processPreview` runs against that version.
pub(crate) struct Developer {
    engine: PhotoEngine,
    original_id: String,
    version_id: String,
    sha256: String,
    develop: Develop,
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

    /// Develops `image` in place, `tile` × `tile` pixels per call (the last
    /// row and column of tiles may be smaller).
    pub(crate) fn develop(&mut self, image: &mut RgbaImage, tile: u32) -> Result<(), EditError> {
        let (width, height) = image.dimensions();
        let mut y = 0;
        while y < height {
            let rows = tile.min(height - y);
            let mut x = 0;
            while x < width {
                let columns = tile.min(width - x);
                let part = image.view(x, y, columns, rows).to_image().into_raw();
                let done =
                    RgbaImage::from_raw(columns, rows, self.process(part, columns, rows)?)
                        .ok_or_else(|| EngineError::internal("processPreview changed the size"))?;
                image
                    .copy_from(&done, x, y)
                    .map_err(|e| EngineError::internal(e.to_string()))?;
                x += columns;
            }
            y += rows;
        }
        Ok(())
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

impl Library {
    /// The photo `id` decoded, oriented and put through `edit`'s geometry,
    /// with a developer for its recipe.
    fn edited(&self, id: i64, edit: &Edit) -> Result<(String, RgbaImage, Developer), LibraryError> {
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
        let bytes = fs::read(&path).map_err(|source| LibraryError::Read {
            path: path.clone(),
            source,
        })?;
        let image = decode_oriented(&bytes).map_err(|source| LibraryError::Image {
            path: path.clone(),
            source,
        })?;
        let image = apply_geometry(image, &edit.geometry)?;
        let length = u64::try_from(bytes.len()).unwrap_or(u64::MAX);
        let developer = Developer::new(&edit.develop, &sha256_hex(&bytes), length)?;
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
        let mut image = if image.width() > side || image.height() > side {
            DynamicImage::ImageRgba8(image)
                .resize(side, side, FilterType::Triangle)
                .into_rgba8()
        } else {
            image
        };
        developer.develop(&mut image, TILE_SIDE)?;
        Ok(image)
    }

    /// Applies `edit` to photo `id` at full size and saves the result as
    /// a new JPEG next to it, added to the library; the new item's id. The
    /// original file and its row are left as they were.
    pub fn export_edit(&self, id: i64, edit: &Edit) -> Result<i64, LibraryError> {
        let (source, mut image, mut developer) = self.edited(id, edit)?;
        developer.develop(&mut image, TILE_SIDE)?;
        let (path, file) = new_file_next_to(Path::new(&source))?;
        let name = path.to_string_lossy().into_owned();
        let encoded = DynamicImage::ImageRgba8(image)
            .to_rgb8()
            .write_with_encoder(JpegEncoder::new_with_quality(
                BufWriter::new(file),
                JPEG_QUALITY,
            ));
        if let Err(source) = encoded {
            // The partial file is ours to remove. If that fails too, the
            // encoder's error is still the one to report.
            fs::remove_file(&path).ok();
            return Err(LibraryError::Image { path: name, source });
        }
        let now = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX));
        self.add(&Found::new(name.clone(), Kind::Photo, now))?;
        Ok(self
            .db
            .query_row("SELECT id FROM media WHERE path = ?", [&name], |r| r.get(0))?)
    }
}

#[cfg(test)]
mod tests {
    #![allow(clippy::unwrap_used, reason = "tests")]

    use super::*;

    fn pixel(x: u32, y: u32) -> image::Rgba<u8> {
        let (x, y) = (x.to_le_bytes()[0], y.to_le_bytes()[0]);
        image::Rgba([
            x ^ y,
            x.wrapping_mul(3).wrapping_add(y),
            y.wrapping_mul(7) ^ x.rotate_left(3),
            x.wrapping_add(y.wrapping_mul(5)),
        ])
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

    /// R7: four 512 × 512 tiles, stitched, are byte-identical to one
    /// `processPreview` call over the whole 1024 × 1024 image.
    #[test]
    fn tiled_develop_matches_one_pass() {
        let source = RgbaImage::from_fn(1024, 1024, pixel);
        let sha = sha_of(source.as_raw());
        let mut developer = Developer::new(&recipe(), &sha, 1).unwrap();
        let whole = developer
            .process(source.as_raw().clone(), 1024, 1024)
            .unwrap();
        let mut tiled = source.clone();
        developer.develop(&mut tiled, 512).unwrap();
        assert_ne!(&whole, source.as_raw(), "the recipe changed nothing");
        assert!(
            whole == *tiled.as_raw(),
            "tiled output differs from one pass"
        );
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
}
