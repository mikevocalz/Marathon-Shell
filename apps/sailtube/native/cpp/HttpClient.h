#pragma once
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <functional>

class QNetworkReply;

namespace sailtube {
    /** HTTPS GET with a deadline, a size limit and cancellation. Lives on the GUI thread; the transfers do not block it. */
    class HttpClient final : public QObject {
      public:
        struct Result {
            /** A `CODE: reason`, or empty when the exchange completed. */
            QString    error;
            int        status = 0;
            QByteArray body;
        };
        using Done = std::function<void(Result)>;

        /** `allowInsecure` exists for tests against a loopback server. */
        explicit HttpClient(QObject *parent = nullptr, bool allowInsecure = false);
        ~HttpClient() override;

        /** Calls `done` exactly once, unless the client is destroyed first. */
        void                    get(quint64 id, const QUrl &url, int timeoutMs, Done done);
        void                    cancel(quint64 id);

        static constexpr qint64 bodyLimit = 4 * 1024 * 1024;

      private:
        struct Request {
            QPointer<QNetworkReply> reply;
            Done                    done;
        };
        void                    settle(quint64 id, Result result);
        QNetworkAccessManager   network;
        QHash<quint64, Request> requests;
        const bool              insecure;
    };
}
