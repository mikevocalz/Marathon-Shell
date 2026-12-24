#pragma once
// Spec: native/specs/SailTubeInput.nitro.ts. The generated binding checks every signature.
#include <NitroModules/Callback.hpp>
#include <NitroModules/HybridClass.hpp>
#include <NitroModules/HybridObject.hpp>
#include <NitroModules/Promise.hpp>

#include <memory>
#include <string>
#include <vector>

namespace rnqnx::nitro {

    class SailTubeInput final : public margelo::nitro::HybridObject {
      public:
        struct Class {
            using Base = margelo::nitro::HybridObject::Class;
            static constexpr const char                                 *name = "SailTubeInput";
            static const std::shared_ptr<const margelo::nitro::HybridClass> &get();
        };
        static std::shared_ptr<SailTubeInput> create();

        double addOnInputListener(margelo::nitro::Callback<void(std::string, double)> listener);
        void   removeListener(double id);

      protected:
        const std::shared_ptr<const margelo::nitro::HybridClass> &getHybridClass() override {
            return Class::get();
        }
    };
}
