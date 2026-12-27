#include "VoicePort.h"
#include "storage/shell-store.h"
#include <QStyleHints>
#include <QPalette>
#include <QPainter>
#include <QPainterPath>
#include <QQmlProperty>
#include <QDir>
#include <QElapsedTimer>
#include "camera-client.h"
#include "browser/PageReader.h"
#ifdef R1_WEBENGINE
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#endif
#include "audio-client.h"
#if defined(R1_SAILTUBE) || !defined(Q_OS_QNX)
#include "../../apps/sailtube/native/cpp/SailTubeMount.h"
#endif
#ifdef R1_SAILTUBE
#include "sailtube/MarathonPcmPort.h"
#elif !defined(Q_OS_QNX)
#include "sailtube/FakeApp.h"
#endif
#include "network-client.h"
#include <QFile>
#include <QGuiApplication>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QQuickItem>
#include <memory>
#include <QLockFile>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <sys/utsname.h>

#include "storage/roll.h"
#ifdef MARATHON_INTERNAL
#pragma push_macro("slots")
#undef slots
extern "C" {
#include "../../../physical/storage/internal.h"
#pragma pop_macro("slots")
}
#endif
#ifdef R1_MARATHON_FABRIC
QObject *mountMarathonBrowser(QQuickItem *);
bool     syncMarathonBrowser(QObject *, const QVariantMap &);
#endif

// Clip the pixels once at display size, including on the software renderer.
class RollThumbnail final : public QQuickImageProvider {
    Roll &roll;

  public:
    explicit RollThumbnail(Roll &source)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , roll(source) {}
    QImage requestImage(const QString &name, QSize *size, const QSize &wanted) override {
        const auto parts = name.split('/');
        if (parts.size() != 2 || wanted.isEmpty())
            return {};
        const int  edge   = qMin(640, wanted.width());
        const int  radius = qBound(0, parts[1].toInt(), edge / 2);
        const auto image  = roll.requestImage(parts[0], nullptr, {});
        if (image.isNull())
            return {};
        const int   side = qMin(image.width(), image.height());
        const QRect crop((image.width() - side) / 2, (image.height() - side) / 2, side, side);
        QImage      result(edge, edge, QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, edge, edge), radius, radius);
        painter.setClipPath(clip);
        painter.drawImage(result.rect(), image, crop);
        painter.end();
        if (size)
            *size = result.size();
        return result;
    }
};

// GUI-thread only. Preview frames never enter Roll or persistent storage.
class StillPreview final : public QQuickImageProvider {
  public:
    StillPreview()
        : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage frame;
    QImage requestImage(const QString &, QSize *size, const QSize &) override {
        if (size)
            *size = frame.size();
        return frame;
    }
};

class Platform final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList keyRows READ keyRows CONSTANT)
    Q_PROPERTY(QString system READ system CONSTANT)
    Q_PROPERTY(bool hasTerminal READ hasTerminal CONSTANT)
    Q_PROPERTY(bool hasSailTube READ hasSailTube CONSTANT)
    Q_PROPERTY(bool testing READ testing CONSTANT)
    Q_PROPERTY(bool fabricBrowser READ fabricBrowser CONSTANT)
    QPointer<QObject> browserBar;
    Q_PROPERTY(bool pageJs READ pageJs CONSTANT)
    Q_PROPERTY(bool webEngine READ webEngine CONSTANT)
    Q_PROPERTY(QString browserFixture READ browserFixture CONSTANT)
    QString    path;
    Journal   *journal = nullptr;
    ShellStore store{this};
    Q_PROPERTY(bool persistent READ persistent NOTIFY storageChanged)
    Q_PROPERTY(QString storageDetail READ storageDetail NOTIFY storageChanged)
    int  storageCode = 0;
    bool test;

  public:
    CameraClient  camera;
    MarathonAudio audio;
    NetworkClient wifi;
#ifdef R1_SAILTUBE
    MarathonPcmPort speaker{audio};
