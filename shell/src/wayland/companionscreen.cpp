#include "companionscreen.h"

#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QWaylandCompositor>
#include <QWaylandQuickOutput>
#include <QWaylandSurface>
#include <QWaylandView>
#include <qpa/qplatformnativeinterface.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "marathon-shell-native/src/device.cxxqt.h"
#include "src/services/sceneturn.h"
#include "src/wayland/flipwatchdog.h"

static qint64 monotonicUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

CompanionScreen::CompanionScreen(QWaylandCompositor *compositor, QQuickWindow *window,
                                 QObject *parent)
    : QObject(parent)
    , m_window(window) {
    // Not the default output, so the global filter keeps it from clients.
    m_output = new QWaylandQuickOutput(compositor, window);
    m_output->setParent(this);
    m_output->setSizeFollowsWindow(true);
    // At the frame's start, as the primary screen's (WaylandCompositor's
    // present pipeline). The GUI thread is blocked in the sync.
    m_output->setAutomaticFrameCallback(false);
    connect(
        window, &QQuickWindow::beforeSynchronizing, this,
        [output = m_output] {
            output->frameStarted();
            output->sendFrameCallbacks();
        },
        Qt::DirectConnection);

    // As the primary window's: an update asked for while a frame is in flight
    // runs at its swap, or the sync would block the GUI thread, and with it
    // the primary screen, until the flip.
    connect(
        window, &QQuickWindow::afterSynchronizing, this,
        [this] { m_frameBusySince.storeRelaxed(monotonicUs()); }, Qt::DirectConnection);
    connect(
        window, &QQuickWindow::frameSwapped, this,
        [this] {
            m_frameBusySince.storeRelaxed(-1);
            QMetaObject::invokeMethod(this, &CompanionScreen::releaseHeldUpdate,
                                      Qt::QueuedConnection);
        },
        Qt::DirectConnection);
    m_heldUpdateTimer.setSingleShot(true);
    m_heldUpdateTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_heldUpdateTimer, &QTimer::timeout, this, &CompanionScreen::releaseHeldUpdate);
    window->installEventFilter(this);

    // Queued: QQuickWindow resets the content item's size on every resize.
    connect(
        window, &QWindow::widthChanged, this, [this] { setRotation(m_rotation); },
        Qt::QueuedConnection);
    connect(
        window, &QWindow::heightChanged, this, [this] { setRotation(m_rotation); },
        Qt::QueuedConnection);

    m_sleepTimer.setSingleShot(true);
    connect(&m_sleepTimer, &QTimer::timeout, this, &CompanionScreen::sleep);
    m_power.setMaxThreadCount(1);

    if (auto *ni = QGuiApplication::platformNativeInterface();
        ni && QGuiApplication::platformName() == QLatin1String("eglfs")) {
        const auto fd = ni->nativeResourceForIntegration(QByteArrayLiteral("dri_fd"));
        const auto crtc =
            ni->nativeResourceForScreen(QByteArrayLiteral("dri_crtcid"), window->screen());
        m_fd   = fd ? int(reinterpret_cast<qintptr>(fd)) : -1;
        m_crtc = uint32_t(reinterpret_cast<qintptr>(crtc));
    }
    m_powersDown = marathon::device::profile().doze_dpms;
    if (m_fd >= 0 && m_crtc) {
        drmSetClientCap(m_fd, DRM_CLIENT_CAP_ATOMIC, 1);
        drmModeObjectProperties *all =
            drmModeObjectGetProperties(m_fd, m_crtc, DRM_MODE_OBJECT_CRTC);
        for (uint32_t i = 0; all && i < all->count_props && !m_activeProperty; ++i) {
            drmModePropertyRes *property = drmModeGetProperty(m_fd, all->props[i]);
            if (property && std::strcmp(property->name, "ACTIVE") == 0)
                m_activeProperty = property->prop_id;
            drmModeFreeProperty(property);
        }
        drmModeFreeObjectProperties(all);
        if (m_activeProperty)
            watchFlips(window, m_fd, m_crtc, m_activeProperty, this);
    }
    qInfo() << "[CompanionScreen]" << window->screen()->name() << window->size() << "crtc"
            << m_crtc;
    // The console or the boot splash is still on it.
    if (!window->isVisible())
        setPower(false);
}

