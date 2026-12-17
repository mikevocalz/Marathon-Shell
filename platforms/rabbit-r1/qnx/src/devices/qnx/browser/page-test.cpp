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
                else if (path=="/large.js") {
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
                const QString &text,const QVariantList &,const QStringList &buttons,bool partial) {
        if (phase==2) {
            if (address!=url+"budget" || !partial || !buttons.isEmpty() ||
                !text.contains("Original article") || text.contains("for (;;")) { app.exit(16); return; }
            qInfo("PASS HTTP, JS, DOM, promise, click, external script, origin and resource limits");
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
