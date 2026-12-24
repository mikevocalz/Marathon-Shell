#include "SailTubeHttp.hpp"
#include "SailTubeBackend.hpp"

#include <stdexcept>

namespace rnqnx::nitro {
    std::shared_ptr<SailTubeHttp> SailTubeHttp::create() {
        SailTubeBackend::active();
        return std::make_shared<SailTubeHttp>();
    }

    margelo::nitro::Promise<HttpResponseData> SailTubeHttp::get(double requestId, std::string url,
                                                                double timeoutMs) {
        const auto backend = SailTubeBackend::active();
        auto       promise = margelo::nitro::Promise<HttpResponseData>::pending();
        backend->http.get(quint64(requestId), QUrl(QString::fromStdString(url), QUrl::StrictMode),
                          int(timeoutMs),
                          [backend, promise](const sailtube::HttpClient::Result &result) {
                              backend->post([promise, result] {
                                  if (result.error.isEmpty())
                                      promise.resolve({.status = double(result.status),
                                                       .body   = result.body.toStdString()});
                                  else
                                      promise.reject(std::make_exception_ptr(
                                          std::runtime_error(result.error.toStdString())));
                              });
                          });
        return promise;
    }

    void SailTubeHttp::cancel(double requestId) {
        SailTubeBackend::active()->http.cancel(quint64(requestId));
    }
}
