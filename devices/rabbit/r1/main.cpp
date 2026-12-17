#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QScopedPointer>
#include <QUrl>
#include <QDebug>

int main(int argc, char *argv[]) {
    QGuiApplication       app(argc, argv);
    QQmlApplicationEngine engine;
    if (app.arguments().contains(QStringLiteral("--check-window"))) {
        QQmlComponent check(&engine);
        check.setData("import QtQuick.Window\nWindow { visible: false }", QUrl());
        if (!check.isReady()) {
            qWarning().noquote() << check.errorString();
            return 6;
        }
        QScopedPointer<QObject> window(check.create());
        if (!window)
            return 7;
        qInfo() << "QtQuick.Window loaded";
        if (!app.arguments().contains(QStringLiteral("--self-test")))
            return 0;
    }
    engine.load(QUrl(QStringLiteral("qrc:/devices/rabbit/r1/Preview.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
