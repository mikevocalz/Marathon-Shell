#include "bridge.h"
#include <QMouseEvent>
#include "link-state.h"
#include <time.h>
static void runPanel(QQuickWindow *win) {
    auto b = connect_panel(1);
    if (!b)
        qFatal("frame mapping failed");
    QTimer *timer = new QTimer(win);
    QObject::connect(timer, &QTimer::timeout, win, [win, b]() {
        static bool     pressed = false;
        static QPointF  pt;
        static int      idle  = 0;
        static unsigned prior = ~0u;
        unsigned        state = READ(b->power);
        if (state != prior) {
            idle  = 0;
            prior = state;
            win->setProperty("powerState", int(state));
        }
        unsigned r = READ(b->reader);
        // Every other timer tick: 31 frames a second, enough for 24, 25 and 30 fps video.
        const bool moving = win->property("pageScrolling").toBool() ||
            win->property("keyRepeating").toBool() || win->property("watchingVideo").toBool();
        if (r == READ(b->writer) && idle > 0) {
            if (!moving) {
                --idle;
                return;
            }
            // While a page coasts or a video plays, keep presenting frames without a new touch.
            if (idle == 1) {
                --idle;
                return;
            }
            idle = 0;
        }
        idle = moving            ? 1 :
            r == READ(b->writer) ? (win->property("fastClock").toBool() ? 5 : 39) :
                                   2;
        win->setProperty("cable", int(READ(b->cable)));
        win->setProperty("batteryMv", int(READ(b->voltage)));
        while (r != READ(b->writer)) {
            auto cmd = b->q[r % 64];
            SEND(b->reader, ++r);
            if (cmd.kind == 1)
                QMetaObject::invokeMethod(win, "touchActivity");
            if (cmd.kind == 3) {
                QMetaObject::invokeMethod(win, "dial", Q_ARG(QVariant, QVariant(cmd.x)));
                continue;
            }
            // The launcher uses the same press, move, cancel and release sequence
            // as every other button. A press alone must never launch an app.
            if (cmd.kind == 4 && pressed) {
                QMouseEvent cancel(QEvent::MouseMove, QPointF(-100, -100), QPointF(-100, -100),
                                   QPointF(-100, -100), Qt::NoButton, Qt::LeftButton,
                                   Qt::NoModifier);
                QCoreApplication::sendEvent(win, &cancel);
                pt = QPointF(-100, -100);
            }
            bool down = cmd.kind == 1;
            if (down)
                pt = QPointF(cmd.x, cmd.y);
            if (!down && !pressed)
                continue;
            auto        type = down ? (pressed ? QEvent::MouseMove : QEvent::MouseButtonPress) :
                                      QEvent::MouseButtonRelease;
            QMouseEvent e(type, pt, pt, pt,
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            pressed = down;
            QCoreApplication::sendEvent(win, &e);
        }
        if (win->property("showPower").toBool()) {
            win->setProperty("showPower", false);
            SEND(b->showPower, 1);
        }
        static QElapsedTimer linkPoll;
        if (!linkPoll.isValid() || linkPoll.elapsed() >= 2000) {
            linkPoll.start();
            win->setProperty("onlineTime", QFile::exists("/dev/shmem/network-time"));
            QFile           sample("/dev/shmem/marathon-link");
            uint64_t        raw = 0;
            struct timespec ts{};
            unsigned        status = 0;
            if (sample.open(QIODevice::ReadOnly) &&
                sample.read(reinterpret_cast<char *>(&raw), sizeof raw) == sizeof raw &&
                !clock_gettime(CLOCK_MONOTONIC, &ts))
                status = read_link(raw, uint64_t(ts.tv_sec));
            win->setProperty("wifiState", int(status));
        }
        SEND(b->delayIndex, win->property("effectiveDelay").toUInt());
        // Mark the entire offscreen software backing store dirty before copying it.
        win->setProperty("repaintPhase", !win->property("repaintPhase").toBool());
        auto img = win->grabWindow().convertToFormat(QImage::Format_RGBA8888);
        if (img.size() != QSize(480, 640)) {
            qWarning() << "bad frame" << img.size();
            return;
        }
        if (!__atomic_exchange_n(&b->guard, 1, __ATOMIC_ACQUIRE)) {
            memcpy(b->frame, img.constBits(), sizeof b->frame);
            SEND(b->ready, READ(b->ready) + 1);
            SEND(b->guard, 0);
        }
    });
    timer->start(16);
}
