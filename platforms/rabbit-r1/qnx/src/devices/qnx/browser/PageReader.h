#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QFile>
#include <QSslConfiguration>
#include <QVariantList>
#ifdef R1_PAGE_JS
#include "PageRuntime.h"
#endif

// No implicit network, file, stylesheet or image reads from downloaded markup.
class TextPage final : public QTextDocument {
protected:
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

class PageReader : public QObject {
    Q_OBJECT
    QPointer<QNetworkReply> reply;
    QNetworkAccessManager *manager = nullptr;
    QByteArray buffer;
    QTimer timeout;
#ifdef R1_PAGE_JS
    QPointer<PageRuntime> runtime;
    QByteArray initialDocument;
#endif
    static constexpr int maximum = 512 * 1024;
    void fail(const QString &why) {
        cancel();
        emit failed(why);
    }
    void consume(QNetworkReply *r) {
        if (reply != r) return;
        buffer += r->read(maximum + 1 - buffer.size());
        if (buffer.size() > maximum) fail(tr("This page is too large for Reader."));
    }
    void finish(QNetworkReply *r) {
        if (r != reply) return;
        consume(r);
        if (r != reply) return;
        timeout.stop();
        const QUrl target = r->url();
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString type = r->header(QNetworkRequest::ContentTypeHeader).toString().section(';',0,0).trimmed().toLower();
        if (r->error()!=QNetworkReply::NoError || code < 200 || code >= 300 || !allowed(target))
            return fail(tr("Could not open the page. Check Wi-Fi, the address and the clock."));
        if (type!="text/html" && type!="text/plain" && type!="application/xhtml+xml")
            return fail(tr("Reader supports text and HTML pages."));
        const bool policy = r->hasRawHeader("Content-Security-Policy");
        reply.clear();
        r->deleteLater();
        const auto bytes=std::exchange(buffer,QByteArray());
#ifdef R1_PAGE_JS
        if (type=="text/html" && !policy) {
            runtime=new PageRuntime(manager,this);
            // A page may exhaust the script budget while its server-rendered
            // article is usable. Never replay a script or an earlier click.
            initialDocument=bytes;
            connect(runtime,&PageRuntime::failed,this,[this,target]{
                if (initialDocument.isEmpty()) return fail(tr("Page script stopped. Try reloading."));
                auto original=std::exchange(initialDocument,QByteArray());
                cancel();
                render(target,original,false,{}, {},true);
            });
            connect(runtime,&PageRuntime::rendered,this,[this](const QUrl &url,const QByteArray &html,
                    const QString &heading,const QStringList &buttons,bool partial){
                initialDocument.clear();
                render(url,html,false,heading,buttons,partial);
            });
            runtime->open(target,bytes);
            return;
        }
#endif
        render(target,bytes,type=="text/plain",{}, {},policy);
    }
    void render(const QUrl &target,const QByteArray &bytes,bool plain,const QString &heading,
                const QStringList &buttons,bool partial) {
        TextPage page;
        page.setUndoRedoEnabled(false);
        if (plain) page.setPlainText(QString::fromUtf8(bytes));
        else page.setHtml(QString::fromUtf8(bytes));
        auto text=page.toPlainText().trimmed().left(48000);
        QVariantList links;
        QString prior;
        for (auto block=page.begin();block.isValid() && links.size()<48;block=block.next()) {
            for (auto it=block.begin();!it.atEnd() && links.size()<48;++it) {
                const auto part=it.fragment();
                const auto ref=part.charFormat().anchorHref();
                if (ref.isEmpty() || ref.startsWith('#')) continue;
                const QUrl next=target.resolved(QUrl(ref));
                if (!allowed(next)) continue;
                const auto address=next.toString(QUrl::FullyEncoded);
                if (address==prior) continue;
                prior=address;
                const auto label=part.text().simplified().left(90);
                links.append(QVariantMap{{"url",prior},{"label",label.isEmpty()?next.host():label}});
            }
        }
        if (text.isEmpty() && links.empty() && buttons.empty()) return fail(tr("This page needs browser features that are unavailable."));
        emit loaded(target.toString(QUrl::FullyEncoded),heading.isEmpty() ?
            page.metaInformation(QTextDocument::DocumentTitle).simplified().left(96) : heading,
            text,links,buttons,partial);
    }
public:
    static bool allowed(const QUrl &u) {
        return u.isValid() && !u.host().isEmpty() && u.userInfo().isEmpty() &&
            u.toString(QUrl::FullyEncoded).size()<=2048 &&
            (u.scheme()=="https" || u.scheme()=="http");
    }
    explicit PageReader(QObject *parent=nullptr) : QObject(parent) {
        timeout.setSingleShot(true);
        connect(&timeout,&QTimer::timeout,this,[this]{fail(tr("The page took too long to load."));});
    }
    ~PageReader() override { cancel(); }
    Q_INVOKABLE void activate(int index) {
#ifdef R1_PAGE_JS
        if (runtime) runtime->click(index);
#else
        Q_UNUSED(index);
#endif
    }
    Q_INVOKABLE void cancel() {
#ifdef R1_PAGE_JS
        initialDocument.clear();
        if (runtime) {
            runtime->disconnect(this);
            runtime->stop();
            runtime->deleteLater();
            runtime.clear();
        }
#endif
        timeout.stop();
        if (reply) {
            auto *r=reply.data();
            reply.clear();
            r->disconnect(this);
            r->abort();
            r->deleteLater();
        }
        buffer.clear();
    }
    Q_INVOKABLE void load(const QString &address) {
        cancel();
        const QUrl url(address,QUrl::StrictMode);
        if (!allowed(url)) return fail(tr("Enter an HTTP or HTTPS address."));
        if (!manager) manager=new QNetworkAccessManager(this);
        QNetworkRequest request(url);
        request.setMaximumRedirectsAllowed(5);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::UserVerifiedRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
        request.setRawHeader("Accept","text/html,text/plain,application/xhtml+xml");
        request.setRawHeader("User-Agent","Marathon/1.0 (Reader)");
#ifdef Q_OS_QNX
        const auto roots=QSslCertificate::fromPath("/etc/ssl/cert.pem");
        if (url.scheme()=="https" && roots.empty()) return fail(tr("Certificate store unavailable."));
        auto config=QSslConfiguration::defaultConfiguration();
        config.setCaCertificates(roots);
        request.setSslConfiguration(config);
#endif
        auto *r=manager->get(request);
        reply=r;
        r->setReadBufferSize(maximum+1);
        timeout.start(18000);
        connect(r,&QNetworkReply::redirected,this,[this,r](const QUrl &redirect){
            if (r!=reply) return;
            auto next=r->url().resolved(redirect);
            if (!allowed(next) || (r->url().scheme()=="https" && next.scheme()!="https"))
                return fail(tr("Unsafe redirect blocked."));
            buffer.clear();
            r->redirectAllowed();
        });
        connect(r,&QNetworkReply::readyRead,this,[this,r]{consume(r);});
        connect(r,&QNetworkReply::finished,this,[this,r]{finish(r);});
    }
signals:
    void loaded(QString url,QString title,QString text,QVariantList links,QStringList buttons,bool partial);
    void failed(QString message);
};
