#include "SailTubeInput.hpp"
#include "SailTubeBackend.hpp"

#include <utility>

namespace rnqnx::nitro {
    std::shared_ptr<SailTubeInput> SailTubeInput::create() {
        SailTubeBackend::active();
        return std::make_shared<SailTubeInput>();
    }

    double SailTubeInput::addOnInputListener(
        margelo::nitro::Callback<void(std::string, double)> listener) {
        return SailTubeBackend::active()->addInput(std::move(listener));
    }

    void SailTubeInput::removeListener(double id) {
        SailTubeBackend::active()->remove(id);
    }
}
