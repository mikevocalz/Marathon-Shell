#pragma once
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSslConfiguration>
#include <QProcess>
#include <QTimer>

// One disposable runtime per document. The child receives no network object,
// device handles, persistent storage or shell command interface.
class PageRuntime final : public QObject {
    Q_OBJECT
    QProcess child;
    QTimer watchdog;
    QNetworkAccessManager *network;
    QPointer<QNetworkReply> pending;
    QUrl origin;
    QByteArray response;
    QJsonArray paths, sources;
    int remaining = 512 * 1024;
    int requests = 0;
    enum Stage { Opening, Fetching, Running, Idle, Stopped } stage = Opening;
    void reject() {
        if (stage == Stopped) return;
        stop();
        emit failed();
    }
    void send(const QJsonObject &record) {
        QByteArray data = QJsonDocument(record).toJson(QJsonDocument::Compact);
        data.append('\n');
        if (data.size() > 4 * 1024 * 1024 || child.write(data) != data.size()) reject();
    }
    void nextScript() {
        while (sources.size() < paths.size()) {
            const auto src = paths.at(sources.size()).toString();
            const auto url = origin.resolved(QUrl(src,QUrl::StrictMode));
            // Each script must come from the document's exact origin. Do not
            // follow redirects, send cookies, or allow a script to issue fetches.
            if (src.isEmpty() || src.size()>2048 || !url.isValid() || !url.userInfo().isEmpty()
                || url.scheme()!=origin.scheme() || url.host()!=origin.host()
                || url.port(url.scheme()=="https"?443:80)!=origin.port(origin.scheme()=="https"?443:80)
                || requests>=6 || remaining<=0) {
                sources.append(QJsonValue::Null);
                continue;
            }
            ++requests;
            QNetworkRequest request(url);
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
            request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
            request.setRawHeader("Accept","text/javascript, application/javascript");
#ifdef Q_OS_QNX
            if (url.scheme()=="https") {
                auto config=QSslConfiguration::defaultConfiguration();
                config.setCaCertificates(QSslCertificate::fromPath("/etc/ssl/cert.pem"));
                request.setSslConfiguration(config);
            }
#endif
            auto *r=network->get(request);
            pending=r;
            r->setReadBufferSize(remaining+1);
            connect(r,&QNetworkReply::readyRead,this,[this,r] {
                if (pending!=r || r->bytesAvailable()<=remaining) return;
                // Drop a script that exceeds the shared byte budget. Preserve
                // the document and previously fetched scripts for the reader.
                pending.clear();
                r->disconnect(this);
                r->abort();
                r->deleteLater();
                remaining=0;
                sources.append(QJsonValue::Null);
                nextScript();
            });
            connect(r,&QNetworkReply::finished,this,[this,r] {
                if (r!=pending) return;
                pending.clear();
                r->deleteLater();
                const auto mime=r->header(QNetworkRequest::ContentTypeHeader).toString().section(';',0,0).trimmed().toLower();
                const auto data=r->read(remaining+1);
                remaining-=int(data.size());
                if (remaining<0) {
                    sources.append(QJsonValue::Null);
                    remaining=0;
                    nextScript();
                    return;
                }
                if (r->error()==QNetworkReply::NoError &&
                    r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200 &&
                    (mime=="application/javascript" || mime=="text/javascript"))
                    sources.append(QString::fromUtf8(data));
                else sources.append(QJsonValue::Null);
                nextScript();
            });
            return;
        }
        stage=Running;
        send({{"sources",sources}});
        paths={};
        sources={};
    }
    void receive() {
        response+=child.readAllStandardOutput();
        if (response.size()>4*1024*1024+1) return reject();
        if (!response.endsWith('\n')) return;
        const auto object=QJsonDocument::fromJson(response).object();
        response.clear();
        if (stage==Opening && object.value("scripts").isArray()) {
            paths=object.value("scripts").toArray();
            if (paths.size()>64) return reject();
            stage=Fetching;
            nextScript();
        } else if (stage==Running && object.value("markup").isString()) {
            const auto html=object.value("markup").toString().toUtf8();
            const auto buttons=object.value("buttons").toArray();
            if (html.size()>768*1024 || buttons.size()>24) return reject();
            QStringList labels;
            for (const auto &button: buttons) labels.append(button.toString().left(80));
            stage=Idle;
            watchdog.stop();
            emit rendered(origin,html,object.value("title").toString().left(96),labels,
                          object.value("partial").toBool());
        } else reject();
    }
public:
    explicit PageRuntime(QNetworkAccessManager *manager,QObject *parent) : QObject(parent), network(manager) {
        watchdog.setSingleShot(true);
        connect(&watchdog,&QTimer::timeout,this,&PageRuntime::reject);
        connect(&child,&QProcess::readyReadStandardOutput,this,&PageRuntime::receive);
        connect(&child,&QProcess::errorOccurred,this,[this]{reject();});
        connect(&child,&QProcess::finished,this,[this]{reject();});
    }
    ~PageRuntime() override { stop(); }
    void stop() {
        stage=Stopped;
        watchdog.stop();
        if (pending) {
            pending->disconnect(this);
            pending->abort();
            pending->deleteLater();
            pending.clear();
        }
        child.disconnect(this);
        if (child.state()!=QProcess::NotRunning) {
            child.kill();
            child.waitForFinished(100);
        }
    }
    void open(const QUrl &url,const QByteArray &data) {
        origin=url;
        watchdog.start(14000);
        QProcessEnvironment environment;
#ifdef Q_OS_QNX
        environment.insert("LD_LIBRARY_PATH","/proc/boot:/usr/lib");
        child.setProgram("/qt/marathon-js");
#else
        child.setProgram(QCoreApplication::applicationDirPath()+"/marathon-js");
#endif
        child.setProcessEnvironment(environment);
        child.start();
        QJsonObject location{{"protocol",url.scheme()+":"},{"hostname",url.host(QUrl::FullyEncoded)},
            {"host",url.authority(QUrl::FullyEncoded)},{"origin",url.scheme()+"://"+url.authority(QUrl::FullyEncoded)},
            {"pathname",url.path(QUrl::FullyEncoded)},{"search",url.hasQuery()?"?"+url.query(QUrl::FullyEncoded):QString()},
            {"hash",url.hasFragment()?"#"+url.fragment(QUrl::FullyEncoded):QString()}};
        send({{"url",url.toString(QUrl::FullyEncoded)},{"location",location},{"html",QString::fromUtf8(data)}});
    }
    void click(int index) {
        if (stage!=Idle || index<0 || index>=24) return;
        stage=Running;
        watchdog.start(3500);
        send({{"click",index}});
    }
signals:
    void rendered(QUrl url,QByteArray html,QString title,QStringList buttons,bool partial);
    void failed();
};
