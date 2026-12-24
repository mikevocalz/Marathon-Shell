#pragma once
// What the SailTube Nitro classes share for one JavaScript runtime. The mount
// creates it before the bundle runs and tears it down before the runtime goes.
// React Native's JavaScript runs on the Qt GUI thread on this host, so native
// methods use the Qt objects directly.
#include "HttpClient.h"
#include "PlaybackEngine.h"

#include <NitroModules/Callback.hpp>
#include <NitroModules/Dispatcher.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace rnqnx::nitro {
    class SailTubeBackend final {
      public:
        using InputListener = margelo::nitro::Callback<void(std::string, double)>;
        using SnapshotListener = std::function<void(const sailtube::Snapshot &)>;

        SailTubeBackend(std::shared_ptr<margelo::nitro::Dispatcher> dispatcher,
                        sailtube::PlaybackEngine &engine, sailtube::HttpClient &http);

        /** Registers the classes this build implements. Call before Nitro is installed into the runtime. */
        static void                             registerClasses();
        static void                             activate(std::shared_ptr<SailTubeBackend> backend);
        /** Throws `SAILTUBE_DISPOSED` once the runtime was torn down. */
        static std::shared_ptr<SailTubeBackend> active();
        /** Releases every JavaScript callback. Call on the JavaScript thread, before the runtime goes. */
        void                                    teardown();

        /** Runs `task` on the JavaScript thread, outside the current native call. */
        void                      post(std::function<void()> task) const;
        void                      sendInput(const std::string &kind, double steps);

        sailtube::PlaybackEngine &engine;
        sailtube::HttpClient     &http;
        double                    addInput(InputListener listener);
        double                    addSnapshot(SnapshotListener listener);
        void                      remove(double id);

      private:
        std::shared_ptr<margelo::nitro::Dispatcher> dispatcher;
        std::map<double, InputListener>             inputs;
        std::map<double, SnapshotListener>          snapshots;
        double                                      lastId = 0;
    };
}
