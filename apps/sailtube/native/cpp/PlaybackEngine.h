#pragma once
#include "PcmRoute.h"
#include "VideoItem.h"
#include <QMediaPlayer>
#include <QPointer>
#include <functional>
#include <memory>

class QAudioOutput;

namespace sailtube {
    /** One coalesced observation, in the words of SailTubePlaybackSession.nitro.ts. */
    struct Snapshot {
        QString mediaId;
        QString phase      = QStringLiteral("idle");
        qint64  positionMs = 0;
        qint64  durationMs = 0;
        qint64  bufferedMs = 0;
        QString errorCode;
    };

    /** The one player, its picture and its sound. GUI thread only; decoding runs on Qt's own threads. */
    class PlaybackEngine final : public QObject {
      public:
        /** Receives a `CODE: reason`, or an empty string on success. */
        using Done = std::function<void(const QString &)>;

        struct Options {
            /** Sends sound here instead of to a Qt audio device. Must outlive the engine. */
            PcmPort *port = nullptr;
            /** Accepts http and file URLs. For tests. */
            bool allowInsecure = false;
            int  loadTimeoutMs = 20000;
        };
        /** `scene` is where the picture is drawn, behind the app's views. */
        PlaybackEngine(QQuickItem *scene, Options options);
        ~PlaybackEngine() override;

        void load(const QString &mediaId, const QUrl &url, int maxHeight, qint64 startMs,
                  Done done);
        /** Each returns an empty string, or a `CODE: reason`. */
        QString play();
        QString pause();
        QString seekTo(qint64 positionMs);
        void    setRate(qreal rate);
        void    setSurface(const QRectF &frame, int turn);
        void    setCaption(const QString &text);
        /** An app nobody can see pauses. Coming back does not resume by itself. */
        void     setForeground(bool foreground);

        Snapshot snapshot() const;
        /** Moving pictures are on screen, so the panel must keep drawing and stay awake. */
        bool             showing() const;
        const VideoItem *picture() const {
            return video;
        }

        // Plain callbacks, so the framework's compiler flags build this without moc.
        std::function<void(const Snapshot &)> onSnapshot;
        std::function<void()>                 onShowing;

      private:
        enum class Load {
            None,
            Opening,
            Ready,
            Failed
        };
        void                      onStatus(QMediaPlayer::MediaStatus status);
        void                      finishLoad();
        void                      fail(const QString &code, const QString &reason);
        void                      settle(const QString &error);
        void                      chooseTrack();
        void                      publish();
        void                      refresh();

        const Options             options;
        QPointer<VideoItem>       video;
        std::unique_ptr<PcmRoute> route;
        QMediaPlayer              player;
        QTimer                    tick, deadline, pending;
        QString                   mediaId, errorCode;
        Done                      done;
        Load                      state      = Load::None;
        int                       maxHeight  = 0;
        qint64                    startMs    = 0;
        bool                      wasShowing = false, foreground = true;
    };
}
