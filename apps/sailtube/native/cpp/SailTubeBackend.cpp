#include "SailTubeBackend.hpp"
#include "SailTubeHttp.hpp"
#include "SailTubeInput.hpp"
#include "SailTubePlaybackSession.hpp"

#include <NitroModules/HybridClassRegistry.hpp>

#include <stdexcept>
#include <utility>

namespace rnqnx::nitro {
    namespace {
        std::shared_ptr<SailTubeBackend> current;
    }

    SailTubeBackend::SailTubeBackend(std::shared_ptr<margelo::nitro::Dispatcher> js,
                                     sailtube::PlaybackEngine &player, sailtube::HttpClient &client)
        : engine(player)
        , http(client)
        , dispatcher(std::move(js)) {
        engine.onSnapshot = [this](const sailtube::Snapshot &snapshot) {
            // Copied: a listener may remove itself.
            const auto listeners = snapshots;
            for (const auto &entry : listeners)
                entry.second(snapshot);
        };
    }

    void SailTubeBackend::registerClasses() {
        using Registry = margelo::nitro::HybridClassRegistry;
        if (Registry::hasHybridClass("SailTubePlaybackSession"))
            return;
        Registry::registerHybridClass("SailTubePlaybackSession",
                                      SailTubePlaybackSession::Class::get());
        Registry::registerHybridClass("SailTubeHttp", SailTubeHttp::Class::get());
        Registry::registerHybridClass("SailTubeInput", SailTubeInput::Class::get());
    }

    void SailTubeBackend::activate(std::shared_ptr<SailTubeBackend> backend) {
        current = std::move(backend);
    }

    std::shared_ptr<SailTubeBackend> SailTubeBackend::active() {
        if (!current)
            throw std::runtime_error("SAILTUBE_DISPOSED: the JavaScript runtime was torn down");
        return current;
    }

    void SailTubeBackend::teardown() {
        engine.onSnapshot = {};
        inputs.clear();
        snapshots.clear();
        if (current.get() == this)
            current.reset();
    }

    void SailTubeBackend::post(std::function<void()> task) const {
        dispatcher->runAsync(std::move(task));
    }

    void SailTubeBackend::sendInput(const std::string &kind, double steps) {
        const auto listeners = inputs;
        for (const auto &entry : listeners)
            entry.second.callAndForget(kind, steps);
    }

    double SailTubeBackend::addInput(InputListener listener) {
        inputs.emplace(++lastId, std::move(listener));
        return lastId;
    }

    double SailTubeBackend::addSnapshot(SnapshotListener listener) {
        snapshots.emplace(++lastId, std::move(listener));
        return lastId;
    }

    void SailTubeBackend::remove(double id) {
        inputs.erase(id);
        snapshots.erase(id);
    }
}
