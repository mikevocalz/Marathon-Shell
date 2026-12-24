#include "HttpClient.h"
#include <QNetworkReply>
#include <utility>

namespace sailtube {
    HttpClient::HttpClient(QObject *parent, bool allowInsecure)
        : QObject(parent)
        , insecure(allowInsecure) {}

    HttpClient::~HttpClient() {
        // No callback may run once the runtime that owns it is going away.
        const auto pending = std::exchange(requests, {});
        for (const auto &request : pending) {
            if (request.reply) {
                request.reply->disconnect(this);
                request.reply->abort();
            }
        }
    }

    void HttpClient::get(quint64 id, const QUrl &url, int timeoutMs, Done done) {
        const bool secure = url.scheme() == QLatin1String("https");
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            !(secure || insecure) || requests.contains(id)) {
            done({QStringLiteral("INVALID_URL: only a public https address can be read"), 0, {}});
            return;
        }
        QNetworkRequest request(url);
        // A redirect may lead to another server, never to plain HTTP.
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             insecure ? QNetworkRequest::UserVerifiedRedirectPolicy :
                                        QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        request.setTransferTimeout(timeoutMs);
        request.setHeader(QNetworkRequest::UserAgentHeader,
                          QStringLiteral("SailTube/1 (Marathon)"));
        QNetworkReply *reply = network.get(request);
        requests.insert(id, {reply, std::move(done)});
        connect(reply, &QNetworkReply::downloadProgress, this, [this, id](qint64 received, qint64) {
            if (received > bodyLimit)
                settle(id, {QStringLiteral("TOO_LARGE: the answer is over 4 MiB"), 0, {}});
        });
        connect(reply, &QNetworkReply::finished, this, [this, id, reply] {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            // A status is an answer, including 404. Anything else is a failed exchange.
            if (status != 0 && reply->error() != QNetworkReply::OperationCanceledError &&
                (reply->error() == QNetworkReply::NoError || status >= 400)) {
                settle(id, {{}, status, reply->readAll()});
                return;
            }
            // Qt reports its own transfer timeout as a cancelled operation. A
            // cancel() from the caller settles before this runs.
            const bool timedOut = reply->error() == QNetworkReply::OperationCanceledError ||
                reply->error() == QNetworkReply::TimeoutError;
            settle(id,
                   {(timedOut ? QStringLiteral("TIMEOUT: ") :
                                QStringLiteral("NETWORK_UNAVAILABLE: ")) +
                        reply->errorString(),
                    0,
                    {}});
        });
    }

    void HttpClient::cancel(quint64 id) {
        settle(id, {QStringLiteral("CANCELLED: the request was cancelled"), 0, {}});
    }

    void HttpClient::settle(quint64 id, Result result) {
        const auto found = requests.constFind(id);
        if (found == requests.constEnd())
            return;
        const Request request = *found;
        requests.erase(found);
        if (request.reply) {
            request.reply->disconnect(this);
            request.reply->abort();
            request.reply->deleteLater();
        }
        request.done(std::move(result));
    }
}
