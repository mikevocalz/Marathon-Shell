#pragma once
#include <QImage>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVideoSink>

namespace sailtube {
    /**
     * Draws decoded frames with QPainter. The R1 shell renders with the Qt
     * Quick software backend, where QML's VideoOutput, which needs a GPU
     * texture, draws nothing.
     */
    class VideoItem final : public QQuickPaintedItem {
      public:
        explicit VideoItem(QQuickItem *parent = nullptr);
        QVideoSink *sink() {
            return &videoSink;
        }
        /** 90 turns a landscape picture to fill a portrait item. */
        void setTurn(int degrees);
        void setCaption(const QString &text);
        /** Shows a thin progress line for a moment, so a seek is visible without the app's controls. */
        void flashProgress(qreal fraction);
        void clear();
        /** Counts frames handed to the scene, for tests and measurements. */
        int frames() const {
            return frameCount;
        }
        void paint(QPainter *painter) override;

      private:
        QVideoSink videoSink;
        QImage     image;
        QString    caption;
        QTimer     progressTimer;
        qreal      progress   = -1;
        int        turn       = 0;
        int        frameCount = 0;
    };
}
