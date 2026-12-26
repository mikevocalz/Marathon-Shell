#include "SailTubePlaybackSession.hpp"
#include "SailTubeBackend.hpp"

#include <stdexcept>
#include <utility>

namespace rnqnx::nitro {
    using margelo::nitro::Promise;

    namespace {
        PlaybackSnapshotData toData(const sailtube::Snapshot &snapshot) {
            return {.mediaId    = snapshot.mediaId.toStdString(),
                    .phase      = snapshot.phase.toStdString(),
                    .positionMs = double(snapshot.positionMs),
                    .durationMs = double(snapshot.durationMs),
                    .bufferedMs = double(snapshot.bufferedMs),
                    .errorCode  = snapshot.errorCode.toStdString()};
        }

        void send(const SailTubePlaybackSession::SnapshotListener &listener,
                  const sailtube::Snapshot                        &snapshot) {
            const auto now = toData(snapshot);
            listener.callAndForget(now.mediaId, now.phase, now.positionMs, now.durationMs,
                                   now.bufferedMs, now.errorCode);
        }

        Promise<void> settled(const QString &error) {
            if (error.isEmpty())
                return Promise<void>::resolved();
            return Promise<void>::rejected(
                std::make_exception_ptr(std::runtime_error(error.toStdString())));
        }
    }

    std::shared_ptr<SailTubePlaybackSession> SailTubePlaybackSession::create() {
        SailTubeBackend::active();
        return std::make_shared<SailTubePlaybackSession>();
    }

    std::vector<std::string> SailTubePlaybackSession::getCapabilities() {
        return {"seek", "rate", "captions"};
    }

    Promise<void> SailTubePlaybackSession::load(std::string mediaId, std::string url,
                                                double maxHeight, double startMs) {
        const auto backend = SailTubeBackend::active();
        auto       promise = Promise<void>::pending();
        backend->engine.load(QString::fromStdString(mediaId),
                             QUrl(QString::fromStdString(url), QUrl::StrictMode), int(maxHeight),
                             qint64(startMs), [backend, promise](const QString &error) {
                                 backend->post([promise, error] {
                                     if (error.isEmpty())
                                         promise.resolve();
                                     else
                                         promise.reject(std::make_exception_ptr(
                                             std::runtime_error(error.toStdString())));
                                 });
                             });
        return promise;
    }

    Promise<void> SailTubePlaybackSession::play() {
        return settled(SailTubeBackend::active()->engine.play());
    }
    Promise<void> SailTubePlaybackSession::pause() {
        return settled(SailTubeBackend::active()->engine.pause());
    }
    Promise<void> SailTubePlaybackSession::seekTo(double positionMs) {
        return settled(SailTubeBackend::active()->engine.seekTo(qint64(positionMs)));
    }
    Promise<void> SailTubePlaybackSession::setRate(double rate) {
        SailTubeBackend::active()->engine.setRate(rate);
        return Promise<void>::resolved();
    }

    void SailTubePlaybackSession::setSurface(double x, double y, double width, double height,
                                             double rotation) {
        SailTubeBackend::active()->engine.setSurface({x, y, width, height}, int(rotation));
    }
    void SailTubePlaybackSession::setCaption(std::string text) {
        SailTubeBackend::active()->engine.setCaption(QString::fromStdString(text));
    }
    PlaybackSnapshotData SailTubePlaybackSession::getSnapshot() {
        return toData(SailTubeBackend::active()->engine.snapshot());
    }

    double SailTubePlaybackSession::addOnSnapshotListener(SnapshotListener listener) {
        const auto backend = SailTubeBackend::active();
        send(listener, backend->engine.snapshot());
        return backend->addSnapshot([listener = std::move(listener)](
                                        const sailtube::Snapshot &now) { send(listener, now); });
    }
    void SailTubePlaybackSession::removeListener(double id) {
        SailTubeBackend::active()->remove(id);
    }

    void SailTubePlaybackSession::dispose() {
        auto &engine = SailTubeBackend::active()->engine;
        engine.pause();
        engine.setSurface({}, 0);
    }
}
