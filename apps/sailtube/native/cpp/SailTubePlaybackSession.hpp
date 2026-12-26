#pragma once
// Spec: native/specs/SailTubePlaybackSession.nitro.ts. The generated binding checks every signature.
#include <NitroModules/Callback.hpp>
#include <NitroModules/HybridClass.hpp>
#include <NitroModules/HybridObject.hpp>
#include <NitroModules/Promise.hpp>

#include <memory>
#include <string>
#include <vector>

namespace rnqnx::nitro {
    struct PlaybackSnapshotData {
        std::string mediaId;
        std::string phase;
        double      positionMs;
        double      durationMs;
        double      bufferedMs;
        std::string errorCode;
    };

    class SailTubePlaybackSession final : public margelo::nitro::HybridObject {
      public:
        struct Class {
            using Base = margelo::nitro::HybridObject::Class;
            static constexpr const char                                 *name = "SailTubePlaybackSession";
            static const std::shared_ptr<const margelo::nitro::HybridClass> &get();
        };
        static std::shared_ptr<SailTubePlaybackSession> create();

        using SnapshotListener = margelo::nitro::Callback<void(std::string, std::string, double, double, double, std::string)>;

        std::vector<std::string>      getCapabilities();
        margelo::nitro::Promise<void> load(std::string mediaId, std::string url, double maxHeight,
                                           double startMs);
        margelo::nitro::Promise<void> play();
        margelo::nitro::Promise<void> pause();
        margelo::nitro::Promise<void> seekTo(double positionMs);
        margelo::nitro::Promise<void> setRate(double rate);
        void setSurface(double x, double y, double width, double height, double rotation);
        void setCaption(std::string text);
        PlaybackSnapshotData getSnapshot();
        double               addOnSnapshotListener(SnapshotListener listener);
        void                 removeListener(double id);
        /** Stops the video and hides it. */
        void                 dispose() override;

      protected:
        const std::shared_ptr<const margelo::nitro::HybridClass> &getHybridClass() override {
            return Class::get();
        }
    };
}
