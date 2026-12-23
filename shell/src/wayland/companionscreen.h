#ifndef COMPANIONSCREEN_H
#define COMPANIONSCREEN_H

#include <QAtomicInteger>
#include <QObject>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <cstdint>

class QQuickWindow;
class QWaylandCompositor;
class QWaylandQuickOutput;
class QWaylandSurface;

// A phone's second panel (the Surface Duo's left one): a window of the shell
// on it, the output its app surfaces are drawn for, and its power. To clients
// there is still one wl_output, the primary screen's.
class CompanionScreen : public QObject {
    Q_OBJECT

  public:
    CompanionScreen(QWaylandCompositor *compositor, QQuickWindow *window,
                    QObject *parent = nullptr);
    ~CompanionScreen() override;

    QQuickWindow *window() const {
        return m_window;
    }
    // A view of the surface is on this panel.
    bool shows(const QWaylandSurface *surface) const;
    // In use, the panel is lit and its window shown. Out of use the scene has
    // hidden what was in the window, which leaves it black; the panel stays on
    // for a few seconds, as Quick Settings and a search only interrupt, and
    // then powers down.
    void setActive(bool active);
    // The phone's display is off: power down as soon as the black frame is out.
    void setDisplayOff(bool off);
    // Turns the scene clockwise with the primary screen's.
    void setRotation(int rotation);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    void sleep();
    void sleepSoon();
    void releaseHeldUpdate();
    // The panel's own delays make this take 100 to 500 ms: not on the GUI thread.
    void                   setPower(bool on);

    QPointer<QQuickWindow> m_window;
    QWaylandQuickOutput   *m_output = nullptr;
    QTimer                 m_sleepTimer;
    QTimer                 m_heldUpdateTimer;
    QThreadPool            m_power;
    QAtomicInteger<qint64> m_frameBusySince{-1};
    bool                   m_updateHeld     = false;
    bool                   m_active         = false;
    bool                   m_displayOff     = false;
    bool                   m_powersDown     = true;
    int                    m_rotation       = 0;
    int                    m_fd             = -1;
    uint32_t               m_crtc           = 0;
    uint32_t               m_activeProperty = 0;
};

#endif
