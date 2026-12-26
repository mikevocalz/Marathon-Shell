#include "PlaybackEngine.h"
#include <QAudioOutput>
#include <QMediaMetaData>
#include <utility>

namespace sailtube {
    PlaybackEngine::PlaybackEngine(QQuickItem *scene, Options settings)
        : options(settings)
        , video(new VideoItem(scene)) {
        video->setVisible(false);
        player.setVideoSink(video->sink());
        if (options.port) {
            route = std::make_unique<PcmRoute>(*options.port, nullptr);
            player.setAudioBufferOutput(route->output());
        } else {
            player.setAudioOutput(new QAudioOutput(this));
        }
        connect(&player, &QMediaPlayer::mediaStatusChanged, this, &PlaybackEngine::onStatus);
        connect(&player, &QMediaPlayer::playbackStateChanged, this, &PlaybackEngine::refresh);
        connect(&player, &QMediaPlayer::durationChanged, this, &PlaybackEngine::publish);
        connect(&player, &QMediaPlayer::errorOccurred, this,
                [this](QMediaPlayer::Error error, const QString &reason) {
                    if (state == Load::None || state == Load::Failed)
                        return;
                    switch (error) {
                        case QMediaPlayer::NoError: return;
                        case QMediaPlayer::FormatError:
                            fail(QStringLiteral("unsupported-format"), reason);
                            return;
                        case QMediaPlayer::AccessDeniedError:
                            fail(QStringLiteral("auth-required"), reason);
                            return;
                        case QMediaPlayer::NetworkError:
                            fail(QStringLiteral("network-unavailable"), reason);
                            return;
                        case QMediaPlayer::ResourceError:
                            // FFmpeg reports an unreachable server and an
                            // unreadable file alike. Before anything opened,
                            // the stream could not be had.
                            fail(state == Load::Opening ? QStringLiteral("unavailable-content") :
                                                          QStringLiteral("decoder-failure"),
                                 reason);
                            return;
                    }
                });
        // The position reaches JavaScript four times a second, and other
        // changes at most once per event loop turn.
        tick.setInterval(250);
        connect(&tick, &QTimer::timeout, this, &PlaybackEngine::publish);
        pending.setSingleShot(true);
        connect(&pending, &QTimer::timeout, this, [this] {
            if (onSnapshot)
                onSnapshot(snapshot());
        });
        deadline.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, this, [this] {
            fail(QStringLiteral("timeout"), QStringLiteral("the stream did not open in time"));
        });
    }

    PlaybackEngine::~PlaybackEngine() {
        done = {};
        player.disconnect(this);
        player.stop();
        player.setVideoSink(nullptr);
        player.setAudioBufferOutput(nullptr);
        if (route)
            route->setActive(false);
        delete video;
    }

    void PlaybackEngine::load(const QString &id, const QUrl &url, int height, qint64 start,
                              Done callback) {
        settle(QStringLiteral("SESSION_REPLACED: another video was opened"));
        mediaId   = id;
        maxHeight = height;
        startMs   = qMax<qint64>(0, start);
        done      = std::move(callback);
        errorCode.clear();
        state = Load::Opening;
        player.stop();
        if (video)
            video->setCaption({});
        if (!url.isValid() || !(options.allowInsecure || url.scheme() == QLatin1String("https"))) {
            fail(QStringLiteral("invalid-media-id"),
                 QStringLiteral("only https media can be played"));
            return;
        }
        deadline.start(options.loadTimeoutMs);
        // The same address after a failure must be opened again.
        player.setSource({});
        player.setSource(url);
        refresh();
    }

    void PlaybackEngine::onStatus(QMediaPlayer::MediaStatus status) {
        if (state == Load::Opening &&
            (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia))
            finishLoad();
        else if (state == Load::Opening && status == QMediaPlayer::InvalidMedia)
            fail(QStringLiteral("unavailable-content"), player.errorString());
        else
            refresh();
    }

    void PlaybackEngine::finishLoad() {
        deadline.stop();
        state = Load::Ready;
        chooseTrack();
        if (startMs > 0)
            player.setPosition(startMs);
        // Paused and not stopped, so the first picture is on screen.
        player.pause();
        refresh();
        settle({});
    }

    void PlaybackEngine::chooseTrack() {
        const auto tracks = player.videoTracks();
        int        best = -1, bestHeight = 0;
        for (int i = 0; i < tracks.size(); ++i) {
            const int height = tracks[i].value(QMediaMetaData::Resolution).toSize().height();
            if (height <= 0)
                continue;
            const bool fits = height <= maxHeight, bestFits = bestHeight <= maxHeight;
            // The tallest that fits, and the shortest when none does.
            if (best < 0 || (fits && (!bestFits || height > bestHeight)) ||
                (!fits && !bestFits && height < bestHeight)) {
                best       = i;
                bestHeight = height;
            }
        }
        if (best >= 0 && best != player.activeVideoTrack())
            player.setActiveVideoTrack(best);
    }

    void PlaybackEngine::fail(const QString &code, const QString &reason) {
        deadline.stop();
        state     = Load::Failed;
        errorCode = code;
        player.stop();
        refresh();
        settle(QStringLiteral("LOAD_FAILED: ") + (reason.isEmpty() ? code : reason));
    }

    void PlaybackEngine::settle(const QString &error) {
        if (auto callback = std::exchange(done, {}))
            callback(error);
    }

    QString PlaybackEngine::play() {
        if (state != Load::Ready)
            return QStringLiteral("NOT_READY: no video is open");
        if (!foreground)
            return QStringLiteral("NOT_VISIBLE: the app is in the background");
        if (player.mediaStatus() == QMediaPlayer::EndOfMedia)
            player.setPosition(0);
        player.play();
        return {};
    }

    QString PlaybackEngine::pause() {
        if (state == Load::Ready)
            player.pause();
        return {};
    }

    QString PlaybackEngine::seekTo(qint64 position) {
        if (state != Load::Ready)
            return QStringLiteral("NOT_READY: no video is open");
        if (!player.isSeekable())
            return QStringLiteral("UNSUPPORTED: this stream cannot be moved");
        const qint64 duration = player.duration();
        // FFmpeg refuses to move an HLS stream to its very end, so moving past
        // the end plays the last moment and then ends as usual.
        const qint64 last   = duration > 0 ? qMax<qint64>(0, duration - 500) : position;
        const qint64 target = qBound<qint64>(0, position, qMax<qint64>(0, last));
        player.setPosition(target);
        if (video && duration > 0)
            video->flashProgress(qreal(target) / duration);
        publish();
        return {};
    }

    void PlaybackEngine::setRate(qreal rate) {
        player.setPlaybackRate(qBound(0.25, rate, 4.0));
    }

    void PlaybackEngine::setSurface(const QRectF &frame, int turn) {
        if (!video)
            return;
        const bool visible = frame.width() > 0 && frame.height() > 0;
        if (visible) {
            video->setPosition(frame.topLeft());
            video->setSize(frame.size());
            video->setTurn(turn == 90 ? 90 : 0);
        }
        video->setVisible(visible);
        refresh();
    }

    void PlaybackEngine::setCaption(const QString &text) {
        if (video)
            video->setCaption(text);
    }

    void PlaybackEngine::setForeground(bool visible) {
        if (foreground == visible)
            return;
        foreground = visible;
        if (!foreground)
            pause();
        refresh();
    }

    Snapshot PlaybackEngine::snapshot() const {
        Snapshot now;
        now.mediaId = mediaId;
        if (state == Load::Failed) {
            now.phase     = QStringLiteral("failed");
            now.errorCode = errorCode;
            return now;
        }
        if (state == Load::Opening)
            now.phase = QStringLiteral("loading");
        if (state != Load::Ready)
            return now;
        now.positionMs = player.position();
        now.durationMs = qMax<qint64>(0, player.duration());
        // Qt reports how full its own buffer is and not how far it reaches.
        now.bufferedMs    = now.positionMs;
        const auto status = player.mediaStatus();
        if (status == QMediaPlayer::EndOfMedia)
            now.phase = QStringLiteral("ended");
        else if (player.playbackState() != QMediaPlayer::PlayingState)
            now.phase = QStringLiteral("paused");
        else if (status == QMediaPlayer::StalledMedia || status == QMediaPlayer::LoadingMedia)
            now.phase = QStringLiteral("buffering");
        else
            now.phase = QStringLiteral("playing");
        return now;
    }

    bool PlaybackEngine::showing() const {
        return foreground && video && video->isVisible() && state == Load::Ready &&
            player.playbackState() == QMediaPlayer::PlayingState;
    }

    void PlaybackEngine::publish() {
        if (!pending.isActive())
            pending.start(0);
    }

    void PlaybackEngine::refresh() {
        const bool playing =
            state == Load::Ready && player.playbackState() == QMediaPlayer::PlayingState;
        if (playing && !tick.isActive())
            tick.start();
        else if (!playing)
            tick.stop();
        if (route)
            route->setActive(playing);
        if (wasShowing != showing()) {
            wasShowing = showing();
            if (onShowing)
                onShowing();
        }
        publish();
    }
}