bool CompanionScreen::shows(const QWaylandSurface *surface) const {
    const QList<QWaylandView *> views = surface->views();
    return std::any_of(views.cbegin(), views.cend(),
                       [this](const QWaylandView *view) { return view->output() == m_output; });
}

CompanionScreen::~CompanionScreen() {
    m_power.waitForDone();
}

void CompanionScreen::setActive(bool active) {
    if (!m_window || active == m_active)
        return;
    m_active = active;
    if (!active) {
        sleepSoon();
        return;
    }
    m_sleepTimer.stop();
    if (!m_window->isVisible())
        setPower(true);
}

void CompanionScreen::setDisplayOff(bool off) {
    m_displayOff = off;
    if (off && !m_active)
        sleepSoon();
}

// Two vblanks at the least, for the black frame to be the one scanned out.
void CompanionScreen::sleepSoon() {
    if (m_window && m_window->isVisible())
        m_sleepTimer.start(m_displayOff ? 100 : 5000);
}

void CompanionScreen::setRotation(int rotation) {
    m_rotation = rotation;
    if (m_window)
        turnScene(m_window, rotation);
}

void CompanionScreen::sleep() {
    if (m_active || !m_window)
        return;
    m_window->setVisible(false);
    m_window->releaseResources();
    setPower(false);
}

void CompanionScreen::setPower(bool on) {
    m_power.start([this, on] {
        // A CRTC without a mode takes no ACTIVE: Qt sets both on the window's
        // first flip. Off for that one is a mode the boot left on it.
        drmModeCrtc *crtc =
            m_activeProperty && m_powersDown ? drmModeGetCrtc(m_fd, m_crtc) : nullptr;
        const bool modes = crtc && crtc->mode_valid;
        drmModeFreeCrtc(crtc);
        if (modes) {
            drmModeAtomicReq *request = drmModeAtomicAlloc();
            drmModeAtomicAddProperty(request, m_crtc, m_activeProperty, on ? 1 : 0);
            const int failed =
                drmModeAtomicCommit(m_fd, request, DRM_MODE_ATOMIC_ALLOW_MODESET, nullptr);
            drmModeAtomicFree(request);
            if (failed)
                qWarning() << "[CompanionScreen] display" << (on ? "on" : "off")
                           << "failed:" << std::strerror(-failed);
        }
        // The window only after its CRTC: a flip onto a stopped one fails.
        if (on)
            QMetaObject::invokeMethod(
                this,
                [this] {
                    if (m_window && m_active)
                        m_window->setVisible(true);
                    else
                        setPower(false);
                },
                Qt::QueuedConnection);
    });
}

void CompanionScreen::releaseHeldUpdate() {
    if (!std::exchange(m_updateHeld, false) || !m_window)
        return;
    m_heldUpdateTimer.stop();
    QCoreApplication::postEvent(m_window, new QEvent(QEvent::UpdateRequest));
}

bool CompanionScreen::eventFilter(QObject *watched, QEvent *event) {
    const qreal hz = m_window ? m_window->screen()->refreshRate() : 0;
    if (watched != m_window || event->type() != QEvent::UpdateRequest || hz <= 0)
        return QObject::eventFilter(watched, event);
    // A frame that rendered nothing never swaps: hold for 1.5 periods at most.
    const qint64 since = m_frameBusySince.loadRelaxed();
    const qint64 limit = qint64(1.5e6 / hz);
    const qint64 busy  = since < 0 ? limit : monotonicUs() - since;
    if (busy >= limit)
        return false;
    m_updateHeld = true;
    if (!m_heldUpdateTimer.isActive())
        m_heldUpdateTimer.start(int((limit - busy) / 1000) + 1);
    return true;
}
