#include "VideoItem.h"
#include <QFontMetricsF>
#include <QPainter>
#include <QVideoFrame>

namespace sailtube {
    VideoItem::VideoItem(QQuickItem *parent)
        : QQuickPaintedItem(parent) {
        setOpaquePainting(true);
        progressTimer.setSingleShot(true);
        progressTimer.setInterval(1500);
        connect(&progressTimer, &QTimer::timeout, this, [this] {
            progress = -1;
            update();
        });
        connect(&videoSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            // The player sends an invalid frame between sources. The last
            // picture stays until the next one, so a change does not flash black.
            if (!frame.isValid() || !isVisible())
                return;
            image = frame.toImage();
            ++frameCount;
            update();
        });
    }

    void VideoItem::setTurn(int degrees) {
        if (turn == degrees)
            return;
        turn = degrees;
        update();
    }

    void VideoItem::setCaption(const QString &text) {
        if (caption == text)
            return;
        caption = text;
        update();
    }

    void VideoItem::flashProgress(qreal fraction) {
        progress = qBound(0.0, fraction, 1.0);
        progressTimer.start();
        update();
    }

    void VideoItem::clear() {
        image = {};
        caption.clear();
        progress = -1;
        update();
    }

    void VideoItem::paint(QPainter *painter) {
        QRectF area = boundingRect();
        painter->fillRect(area, Qt::black);
        if (turn == 90) {
            painter->translate(area.width(), 0);
            painter->rotate(90);
            area = QRectF(0, 0, area.height(), area.width());
        }
        if (!image.isNull()) {
            const QSizeF size = QSizeF(image.size()).scaled(area.size(), Qt::KeepAspectRatio);
            const QRectF target(
                QPointF((area.width() - size.width()) / 2, (area.height() - size.height()) / 2),
                size);
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawImage(target, image);
        }
        if (!caption.isEmpty()) {
            QFont font = painter->font();
            font.setPixelSize(qMax(16, qRound(area.height() * 0.07)));
            font.setWeight(QFont::DemiBold);
            painter->setFont(font);
            constexpr int flags  = Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWordWrap;
            const qreal   margin = font.pixelSize() * 0.5;
            const QRectF  room   = area.adjusted(margin * 2, margin, -margin * 2, -margin * 2);
            const QRectF  text   = QFontMetricsF(font).boundingRect(room, flags, caption);
            painter->fillRect(text.adjusted(-margin, -margin / 2, margin, margin / 2),
                              QColor(0, 0, 0, 190));
            painter->setPen(Qt::white);
            painter->drawText(room, flags, caption);
        }
        if (progress >= 0) {
            const QRectF rail(area.left(), area.bottom() - 6, area.width(), 6);
            painter->fillRect(rail, QColor(255, 255, 255, 90));
            painter->fillRect(QRectF(rail.topLeft(), QSizeF(rail.width() * progress, 6)),
                              Qt::white);
        }
    }
}
