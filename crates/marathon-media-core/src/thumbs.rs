//! Photo thumbnails and dimensions, with EXIF orientation applied.

use std::fs;
use std::path::{Path, PathBuf};

use image::imageops::FilterType;
use image::metadata::Orientation;
use image::{DynamicImage, ImageDecoder, ImageReader};

/// Whether `image`, as built here, can decode `path`'s format. HEIC and
/// HEIF cannot be: `image` has no decoder for them.
pub fn decodable(path: &Path) -> bool {
    image::ImageFormat::from_path(path).is_ok_and(|f| f.reading_enabled())
}

/// Where `source`'s thumbnail is kept: by a hash of its path.
pub fn thumb_path(source: &str, dir: &Path, size: u32, ext: &str) -> PathBuf {
    let hash = source.bytes().fold(0xcbf2_9ce4_8422_2325_u64, |h, b| {
        (h ^ u64::from(b)).wrapping_mul(0x0100_0000_01b3)
    });
    dir.join(format!("{hash:016x}_thumb_v3_{size}.{ext}"))
}

/// Whether a file in the thumbnail folder is one of ours, by name.
pub(crate) fn is_thumb_name(name: &str) -> bool {
    name.contains("_thumb_v")
}

fn decoder(path: &Path) -> Option<impl ImageDecoder> {
    ImageReader::open(path)
        .ok()?
        .with_guessed_format()
        .ok()?
        .into_decoder()
        .ok()
}

/// `path`'s width and height as shown, after its EXIF orientation: a
/// portrait photo stored sideways reports portrait dimensions, matching
/// its thumbnail. An unreadable orientation counts as none, as in
/// `thumbnail()`.
pub fn oriented_dimensions(path: &Path) -> Option<(u32, u32)> {
    use Orientation::{Rotate270, Rotate270FlipH, Rotate90, Rotate90FlipH};
    let mut decoder = decoder(path)?;
    let (width, height) = decoder.dimensions();
    let turned = matches!(
        decoder.orientation(),
        Ok(Rotate90 | Rotate270 | Rotate90FlipH | Rotate270FlipH)
    );
    Some(if turned {
        (height, width)
    } else {
        (width, height)
    })
}

/// A picture scaled to fit `size`, as PNG for PNGs and screenshots, else
/// JPEG; `None` if it cannot be decoded or written.
pub fn thumbnail(source: &str, dir: &Path, size: u32) -> Option<String> {
    let path = Path::new(source);
    let png = path
        .extension()
        .is_some_and(|e| e.eq_ignore_ascii_case("png"))
        || source.to_lowercase().contains("/screenshots/")
        || path
            .file_stem()
            .is_some_and(|s| s.to_string_lossy().to_lowercase().contains("screenshot"));
    let thumb = thumb_path(source, dir, size, if png { "png" } else { "jpg" });
    if thumb.exists() {
        return Some(thumb.to_string_lossy().into_owned());
    }
    let mut decoder = decoder(path)?;
    let orientation = decoder.orientation().unwrap_or(Orientation::NoTransforms);
    let mut image = DynamicImage::from_decoder(decoder).ok()?;
    image.apply_orientation(orientation);
    let image = image.resize(size, size, FilterType::Triangle);
    fs::create_dir_all(dir).ok()?;
    let saved = if png {
        image.save_with_format(&thumb, image::ImageFormat::Png)
    } else {
        let mut file = fs::File::create(&thumb).ok()?;
        DynamicImage::ImageRgb8(image.to_rgb8()).write_with_encoder(
            image::codecs::jpeg::JpegEncoder::new_with_quality(&mut file, 92),
        )
    };
    saved.ok().map(|()| thumb.to_string_lossy().into_owned())
}
