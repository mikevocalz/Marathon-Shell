#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QQuickWindow>
#include <memory>
#include <QLockFile>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <sys/utsname.h>

class Platform final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList keyRows READ keyRows CONSTANT)
    Q_PROPERTY(QString system READ system CONSTANT)
    Q_PROPERTY(bool hasTerminal READ hasTerminal CONSTANT)
    Q_PROPERTY(bool testing READ testing CONSTANT)
    QString path;
    bool test;
public:
    Platform(QString file, bool testing) : path(std::move(file)), test(testing) {}
    bool testing() const { return test; }
    QStringList keyRows() const {
        QFile layout(":/shell/qml/keyboard/Layouts/languages/en_US.json");
        if (!layout.open(QIODevice::ReadOnly))
            return {};
        QStringList rows;
        const auto document = QJsonDocument::fromJson(layout.readAll());
        for (const auto &row : document.object()["rows"].toArray()) {
            QString letters;
            for (const auto &key : row.toObject()["keys"].toArray())
                letters += key.toObject()["char"].toString();
            rows.append(letters);
        }
        return rows;
    }
    QString system() const {
        struct utsname u {};
        if (uname(&u) != 0)
            return tr("System information unavailable");
        return QString::fromLocal8Bit(u.sysname) + " " + u.release + "  /  " + u.machine;
    }
    bool hasTerminal() const {
#ifdef Q_OS_QNX
        return QFileInfo("/system/bin/st").isExecutable();
#else
        return false;
#endif
    }
    Q_INVOKABLE bool checkFrame(QQuickWindow *window) const {
        if (!test || !window)
            return false;
        const auto image = window->grabWindow();
        if (image.isNull())
            return false;
        if (QCoreApplication::arguments().contains("--capture")
            && !image.save("marathon-home.png"))
            return false;
        qInfo() << "Rendered" << image.size();
        return true;
    }
    Q_INVOKABLE void typeNote(QQuickWindow *window) const {
        if (!test || !window)
            return;
        for (const auto ch : QStringLiteral("QNX")) {
            QKeyEvent press(QEvent::KeyPress, ch.unicode(), Qt::NoModifier, QString(ch));
            QKeyEvent release(QEvent::KeyRelease, ch.unicode(), Qt::NoModifier, QString(ch));
            QCoreApplication::sendEvent(window, &press);
            QCoreApplication::sendEvent(window, &release);
        }
    }
    Q_INVOKABLE bool terminal() const {
        return !test && hasTerminal() && QProcess::startDetached("/system/bin/st", QStringList{});
    }
    Q_INVOKABLE QString read() const {
        QFile file(path);
        if (!file.exists())
            return QStringLiteral("{\"version\":1,\"notes\":[],\"nextId\":1,\"events\":[],\"format\":\"24h\"}");
        if (!file.open(QIODevice::ReadOnly) || file.size() > limit)
            return {};
        const auto data = file.readAll();
        return file.error() == QFile::NoError ? QString::fromUtf8(data) : QString();
    }
    Q_INVOKABLE bool save(const QString &json) const {
        const auto data = json.toUtf8();
        if (data.size() > limit || !QJsonDocument::fromJson(data).isObject())
            return false;
        QSaveFile out(path);
        return out.open(QIODevice::WriteOnly)
            && out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            && out.write(data) == data.size() && out.commit();
    }
private:
    static constexpr int limit = 4 * 1024 * 1024;
};

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("Marathon");
#ifdef Q_OS_QNX
    app.setFont(QFont("DejaVu Sans"));
#endif
    const bool test = app.arguments().contains("--self-test");
    auto scratch = test ? std::make_unique<QTemporaryDir>() : nullptr;
    if (test && !scratch->isValid())
        return 2;
    const QString dir = test ? scratch->path() : QDir::homePath() + "/.local/share/marathon-screen";
    if (!QDir().mkpath(dir))
        return 3;
    QLockFile lock(dir + "/session.lock");
    if (!lock.tryLock(0)) {
        qCritical() << "Cannot lock the Marathon session";
        return 4;
    }
    Platform platform(dir + "/data.json", test);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("board", &platform);
    engine.load(QUrl("qrc:/devices/qnx/Home.qml"));
    if (engine.rootObjects().isEmpty())
        return 5;
    if (test)
        QTimer::singleShot(15000, &app, [] { QCoreApplication::exit(8); });
    return app.exec();
}
#include "main.moc"