#endif
    VoicePort       voice;
    Q_INVOKABLE int voicePoll() {
#ifdef Q_OS_QNX
        if (!test && !QCoreApplication::arguments().contains("--capture"))
            voice.poll(monotonic());
#endif
        return voice.state;
    }
    Q_INVOKABLE bool voiceDial(const QString &number) {
        return voice.dial(number.toStdString());
    }
    Q_INVOKABLE void voiceAnswer() {
        voice.answer();
    }
    Q_INVOKABLE void voiceEnd() {
        voice.end();
    }

    Q_INVOKABLE QString radioReport() const {
        QFile report(QStringLiteral("/dev/shmem/r1-wifi-report"));
        if (!report.open(QIODevice::ReadOnly))
            return {};
        return QString::fromLatin1(report.read(256)).trimmed();
    }
    Q_INVOKABLE bool canScan() {
        return !test && wifi.available();
    }
    Q_INVOKABLE bool startScan() {
        return !test && wifi.begin();
    }
    Q_INVOKABLE QVariantMap scanResults() {
        return wifi.poll();
    }
    Q_INVOKABLE void releaseScan() {
        wifi.close();
    }
    Q_INVOKABLE int soundStatus() {
        return test ? 0 : (int)audio.status();
    }
    Q_INVOKABLE bool sound(int kind, int level) {
        return !test && kind >= 0 && kind <= R1_TIMER && level >= 0 && level <= 100 &&
            audio.send(kind, level);
    }
    QElapsedTimer    elapsed;
    Q_INVOKABLE void releaseCamera() {
        camera.closeChannel();
    }
    Q_INVOKABLE int itemCount(QQuickWindow *window) const {
        return test && window ? window->findChildren<QObject *>().size() : 0;
    }
    Q_INVOKABLE qint64 monotonic() const {
        return elapsed.elapsed();
    }
    Q_INVOKABLE bool cameraAvailable() {
        return camera.connectCamera();
    }
    Q_INVOKABLE bool takePhoto(bool front) {
        return camera.start(front);
    }
    Q_INVOKABLE int readPhoto() {
        QImage    photo;
        const int state = camera.poll(photo);
        if (state <= 0)
            return state;
        const int id = roll->add(photo);
        return id ? id : -1;
    }
    Q_INVOKABLE void cursor(QQuickWindow *window, bool right) const {
        if (!window)
            return;
        const int key = right ? Qt::Key_Right : Qt::Key_Left;
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
        QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &press);
        QCoreApplication::sendEvent(window, &release);
    }
    StillPreview   *still = new StillPreview;
    Q_INVOKABLE int readStill() {
        QImage    image;
        const int result = camera.poll(image);
        if (result > 0)
            still->frame = image;
        return result;
    }
    Q_INVOKABLE void clearStill() {
        still->frame = QImage();
    }
    Roll            *roll = new Roll;
    Q_INVOKABLE bool checkThumbnail(int id) {
        if (!test)
            return false;
        RollThumbnail provider(*roll);
        const auto    tile =
            provider.requestImage(QString::number(id) + "/16", nullptr, QSize(64, 64));
        return tile.size() == QSize(64, 64) && tile.pixelColor(0, 0).alpha() == 0 &&
            tile.pixelColor(32, 32).alpha() == 255;
    }
    Q_INVOKABLE int screenshot(QQuickWindow *win) {
        return win ? roll->add(win->grabWindow(), true) : 0;
    }
    Q_INVOKABLE bool removePhoto(int id) {
        return roll->erase(id);
    }
    Q_INVOKABLE QVariantList savedPhotos() {
        return roll->index();
    }
    Platform(QString file, bool testing, Journal *volume, int code)
        : path(std::move(file))
        , journal(volume)
        , storageCode(code)
        , test(testing) {
        elapsed.start();
        if (journal) {
            journal->observer  = this;
            journal->onFailure = [](void *ctx) {
                emit static_cast<Platform *>(ctx)->storageChanged();
            };
        }
    }
    QString storageDetail() const {
        if (journal)
            return journal->healthy() ? tr("Internal journal active") :
                                        tr("Write failed. Storage paused.");
        if (persistent())
            return tr("Private data folder");
        switch (storageCode) {
            case 1: return tr("Boot record inaccessible");
            case 2: return tr("Boot record missing or invalid");
            case 3: return tr("Boot slot not eligible");
            case 4: return tr("Storage controller inaccessible");
            case 5: return tr("Card or volume check failed");
            case 6: return tr("Journal recovery failed");
            default: return tr("Session storage only");
        }
    }
    // Inspect service publication only. No scan, movement, capture or playback.
    Q_INVOKABLE QVariantMap deviceServices() const {
        CameraClient probe;
        auto        *scan     = test ? nullptr : scan_open(0);
        const bool   wireless = scan && scan_fresh(scan, scan_time());
        if (scan)
            munmap(scan, sizeof(*scan));
        auto     *speaker = test ? nullptr : audio_open(0);
        const int state   = speaker ? int(audio_status(speaker, audio_ms())) : 0;
        if (speaker)
            munmap(speaker, sizeof(*speaker));
        return {{"camera", !test && probe.connectCamera()}, {"scan", wireless}, {"sound", state}};
    }
    bool testing() const {
        return test;
    }
    bool fabricBrowser() const {
#ifdef R1_MARATHON_FABRIC
        return true;
#else
        return false;
#endif
    }
    Q_INVOKABLE bool mountControls(QQuickItem *item) {
#ifdef R1_MARATHON_FABRIC
        if (browserBar)
            return false;
        browserBar = mountMarathonBrowser(item);
        return !browserBar.isNull();
#else
        Q_UNUSED(item);
        return false;
#endif
    }
    bool hasSailTube() const {
#ifdef R1_SAILTUBE
        return true;
#elif !defined(Q_OS_QNX)
        return test && QCoreApplication::arguments().contains("--sailtube");
#else
        return false;
#endif
    }
    /** Starts SailTube in `item`, which owns it. Null when it cannot start. */
    Q_INVOKABLE QObject *mountSailTube(QQuickItem *item) {
#ifdef R1_SAILTUBE
        return sailtube::mount(item, {QStringLiteral("/qt/SailTube.hbc"), &speaker});
#elif !defined(Q_OS_QNX)
        return hasSailTube() ? new FakeSailTube(item) : nullptr;
#else
        Q_UNUSED(item);
        return nullptr;
#endif
    }
    /** The level app sound plays at. Alerts carry their own. */
    Q_INVOKABLE void setStreamLevel(int percent) {
#ifdef R1_SAILTUBE
        speaker.setLevel(qBound(0, percent, 100));
#else
        Q_UNUSED(percent);
#endif
    }
    Q_INVOKABLE void releaseControls() {
        delete browserBar.data();
    }
    Q_INVOKABLE bool updateControls(const QVariantMap &model) {
#ifdef R1_MARATHON_FABRIC
        return syncMarathonBrowser(browserBar.data(), model);
#else
        Q_UNUSED(model);
        return false;
#endif
    }
    bool pageJs() const {
#ifdef R1_PAGE_JS
        return true;
#else
        return false;
#endif
    }
    bool webEngine() const {
#ifdef R1_WEBENGINE
        return true;
#else
        return false;
#endif
    }
    Q_INVOKABLE bool canBookmark(const QString &url) const {
        return PublicState::bookmark(url);
    }
    Q_INVOKABLE bool webAddress(const QString &s) const {
        return PageReader::allowed(QUrl(s, QUrl::StrictMode));
    }
    QString browserFixture() const {
#ifndef Q_OS_QNX
        if (test) {
            const auto address = qEnvironmentVariable("R1_BROWSER_FIXTURE");
            const QUrl url(address);
            if (QCoreApplication::arguments().contains("--live-browser") &&
                url.scheme() == "https" && webAddress(address))
                return address;
            if (url.host() == "127.0.0.1" && url.scheme() == "http" && webAddress(address))
                return address;
        }
#endif
        return {};
    }
    QStringList keyRows() const {
        QFile layout(":/shell/qml/keyboard/Layouts/languages/en_US.json");
        if (!layout.open(QIODevice::ReadOnly))
            return {};
        QStringList rows;
        const auto  document = QJsonDocument::fromJson(layout.readAll());
        for (const auto &row : document.object()["rows"].toArray()) {
            QString letters;
            for (const auto &key : row.toObject()["keys"].toArray())
                letters += key.toObject()["char"].toString();
            rows.append(letters);
        }
        return rows;
    }
    QString system() const {
        struct utsname u{};
        if (uname(&u) != 0)
            return tr("System information unavailable");
        return QString::fromLocal8Bit(u.sysname) + " " + u.release + "  /  " + u.machine;
    }
    bool hasTerminal() const {
#if defined(Q_OS_QNX) && !defined(R1_SERVICE_POLICY_ID)
        return QFileInfo("/system/bin/st").isExecutable();
#else
        return false;
#endif
    }
    // --capture names each frame after the UI state it shows:
    // <MARATHON_CAPTURE_PREFIX><NN>-<state>.png in MARATHON_CAPTURE_DIR (default:
    // the working directory). One NATIVE_CAPTURE JSON line per frame lets
    // tools/native-ui-consistency/capture_native.py map files to states.
    static QString frameState(const QQuickWindow *window) {
        const auto page = window->property("page").toString();
        if (window->property("locked").toBool())
            return QStringLiteral("lock");
        if (window->property("typingTurn").toBool())
            return QStringLiteral("typing-") +
                (page.isEmpty() ? QStringLiteral("home") : page.toLower());
        if (window->property("quickOpen").toBool())
            return QStringLiteral("quick-settings");
        if (!page.isEmpty())
            return page.toLower().replace(' ', '-');
        if (window->property("showTiles").toBool())
            return QStringLiteral("tiles");
        if (window->property("appGrid").toBool())
            return QStringLiteral("app-grid");
        return QStringLiteral("home");
    }
    static bool saveCapture(const QQuickWindow *window, const QImage &image) {
        static unsigned shot  = 0;
        const auto      state = frameState(window);
        const auto      dir   = qEnvironmentVariable("MARATHON_CAPTURE_DIR", QStringLiteral("."));
        const auto      name  = QStringLiteral("%1%2-%3.png")
                                    .arg(qEnvironmentVariable("MARATHON_CAPTURE_PREFIX"))
                                    .arg(++shot, 2, 10, QLatin1Char('0'))
                                    .arg(state);
        if (!image.save(QDir(dir).filePath(name)))
            return false;
        const QJsonObject entry{{"file", name},
                                {"state", state},
                                {"sequence", int(shot)},
                                {"width", image.width()},
                                {"height", image.height()},
                                {"dpr", image.devicePixelRatio()}};
        qInfo().noquote() << "NATIVE_CAPTURE"
                          << QJsonDocument(entry).toJson(QJsonDocument::Compact);
        return true;
    }
    Q_INVOKABLE bool checkFrame(QQuickWindow *window) const {
        if (!test || !window)
            return false;
        const auto image = window->grabWindow();
        if (image.isNull())
            return false;
        if (QCoreApplication::arguments().contains("--capture") && !saveCapture(window, image))
            return false;
        qInfo() << "Rendered" << image.size();
        return true;
    }
    Q_INVOKABLE void drag(QQuickWindow *win, int x, int y, int endX, int endY) const {
        if (!test || !win)
            return;
        for (auto type :
             {QEvent::MouseButtonPress, QEvent::MouseMove, QEvent::MouseButtonRelease}) {
            QPointF pos = type == QEvent::MouseButtonPress ? QPointF(x, y) : QPointF(endX, endY);
            QMouseEvent event(
                type, pos, pos, pos, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(win, &event);
        }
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
    bool persistent() const {
        return !test && (journal ? journal->healthy() : path == "/marathon-data");
    }
    Q_INVOKABLE QObject *createMMKV(const QVariantMap &config) {
        if (config.size() != 2 || config.value("id") != "marathon.shell" ||
            !config.value("compareBeforeSet").toBool() || !store.open(path, journal))
            return nullptr;
        if (!roll->open(path, journal))
            qWarning("Gallery storage unavailable");
        return &store;
    }
  signals:
    void storageChanged();
    void appStateChanged(QString state);
    void memoryWarning();
};

#include "render.h"
#include "home-gesture.h"
#ifdef R1_SERVICE_POLICY_ID
#include "../../../service-policy.h"
#endif

int main(int argc, char **argv) {
#ifdef R1_SERVICE_POLICY_ID
    if (!r1_enter_service_policy("marathon_shell_t"))
        return 77;
#endif
#ifdef R1_WEBENGINE
    QtWebEngineQuick::initialize();
#endif
    QGuiApplication app(argc, argv);
    qmlRegisterType<PageReader>("Marathon.Reader", 1, 0, "PageReader");
    app.setApplicationName("Marathon");
#ifdef Q_OS_QNX
    app.setFont(QFont("DejaVu Sans"));
#endif
    const bool                     test = app.arguments().contains("--self-test");
    std::unique_ptr<QTemporaryDir> isolated;
    QString                        dir = "/dev/shmem";
#ifdef Q_OS_QNX
    const bool temporary = test;
#else
    const bool temporary = true;
#endif
    if (temporary) {
        isolated = std::make_unique<QTemporaryDir>();
        if (!isolated->isValid())
            return 6;
        dir = isolated->path();
    } else {
        struct stat st{};
        if (!lstat("/marathon-data", &st) && S_ISDIR(st.st_mode) && st.st_uid == geteuid() &&
            !(st.st_mode & 0077))
            dir = "/marathon-data";
    }
    Journal *volume      = nullptr;
    int      storageCode = 0;
#ifdef MARATHON_INTERNAL
    struct internal disk{};
    Journal         partition(
        &disk,
        [](void *ctx, quint32 n, void *dst) {
            return internal_read(static_cast<struct internal *>(ctx), n, dst) != 0;
        },
        [](void *ctx, quint32 n, const void *src) {
            return internal_write(static_cast<struct internal *>(ctx), n, src) != 0;
        });
    if (!test && dir == "/dev/shmem") {
        storageCode = internal_board(&disk);
        if (!storageCode) {
            if (partition.mount())
                volume = &partition;
            else
                storageCode = 6;
        }
    }
#endif
    Platform platform(dir, test, volume, storageCode);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &platform,
                     [&platform](Qt::ApplicationState state) {
                         emit platform.appStateChanged(
                             state == Qt::ApplicationActive ? "active" : "background");
                     });
    QQmlApplicationEngine engine;
    engine.addImageProvider("thumbnail", new RollThumbnail(*platform.roll));
    engine.addImageProvider("still", platform.still);
    engine.addImageProvider("roll", platform.roll);
    engine.rootContext()->setContextProperty("board", &platform);
    // --capture can pin the wall clock so repeated captures render the same
    // time; a minute rollover would otherwise make identical states differ.
    const bool capture = QCoreApplication::arguments().contains("--capture");
    engine.rootContext()->setContextProperty(
        "captureEpochMs",
        capture ? qEnvironmentVariable("MARATHON_CAPTURE_EPOCH_MS").toDouble() : 0.0);
    engine.load(QUrl("qrc:/devices/qnx/Home.qml"));
    if (engine.rootObjects().isEmpty())
        return 5;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
#ifndef Q_OS_QNX
    if (test) {
        const auto fixture = qEnvironmentVariable("SHURI_SIZE");
        if (fixture == "480x564" || fixture == "564x480" || fixture == "640x480")
            window->resize(fixture.section('x', 0, 0).toInt(), fixture.section('x', 1, 1).toInt());
        const auto theme = qEnvironmentVariable("SHURI_APPEARANCE");
        if (theme == "night" || theme == "day") {
            // The offscreen plugin can ignore a colorScheme request. Exercise
            // the platform palette fallback as well as the native style hint.
            QPalette colors = app.palette();
            colors.setColor(QPalette::Window, theme == "night" ? Qt::black : Qt::white);
            app.setPalette(colors);
            if (!QQmlProperty(window, QStringLiteral("palette.window"), &engine)
                     .write(colors.color(QPalette::Window)))
                return 6;
            app.styleHints()->setColorScheme(theme == "night" ? Qt::ColorScheme::Dark :
                                                                Qt::ColorScheme::Light);
        }
        if (qEnvironmentVariableIsSet("SHURI_LARGE")) {
            QFont font = app.font();
            font.setPixelSize(25);
            app.setFont(font);
        }
    }
#endif
    new HomeGesture(window);
    if (test)
        QTimer::singleShot(15000, &app, [] { QCoreApplication::exit(8); });
#ifdef Q_OS_QNX
    if (!test)
        runPanel(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));
#endif
    return app.exec();
}
#include "main.moc"
