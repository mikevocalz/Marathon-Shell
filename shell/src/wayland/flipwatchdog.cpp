#include "flipwatchdog.h"

#include <QDebug>
#include <QQuickWindow>
#include <QScreen>
#include <qpa/qplatformscreen.h>

#include <csignal>
#include <cstring>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "src/wayland/framewatchdog.h"

void watchFlips(QQuickWindow *window, int fd, uint32_t crtc, uint32_t activeProperty,
                QObject *parent) {
    void *const screen   = window->screen()->handle();
    auto       *watchdog = new FrameWatchdog(
        1000, 5000,
        [=] {
            drmModeAtomicReq *req = drmModeAtomicAlloc();
            drmModeAtomicAddProperty(req, crtc, activeProperty, 1);
            const int ret = drmModeAtomicCommit(
                fd, req,
                DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_PAGE_FLIP_EVENT,
                screen);
            drmModeAtomicFree(req);
            qCritical() << "[WaylandCompositor] frame stuck on a page flip; CRTC" << crtc
                        << "re-commit:" << (ret ? strerror(-ret) : "queued");
        },
        [] {
            qCritical() << "[WaylandCompositor] page flip stuck 5 s; stopping the shell";
            ::kill(::getpid(), SIGTERM);
        },
        parent);
    QObject::connect(window, &QQuickWindow::afterRendering, watchdog, &FrameWatchdog::arm,
                     Qt::DirectConnection);
    QObject::connect(window, &QQuickWindow::afterFrameEnd, watchdog, &FrameWatchdog::disarm,
                     Qt::DirectConnection);
    watchdog->start();
}
