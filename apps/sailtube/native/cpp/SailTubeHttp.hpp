#pragma once
// Spec: native/specs/SailTubeHttp.nitro.ts. The generated binding checks every signature.
#include <NitroModules/Callback.hpp>
#include <NitroModules/HybridClass.hpp>
#include <NitroModules/HybridObject.hpp>
#include <NitroModules/Promise.hpp>

#include <memory>
#include <string>
#include <vector>

namespace rnqnx::nitro {
    struct HttpResponseData {
        double      status;
        std::string body;
    };

    class SailTubeHttp final : public margelo::nitro::HybridObject {
      public:
        struct Class {
            using Base = margelo::nitro::HybridObject::Class;
            static constexpr const char                                 *name = "SailTubeHttp";
            static const std::shared_ptr<const margelo::nitro::HybridClass> &get();
        };
        static std::shared_ptr<SailTubeHttp> create();

        margelo::nitro::Promise<HttpResponseData> get(double requestId, std::string url,
                                                      double timeoutMs);
        void                                      cancel(double requestId);

      protected:
        const std::shared_ptr<const margelo::nitro::HybridClass> &getHybridClass() override {
            return Class::get();
        }
    };
}
