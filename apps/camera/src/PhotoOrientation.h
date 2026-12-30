#pragma once

#include <QImage>
#include <QTransform>

// Turn upright first; the viewfinder mirrors the resulting screen image.
inline QImage orientPhoto(const QImage &image, int rotation, bool mirrored) {
    const QImage upright = rotation ? image.transformed(QTransform().rotate(rotation)) : image;
    return mirrored ? upright.transformed(QTransform().scale(-1, 1)) : upright;
}
