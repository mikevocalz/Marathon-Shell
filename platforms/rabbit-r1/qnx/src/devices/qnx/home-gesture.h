#pragma once
#include <QMouseEvent>
#include <QQuickWindow>
#include <QQuickItem>
#include <QPointer>
#include <QCoreApplication>
#include <QVariant>

// The R1 controller can report its first contact well inside the glass.
// Hold only edge contacts until the motion distinguishes a key from Home.
class HomeGesture final : public QObject {
    QQuickWindow *window;
    QPointF start, last;
    QPointer<QQuickItem> document;
    bool panning = false;
    QString page;
    bool top = false, pending = false, replay = false, landscape = false, swiped = false;
    bool allowed() const {
        return !window->property("quickOpen").toBool()
            && !window->property("locked").toBool()
            && !(window->property("powerState").toInt() & 15)
            && !window->property("alertShown").toBool();
    }
    void tap() {
        replay = true;
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, start, start, start, Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &e);
        }
        replay = false;
    }
public:
    explicit HomeGesture(QQuickWindow *win) : QObject(win), window(win) {
        win->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *event) override {
        const auto type = event->type();
        if (replay || (type != QEvent::MouseButtonPress && type != QEvent::MouseMove
                       && type != QEvent::MouseButtonRelease)) return false;
        auto *mouse = static_cast<QMouseEvent *>(event);
        const auto pos = mouse->position();
        if (type == QEvent::MouseButtonPress) {
            pending = swiped = panning = false;
            document.clear();
            page = window->property("page").toString();
            if (!allowed() || mouse->button()!=Qt::LeftButton) return false;
            landscape = window->property("typingTurn").toBool();
            const qreal edge = landscape ? window->width()-pos.x() : window->height()-pos.y();
            top = (landscape ? pos.x() : pos.y()) <= 70;
            // Let the document receive drags up to the Home indicator.
            // Keep the larger swipe area over Calculator's bottom keys.
            const qreal bottom = page == "Browser" && !landscape ? 24 : 96;
            if (!top && edge > bottom && page == "Browser") {
                auto *view = window->property("browserDocument").value<QQuickItem *>();
                if (view && view->isVisible() && view->contains(view->mapFromScene(pos)))
                    document = view;
            }
            if (!document && !top && (page.isEmpty() || edge < 0 || edge > bottom)) return false;
            start = last = pos;
            pending = true;
            return true;
        }
        if (!pending) return false;
        if (!allowed() || page != window->property("page").toString() ||
            landscape != window->property("typingTurn").toBool() ||
            pos.x()<0 || pos.y()<0 || pos.x()>=window->width() || pos.y()>=window->height()) {
            pending = false;
            return true;
        }
        // R1 reports a sequence of absolute contacts. Convert movement to
        // pixel deltas while preserving a stationary press for links and JS.
        if (document) {
            if (document != window->property("browserDocument").value<QQuickItem *>()) {
                pending = false;
                return true;
            }
            const auto motion = start - pos;
            if (!panning && qAbs(motion.y()) >= 12 && qAbs(motion.y()) > qAbs(motion.x()))
                panning = true;
            if (panning && last.y() != pos.y()) {
                QMetaObject::invokeMethod(document.data(), "pan", Q_ARG(QVariant, QVariant(last.y()-pos.y())));
                last = pos;
            }
            if (type == QEvent::MouseButtonRelease) {
                pending = false;
                document.clear();
                if (!panning && qAbs(motion.x()) < 12 && qAbs(motion.y()) < 12) tap();
            }
            return true;
        }
        last = pos;
        const auto d = start - last;
        const qreal rise = landscape ? d.x() : d.y();
        const qreal drift = landscape ? d.y() : d.x();
        if ((top ? -rise : rise) >= 42 && qAbs(rise) > 1.35*qAbs(drift)) swiped = true;
        if (type == QEvent::MouseButtonRelease) {
            pending = false;
            if (swiped) QMetaObject::invokeMethod(window, top ? "showQuick" : "goHome");
            else if (qAbs(d.x()) < 18 && qAbs(d.y()) < 18) tap();
        }
        return true;
    }
};
