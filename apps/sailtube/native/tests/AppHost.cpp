// The whole app outside the R1 image: the release bundle in the real React
// Native host, the real native objects, and the Qt Quick software backend.
// tests/run-app.sh runs it against a local server that answers as PeerTube.
#include "../cpp/SailTubeMount.h"
#include "../cpp/PcmRoute.h"

#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QSslConfiguration>
#include <QTimer>
#include <atomic>
#include <cstdio>

namespace {
    struct Speaker final : sailtube::PcmPort {
        std::atomic<unsigned> frames{0};
        unsigned              write(const qint16 *, unsigned count) override {
            frames += count;
            return count;
        }
        void keep(bool) override {}
    };
    int  failures = 0;
    void check(bool ok, const char *what) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
        failures += !ok;
    }
    void wait(int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }
    template <typename Condition>
    bool until(Condition condition, int ms = 10000) {
        QElapsedTimer clock;
        clock.start();
        while (!condition() && clock.elapsed() < ms)
            wait(30);
        return condition();
    }
    /** The first item, deep in the tree, whose `text` contains `words`. */
    QQuickItem *find(QQuickItem *item, const QString &words) {
        if (!item->isVisible())
            return nullptr;
        if (item->property("text").toString().contains(words))
            return item;
        for (QQuickItem *child : item->childItems())
            if (QQuickItem *found = find(child, words))
                return found;
        return nullptr;
    }
    void tap(QQuickWindow *window, QPointF at) {
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, at, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(window, &event);
            wait(40);
        }
    }
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const auto      arguments = app.arguments();
    if (arguments.size() != 3)
        qFatal("Usage: app-host <SailTube.hbc> <picture dir>");
    // Qt reads the system's certificates and has no variable to add one.
    auto tls = QSslConfiguration::defaultConfiguration();
    if (!tls.addCaCertificates(qEnvironmentVariable("SSL_CERT_FILE")))
        qFatal("SSL_CERT_FILE must name the test server's certificate");
    QSslConfiguration::setDefaultConfiguration(tls);
    QQmlApplicationEngine engine;
    QQmlComponent         shell(&engine);
    // The size the R1 shell gives a full-page app: the panel without the Home strip.
    shell.setData(
        "import QtQuick\nimport QtQuick.Window\nWindow { width: 480; height: 622; visible: "
        "true; Item { objectName: 'surface'; anchors.fill: parent } }",
        QUrl());
    std::unique_ptr<QObject> root(shell.create());
    auto                    *window = qobject_cast<QQuickWindow *>(root.get());
    if (!window)
        qFatal("%s", qPrintable(shell.errorString()));
    auto *surface = window->findChild<QQuickItem *>("surface");
    window->requestActivate();
    wait(50);
    Speaker        speaker;
    sailtube::App *running = sailtube::mount(surface, {arguments[1], &speaker});
    check(running, "the app starts");
    if (!running)
        return 1;
    int        shot = 0;
    const auto save = [&](const char *name) {
        const QImage image = window->grabWindow();
        image.save(QDir(arguments[2]).filePath(QString("%1-%2.png").arg(++shot).arg(name)));
        return image;
    };
    const auto shows = [&](const char *words) {
        return [surface, words] { return find(surface, words) != nullptr; };
    };
    const auto press = [&](const char *words) {
        QQuickItem *item = find(surface, words);
        if (item)
            tap(window, item->mapToScene({item->width() / 2, item->height() / 2}));
        return item != nullptr;
    };

    check(until(shows("Listed video")), "home lists the server's videos");
    wait(500);
    save("home");
    // Three section rows come before the feed.
    running->sendInput("wheel", 3);
    wait(100);
    running->sendInput("action", 0);
    check(until(shows("0:01")), "the side button opens the focused video and it plays");
    check(running->showingVideo(), "the shell is told a video is moving");
    check(speaker.frames > 10000, "sound reaches the speaker port");
    const QColor picture = save("player").pixelColor(240, 200);
    check(picture.red() > 150 && picture.green() < 90, "the picture shows through the app");

    check(press("More") && until(shows("Player options")), "touch opens the options");
    wait(300);
    QQuickItem *captions = find(surface, "Captions");
    check(captions && captions->mapToScene({}).y() + captions->height() < window->height(),
          "the options are on screen");
    save("options");
    check(press("Captions") && until(shows("French")), "captions are offered");
    running->sendInput("back", 0);
    check(until([&] { return !find(surface, "Player options"); }), "Back closes the options");
    const auto captioned = [&] {
        const QImage image = window->grabWindow();
        for (int x = 120; x < 360; ++x)
            for (int y = 260; y < 318; ++y)
                if (image.pixelColor(x, y).lightness() > 220)
                    return true;
        return false;
    };
    check(until(captioned), "the caption is drawn over the picture");
    save("captions");
    check(press("Full screen"), "full screen is offered");
    check(until([&] {
              const QImage image = window->grabWindow();
              return image.pixelColor(240, 40).red() > 150 &&
                  image.pixelColor(240, 580).red() > 150;
          }),
          "the turned picture fills the screen");
    save("fullscreen");
    running->sendInput("wheel", 1);
    wait(600);
    save("seek");
    check(!find(surface, "Playback stopped because of a decoding problem."),
          "moving past the end is not an error");
    running->sendInput("back", 0);
    check(until(shows("Listed video")), "Back leaves full screen");

    running->setForeground(false);
    check(!running->showingVideo(), "leaving the app pauses");
    running->setForeground(true);
    running->sendInput("back", 0);
    check(until(shows("Now playing")), "Back returns home");
    wait(500);
    save("return");

    // Focus came back to the video. Settings is the row above it.
    running->sendInput("wheel", -1);
    running->sendInput("action", 0);
    check(until(shows("PeerTube server")), "Settings lists its rows");
    save("settings");
    running->sendInput("back", 0);
    running->sendInput("wheel", -5);
    wait(300);
    check(press("Search") && until([&] { return running->editTarget() != nullptr; }),
          "the shell is given the search field to type into");
    if (QQuickItem *field = running->editTarget())
        QMetaObject::invokeMethod(field, "insert", Q_ARG(int, 0), Q_ARG(QString, "spring"));
    wait(200);
    running->sendInput("action", 0);
    check(until(shows("Spring - Blender")), "the side button searches all of PeerTube");
    wait(500);
    save("search");
    running->sendInput("back", 0);
    check(until([&] { return !running->editTarget(); }), "Back takes the keyboard away");
    check(find(surface, "Spring - Blender"), "and stays on the results");
    delete running;
    wait(50);
    check(true, "the app closes");
    return failures ? 1 : 0;
}
