#include <QTest>

#include "managers/clientkeyboardrect.h"

// What a text-input v2 client hears in input_panel_state: Qt's compositor
// intersects the reported keyboard rect with the focused item on screen and
// moves it to the item's top-left (qwaylandtextinput.cpp, sendInputPanelState).
static QRectF panelState(const QRectF &reported, const QRectF &item, const QTransform &toWindow) {
    const QRectF onScreen = toWindow.mapRect(item);
    return onScreen.intersected(reported).translated(-onScreen.topLeft());
}

class TestClientKeyboardRect : public QObject {
    Q_OBJECT

  private slots:
    // The shell's own apps are drawn at 1: what they hear is unchanged.
    void test_anUnscaledItemHearsTheKeyboardAsItIs() {
        const QRectF     keyboard(0, 500, 400, 300);
        const QRectF     item(0, 0, 400, 772);
        const QTransform below = QTransform::fromTranslate(0, 28);
        QCOMPARE(clientKeyboardRect(keyboard, item, below), keyboard);
        QCOMPARE(panelState(clientKeyboardRect(keyboard, item, below), item, below),
                 QRectF(0, 472, 400, 300));
    }

    // A native client at scale 2 draws a 200 x 386 surface that the shell
    // shows 400 x 772 below the status bar. The keyboard covers the bottom
    // 300 window pixels, which are its bottom 150 surface pixels.
    void test_aScaledClientHearsTheKeyboardInItsOwnPixels() {
        const QRectF     keyboard(0, 500, 400, 300);
        const QRectF     item(0, 0, 200, 386);
        const QTransform toWindow = QTransform::fromScale(2, 2) * QTransform::fromTranslate(0, 28);
        QCOMPARE(panelState(clientKeyboardRect(keyboard, item, toWindow), item, toWindow),
                 QRectF(0, 236, 200, 150));
    }

    void test_aFractionalScaleKeepsTheEdgeWhereItIs() {
        const QRectF     keyboard(0, 1300, 1080, 940);
        const QRectF     item(0, 0, 720, 1450);
        const QTransform toWindow =
            QTransform::fromScale(1.5, 1.5) * QTransform::fromTranslate(0, 60);
        const QRectF heard =
            panelState(clientKeyboardRect(keyboard, item, toWindow), item, toWindow);
        QCOMPARE(heard.top(), (1300.0 - 60.0) / 1.5);
        QCOMPARE(heard.bottom(), item.bottom());
        QCOMPARE(heard.width(), item.width());
    }

    void test_aHiddenOrDistantKeyboardCoversNothing() {
        const QRectF     item(0, 0, 200, 386);
        const QTransform toWindow = QTransform::fromScale(2, 2);
        QVERIFY(clientKeyboardRect(QRectF(), item, toWindow).isEmpty());
        QVERIFY(clientKeyboardRect(QRectF(0, 900, 400, 300), item, toWindow).isEmpty());
        QVERIFY(clientKeyboardRect(QRectF(0, 500, 400, 300), item, QTransform::fromScale(0, 0))
                    .isEmpty());
    }
};

QTEST_MAIN(TestClientKeyboardRect)
#include "test_clientkeyboardrect.moc"
