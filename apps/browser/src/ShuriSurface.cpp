#include "react-native-qnx/fabric/QtQuickMountingLayer.h"
#include "react-native-qnx/fabric/QtTouchDispatcher.h"
#include "react-native-qnx/fabric/ShadowViewMutationAdapter.h"
#include "react-native-qnx/runtime/QtReactHost.h"
#include "react-native-qnx/views/QtQuickItemFactory.h"
#include <QFile>
#include <QCoreApplication>
#include <QEvent>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantMap>
#include <QTimer>
#include <QSize>
#include <stdexcept>
#include <memory>

namespace {
    namespace jsi           = facebook::jsi;
    constexpr int surfaceId = 11;
    class BrowserBar final : public QObject {
        QPointer<QQuickWindow> window;
        QPointer<QQuickItem>   surface;
        QVariantMap            lastModel;
        QSize                  dimensions;
        bool                   resizeQueued = false, dispatching = false;
        void                   refreshInput() {
            if (!window || !surface)
                return;
            const bool active = surface->isVisible() && surface->isEnabled() &&
                surface->width() >= 220 && surface->height() >= 44;
            if (dispatching == active)
                return;
            dispatching = active;
            if (active)
                window->installEventFilter(&touch);
            else {
                window->removeEventFilter(&touch);
                // Cancel mouse, pen and touch captures in this dispatcher only.
                // Sending UngrabMouse to the window also disturbs the native editor
                // and leaves the dispatcher's active touch points alive.
                QObject receiver;
                receiver.installEventFilter(&touch);
                QEvent cancel(QEvent::WindowDeactivate);
                QCoreApplication::sendEvent(&receiver, &cancel);
            }
        }
        void requestResize() {
            refreshInput();
            if (resizeQueued)
                return;
            resizeQueued = true;
            QTimer::singleShot(0, this, [this] {
                resizeQueued = false;
                if (!surface || !window || !started || surface->width() < 220 ||
                    surface->height() < 44)
                    return;
                const QSize size(qRound(surface->width()), qRound(surface->height()));
                if (size == dimensions)
                    return;
                dimensions = size;
                host->resizeSurface(surfaceId, size.width(), size.height());
                host->setWindowSize(size.width(), size.height(), window->devicePixelRatio());
                update(lastModel);
            });
        }
        rnqnx::views::QtQuickItemFactory             factory;
        rnqnx::fabric::QtQuickMountingLayer          layer;
        rnqnx::fabric::ShadowViewMutationAdapter     adapter;
        rnqnx::fabric::QtTouchDispatcher             touch;
        std::unique_ptr<rnqnx::runtime::QtReactHost> host;
        bool                                         started = false;

