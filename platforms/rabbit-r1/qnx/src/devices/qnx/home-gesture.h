#pragma once
#include <QMouseEvent>
#include <QQuickWindow>
#include <QCoreApplication>
#include <QVariant>

// The R1 controller can report its first contact well inside the glass.
// Hold only edge contacts until the motion distinguishes a key from Home.
class HomeGesture final : public QObject {
    QQuickWindow *window;
    QPointF start, last;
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
            pending = swiped = false;
            page = window->property("page").toString();
            if (!allowed() || mouse->button()!=Qt::LeftButton) return false;
            landscape = window->property("typingTurn").toBool();
            const qreal edge = landscape ? window->width()-pos.x() : window->height()-pos.y();
            top = (landscape ? pos.x() : pos.y()) <= 70;
            if (!top && (page.isEmpty() || edge < 0 || edge > 96)) return false;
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
