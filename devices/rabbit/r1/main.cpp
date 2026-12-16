#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>

int main(int argc, char *argv[]) {
    QGuiApplication       app(argc, argv);
    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/devices/rabbit/r1/Preview.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