      public:
        BrowserBar(QQuickItem &root, QQmlEngine &engine)
            : QObject(&root)
            , window(root.window())
            , surface(&root)
            , factory(engine)
            , layer(factory, root, surfaceId)
            , adapter(layer)
            , touch(layer, root, true) {
            factory.registerType(QStringLiteral("View"), QByteArray(R"QML(import QtQuick
Item {
    id: view
    property real radius: 0
    property color backgroundColor: "transparent"
    property color borderColor: "transparent"
    property real borderWidth: 0
    Rectangle {
        anchors.fill: parent
        color: view.backgroundColor
        radius: view.radius
        border.width: view.borderWidth
        border.color: view.borderColor
    }
})QML"));
            factory.registerType(QStringLiteral("Text"),
                                 QByteArray("import QtQuick\nText { textFormat: Text.PlainText }"));
            factory.registerType(QStringLiteral("Image"), QByteArray(R"QML(import QtQuick
Image {
    property var bridge: null
    property string loadingSource: ""
    onStatusChanged: if (bridge) bridge.notify()
})QML"));
            // Sheet uses the RN ScrollView primitive. The mounting layer parents
            // its children to contentItem and supplies the measured content size.
            factory.registerType(QStringLiteral("ScrollView"), QByteArray(R"QML(import QtQuick
Flickable {
    id: viewport
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    property color backgroundColor: "transparent"
    Rectangle { parent: viewport; anchors.fill: parent; z: -1; color: viewport.backgroundColor }
})QML"));
            adapter.mapComponent(QStringLiteral("ScrollView"), QStringLiteral("ScrollView"));
            adapter.mapComponent(QStringLiteral("Image"), QStringLiteral("Image"));
            adapter.mapComponent(QStringLiteral("View"), QStringLiteral("View"));
            adapter.mapComponent(QStringLiteral("Paragraph"), QStringLiteral("Text"));
            adapter.setTouchDispatcher(&touch);
            host = std::make_unique<rnqnx::runtime::QtReactHost>(adapter);
            host->delegate().setTouchDispatcher(&touch);
            host->installTurboModuleBinding();
            host->installComponentProvider();
            host->installPlatformConstants();
            host->installTimers();
            QFile bundle(QStringLiteral(":/shuri/MarathonBrowser.hbc"));
            if (!window || !bundle.open(QIODevice::ReadOnly) || bundle.size() <= 0 ||
                bundle.size() > 2097152)
                throw std::runtime_error("Marathon browser bundle unavailable");
            auto &rt       = host->runtime();
            auto  dispatch = jsi::Function::createFromHostFunction(
                rt, jsi::PropNameID::forAscii(rt, "marathonBrowserAction"), 2,
                [item = QPointer<QQuickItem>(&root)](jsi::Runtime     &runtime, const jsi::Value &,
                                                     const jsi::Value *args, size_t count) {
                    if (item && count == 2 && args[0].isString() && args[1].isNumber()) {
                        const auto name =
                            QString::fromStdString(args[0].asString(runtime).utf8(runtime));
                        bool      panelOk = false;
                        const int panel   = name.startsWith(QStringLiteral("panelPick:")) ?
                            name.mid(10).toInt(&panelOk) :
                            name.startsWith(QStringLiteral("panelRemove:")) ?
                            name.mid(12).toInt(&panelOk) :
                            -1;
                        if (name == "submitAddress" || name == "previewMatch" ||
                            name == "acceptMatch" || name == "cancelMatch" ||
                            name == "recoverPage" || name == "google" || name == "youtube" ||
                            name == "figma" || name == "mobbin" || name == "address" ||
                            name == "history" || name == "bookmarks" || name == "newTab" ||
                            name == "tabs" || name == "more" || name == "panelClose" ||
                            (panelOk && panel >= 0 && panel < 32))
                            QMetaObject::invokeMethod(
                                item, "browserAction", Qt::QueuedConnection,
                                Q_ARG(QVariant, QVariant(name)),
                                Q_ARG(QVariant, QVariant(args[1].asNumber())));
                    }
                    return jsi::Value::undefined();
                });
            rt.global().setProperty(rt, "marathonBrowserAction", std::move(dispatch));
            if (!host->evaluate(bundle.readAll().toStdString(), bundle.fileName().toStdString()))
                throw std::runtime_error(host->lastError().toStdString());
            host->startSurface(surfaceId, "MarathonBrowser", root.width(), root.height());
            started = true;
            host->setWindowSize(root.width(), root.height(), window->devicePixelRatio());
            dimensions = QSize(qRound(root.width()), qRound(root.height()));
            connect(&root, &QQuickItem::widthChanged, this, &BrowserBar::requestResize);
            connect(&root, &QQuickItem::heightChanged, this, &BrowserBar::requestResize);
            connect(&root, &QQuickItem::visibleChanged, this, &BrowserBar::refreshInput);
            connect(&root, &QQuickItem::enabledChanged, this, &BrowserBar::refreshInput);
            refreshInput();
        }
        void update(const QVariantMap &snapshot) {
            lastModel = snapshot;
            // Updates enter through the framework scheduler so the Fabric
            // transaction and React effects are flushed after the JSI call.
            host->taskQueue()->runSync([&] {
                auto &rt    = host->runtime();
                auto  model = jsi::Object(rt);
                for (auto key : {"dark", "switchTab", "start"})
                    model.setProperty(rt, key, snapshot.value(QString::fromLatin1(key)).toBool());
                for (auto key : {"startFocus", "tabCount", "recoveryKind", "submitKind",
                                 "matchCount", "matchPosition", "revision"})
                    model.setProperty(rt, key, snapshot.value(QString::fromLatin1(key)).toInt());
                model.setProperty(
                    rt, "panelJson",
                    jsi::String::createFromUtf8(
                        rt, snapshot.value(QStringLiteral("panelJson")).toString().toStdString()));
                model.setProperty(rt, "width", dimensions.width());
                model.setProperty(rt, "height", dimensions.height());
                rt.global()
                    .getPropertyAsFunction(rt, "marathonUpdateBrowser")
                    .call(rt, std::move(model));
                rt.drainMicrotasks();
            });
        }
        ~BrowserBar() override {
            if (window)
                window->removeEventFilter(&touch);
            if (started)
                host->stopSurface(surfaceId);
            host.reset();
        }
    };
}
QObject *mountMarathonBrowser(QQuickItem *root) {
    if (!root || !qmlEngine(root) || !root->window() || root->width() < 220 || root->height() < 44)
        return nullptr;
    try {
        return new BrowserBar(*root, *qmlEngine(root));
    } catch (const std::exception &error) {
        qWarning("Marathon browser could not mount: %s", error.what());
        return nullptr;
    }
}
void releaseMarathonBrowser(QObject *bar) {
    delete dynamic_cast<BrowserBar *>(bar);
}
bool syncMarathonBrowser(QObject *bar, const QVariantMap &model) {
    if (!dynamic_cast<BrowserBar *>(bar))
        return false;
    try {
        static_cast<BrowserBar *>(bar)->update(model);
        return true;
    } catch (const std::exception &error) {
        qWarning("Marathon browser update failed: %s", error.what());
        return false;
    }
}
