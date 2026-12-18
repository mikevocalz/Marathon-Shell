// Guest and host integration test. Exercise the same broker as the QML UI.
#include "PageReader.h"
#include <QGuiApplication>
#include <QTcpServer>
#include <QTcpSocket>

int main(int argc, char **argv) {
    QGuiApplication app(argc,argv);
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost)) return 11;
    const auto url=QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort());
    const auto query=QStringLiteral("search?q=two%20words%2Bplus");
    const auto results=QStringLiteral("the%20results?q=two%20words%2Bplus");
    const auto link=QStringLiteral("a%20link?from=two%20words&lang=caf%C3%A9");
    int scripts=0, oversized=0, phase=0;
    QObject::connect(&server,&QTcpServer::newConnection,&app,[&] {
        while (auto *socket=server.nextPendingConnection()) {
            QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
            QObject::connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
                if (!socket->canReadLine()) return;
                const auto path=socket->readLine().split(' ').value(1);
                socket->readAll();
                QByteArray body, mime="text/html";
                if (path=="/") body=R"HTML(<html><head><title>Initial</title></head><body>
                    <p id="result"></p><button>Increase</button>
                    <script>window.count=7</script><script src="/app.js"></script>
                    <script src="http://127.0.0.1:1/blocked.js"></script>
                    <script src="/large.js"></script>
                    <script>document.addEventListener('DOMContentLoaded',()=>Promise.resolve(2).then(add))</script>
                    </body></html>)HTML";
                else if (path=="/budget") body=R"HTML(<html><head><title>Budget</title></head>
                    <body><p>Original article</p><script>for (;;) {}</script></body></html>)HTML";
                else if (path=="/"+query.toUtf8()) {
                    socket->write("HTTP/1.1 302 Found\r\nConnection: close\r\nLocation: /"+results.toUtf8()+
                                  "\r\nContent-Length: 0\r\n\r\n");
                    socket->disconnectFromHost();
                    return;
                } else if (path=="/"+results.toUtf8()) {
                    body=R"HTML(<html><head><title>Waiting</title></head><body>
                        <a href="/a%20link?from=two%20words&amp;lang=caf%C3%A9">Open result</a>
                        <script>document.title = location.pathname + location.search;
                            document.body.appendChild(document.createTextNode(location.href))</script>
                        </body></html>)HTML";
                } else if (path=="/"+link.toUtf8()) {
                    mime="text/plain";
                    body="Destination";
                } else if (path=="/large.js") {
                    ++oversized;
                    mime="application/javascript";
                    body=QByteArray(540*1024,' ');
                }
                else if (path=="/app.js") {
                    ++scripts;
                    mime="application/javascript";
                    body=R"JS(window.add=n=>{
                        count+=n; document.title='Count '+count;
                        document.querySelector('#result').textContent='Total '+count;
                    };document.querySelector('button').addEventListener('click',()=>add(1));)JS";
                } else { app.exit(12); return; }
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: "+mime+
                              "\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                socket->disconnectFromHost();
            });
        }
    });
    PageReader page;
    QObject::connect(&page,&PageReader::failed,&app,[&](const QString &msg) {
        qWarning() << msg;
        app.exit(13);
    });
    QObject::connect(&page,&PageReader::loaded,&app,[&](const QString &address,const QString &title,
                const QString &text,const QVariantList &links,const QStringList &buttons,bool partial) {
        if (phase==2) {
            if (address!=url+"budget" || !partial || !buttons.isEmpty() ||
                !text.contains("Original article") || text.contains("for (;;")) { app.exit(16); return; }
            ++phase;
            QTimer::singleShot(0,&page,[&]{page.load(url+query);});
            return;
        }
        if (phase==3) {
            const auto next=links.value(0).toMap().value("url").toString();
            if (address!=url+results || title!="/"+results || !text.contains(url+results) ||
                links.size()!=1 || next!=url+link || !PageReader::allowed(QUrl(next,QUrl::StrictMode))) {
                app.exit(17); return;
            }
            ++phase;
            QTimer::singleShot(0,&page,[&,next]{page.load(next);});
            return;
        }
        if (phase==4) {
            if (address!=url+link || text!="Destination") { app.exit(18); return; }
            qInfo("PASS HTTP, JS, DOM, promise, click, external script, origin and resource limits");
            qInfo("PASS encoded multiword query, redirect, JS location and link navigation");
            app.exit(0);
            return;
        }
        const auto count=QString::number(9+phase);
        if (scripts!=1 || oversized!=1 || address!=url || title!="Count "+count || !text.contains("Total "+count)
            || !partial || buttons!=QStringList{"Increase"}) { app.exit(14); return; }
        if (phase++==0) page.activate(0);
        else QTimer::singleShot(0,&page,[&]{page.load(url+"budget");});
    });
    QTimer::singleShot(22000,&app,[]{QCoreApplication::exit(15);});
    QTimer::singleShot(0,&app,[&]{page.load(url);});
    return app.exec();
}
