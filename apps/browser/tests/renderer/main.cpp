#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

int main(int argc, char **argv) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    if (argc != 2)
        return 2;
    QQmlApplicationEngine engine;
    QTimer::singleShot(30000, &app, [] { QCoreApplication::exit(3); });
    engine.load(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
