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
    QQuickWindow        *window;
    QPointF              start, last;
    QPointer<QQuickItem> document;
    bool                 panning = false;
    QString              page;
    bool top = false, pending = false, replay = false, landscape = false, swiped = false;
    bool allowed() const {
        return !window->property("quickOpen").toBool() && !window->property("locked").toBool() &&
            !(window->property("powerState").toInt() & 15) &&
            !window->property("alertShown").toBool();
    }
    bool liveKey = false;
    void cancelKey() {
        if (!liveKey)
            return;
        liveKey = false;
        replay  = true;
        const QPointF outside(-100, -100);
        for (auto type : {QEvent::MouseMove, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, outside, outside, outside,
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseMove ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
            QCoreApplication::sendEvent(window, &e);
        }
        replay = false;
    }
    void tap() {
        replay = true;
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, start, start, start, Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
            QCoreApplication::sendEvent(window, &e);
        }
        replay = false;
    }

  public:
    explicit HomeGesture(QQuickWindow *win)
        : QObject(win)
        , window(win) {
        win->installEventFilter(this);
    }
    bool eventFilter(QObject *, QEvent *event) override {
        const auto type = event->type();
        if (replay ||
            (type != QEvent::MouseButtonPress && type != QEvent::MouseMove &&
             type != QEvent::MouseButtonRelease))
            return false;
        auto      *mouse = static_cast<QMouseEvent *>(event);
        const auto pos   = mouse->position();
        if (type == QEvent::MouseButtonPress) {
            cancelKey();
            pending = swiped = panning = false;
            document.clear();
            page = window->property("page").toString();
            if (!allowed() || mouse->button() != Qt::LeftButton)
                return false;
            landscape        = window->property("typingTurn").toBool();
            const qreal edge = landscape ? window->width() - pos.x() : window->height() - pos.y();
            top              = (landscape ? pos.x() : pos.y()) <= 70;
            // Let the document receive drags up to the Home indicator.
            // Keep the larger swipe area over Calculator's bottom keys.
            // The rotated keyboard ends 16 px from the edge. Its keys need
            // the original press immediately for hold-to-delete and cancellation.
            // In a full-screen photo, reserve only the Home strip so photo drags reach Gallery.
            const bool  galleryPhoto = page == "Gallery" && window->property("preview").toInt() > 0;
            const qreal bottom       = galleryPhoto ? qMax(16, window->property("margin").toInt()) :
                !landscape && page == "Browser"     ? 16 :
                                                      96;
            if (!top && edge > bottom && page == "Browser") {
                auto *view = window->property("browserDocument").value<QQuickItem *>();
                if (view && view->isVisible() && view->contains(view->mapFromScene(pos)))
                    document = view;
            }
            if (!document && !top && (page.isEmpty() || edge < 0 || edge > bottom))
                return false;
            start = last = pos;
            pending      = true;
            liveKey      = landscape && !top && edge > 16;
            return !liveKey;
        }
        if (!pending)
            return false;
        if (!allowed() || page != window->property("page").toString() ||
            landscape != window->property("typingTurn").toBool() || pos.x() < 0 || pos.y() < 0 ||
            pos.x() >= window->width() || pos.y() >= window->height()) {
            pending = false;
            cancelKey();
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
                QMetaObject::invokeMethod(document.data(), "pan",
                                          Q_ARG(QVariant, QVariant(last.y() - pos.y())));
                last = pos;
            }
            if (type == QEvent::MouseButtonRelease) {
                pending = false;
                document.clear();
                if (!panning && qAbs(motion.x()) < 12 && qAbs(motion.y()) < 12)
                    tap();
            }
            return true;
        }
        last              = pos;
        const auto  d     = start - last;
        const qreal rise  = landscape ? d.x() : d.y();
        const qreal drift = landscape ? d.y() : d.x();
        if ((top ? -rise : rise) >= 42 && qAbs(rise) > 1.35 * qAbs(drift))
            swiped = true;
        if (swiped)
            cancelKey();
        if (liveKey) {
            if (type == QEvent::MouseButtonRelease)
                pending = liveKey = false;
            return false;
        }
        if (type == QEvent::MouseButtonRelease) {
            pending = false;
            if (swiped)
                QMetaObject::invokeMethod(window, top ? "showQuick" : "goHome");
            else {
                // Keep the thin Home strip strict. Allow normal thumb movement
                // over the larger buttons intercepted by the edge recognizer.
                const bool strip = !top &&
                    (landscape ? window->width() - start.x() : window->height() - start.y()) <= 16;
                const int tolerance = strip ? 18 : 25;
                if (qAbs(d.x()) < tolerance && qAbs(d.y()) < tolerance)
                    tap();
            }
        }
        return true;
    }
};
