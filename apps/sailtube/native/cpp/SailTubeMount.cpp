// Runs the SailTube bundle in its own React Native runtime inside a Qt Quick
// item. Built with react-native-qnx's exact Fabric ABI; the shell sees only
// SailTubeMount.h.
#include "SailTubeMount.h"
#include "SailTubeBackend.hpp"

#include "QnxNitroRuntime.hpp"
#include "QtNitroDispatcher.hpp"
#include "react-native-qnx/fabric/QtQuickMountingLayer.h"
#include "react-native-qnx/fabric/QtTouchDispatcher.h"
#include "react-native-qnx/fabric/ShadowViewMutationAdapter.h"
#include "react-native-qnx/runtime/QtReactHost.h"
#include "react-native-qnx/views/QtQuickItemFactory.h"
#include "react-native-qnx/views/QtTextInputQml.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <memory>
#include <stdexcept>

namespace sailtube {
    namespace {
        constexpr int surfaceId = 21;
        /** bundle.cjs fails above this size too. */
        constexpr qint64      bundleLimit  = 2621440;
        constexpr int         smallestSide = 220;

        constexpr const char *viewQml   = R"QML(import QtQuick
Item {
    id: view
    clip: true
    property real radius: 0
    property real topLeftRadius: 0
    property real topRightRadius: 0
    property real bottomRightRadius: 0
    property real bottomLeftRadius: 0
    property bool usePerCornerRadius: false
    property color backgroundColor: "transparent"
    property color borderColor: "transparent"
    property real borderWidth: 0
    Rectangle {
        anchors.fill: parent
        color: view.backgroundColor
        topLeftRadius: view.usePerCornerRadius ? view.topLeftRadius : view.radius
        topRightRadius: view.usePerCornerRadius ? view.topRightRadius : view.radius
        bottomRightRadius: view.usePerCornerRadius ? view.bottomRightRadius : view.radius
        bottomLeftRadius: view.usePerCornerRadius ? view.bottomLeftRadius : view.radius
        border.width: view.borderWidth
        border.color: view.borderColor
    }
})QML";
        constexpr const char *imageQml  = R"QML(import QtQuick
Image {
    property var bridge: null
    property string loadingSource: ""
    asynchronous: true
    onStatusChanged: if (bridge) bridge.notify()
})QML";
        constexpr const char *scrollQml = R"QML(import QtQuick
Flickable {
    id: viewport
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    property color backgroundColor: "transparent"
    Rectangle { parent: viewport; anchors.fill: parent; z: -1; color: viewport.backgroundColor }
})QML";

        class MountedApp final : public App {
            // The video is behind the React views, so its item is made first.
            // Members go in reverse: the runtime before what it calls into.
            QPointer<QQuickWindow>                         window;
            QPointer<QQuickItem>                           root;
            PlaybackEngine                                 engine;
            HttpClient                                     http;
            rnqnx::views::QtQuickItemFactory               factory;
            rnqnx::fabric::QtQuickMountingLayer            layer;
            rnqnx::fabric::ShadowViewMutationAdapter       adapter;
            rnqnx::fabric::QtTouchDispatcher               touch;
            std::shared_ptr<rnqnx::nitro::SailTubeBackend> backend;
            std::unique_ptr<rnqnx::runtime::QtReactHost>   host;
            QPointer<QQuickItem>                           editor;
            QSize                                          dimensions;
            bool resizeQueued = false, dispatching = false, foreground = true, started = false;

            void refreshTouch() {
                const bool wanted = foreground && root && root->isVisible() && root->isEnabled();
                if (!window || dispatching == wanted)
                    return;
                dispatching = wanted;
                if (wanted) {
                    window->installEventFilter(&touch);
                    return;
                }
                window->removeEventFilter(&touch);
                // Cancels touches this dispatcher holds, and only those.
                QObject receiver;
                receiver.installEventFilter(&touch);
                QEvent cancel(QEvent::WindowDeactivate);
                QCoreApplication::sendEvent(&receiver, &cancel);
            }
            void refreshEditor() {
                QQuickItem *next = window ? window->activeFocusItem() : nullptr;
                // Only a text field inside this app, which the shell's
                // keyboard can edit through insert() and remove().
                if (!foreground || !next || !root || !root->isAncestorOf(next) ||
                    !next->inherits("QQuickTextInput"))
                    next = nullptr;
                if (editor == next)
                    return;
                editor = next;
                Q_EMIT editTargetChanged();
            }
            void requestResize() {
                if (resizeQueued)
                    return;
                resizeQueued = true;
                QTimer::singleShot(0, this, [this] {
                    resizeQueued = false;
                    if (!root || !window || root->width() < smallestSide ||
                        root->height() < smallestSide)
                        return;
                    const QSize size(qRound(root->width()), qRound(root->height()));
                    if (size == dimensions)
                        return;
                    dimensions = size;
                    host->resizeSurface(surfaceId, size.width(), size.height());
                    host->setWindowSize(size.width(), size.height(), window->devicePixelRatio());
                });
            }

          public:
            MountedApp(QQuickItem &item, QQmlEngine &qml, const MountOptions &options)
                : App(&item)
                , window(item.window())
                , root(&item)
                , engine(&item, {options.port, options.allowInsecure})
                , http(nullptr, options.allowInsecure)
                , factory(qml)
                , layer(factory, item, surfaceId)
                , adapter(layer)
                , touch(layer, item, true) {
                QFile bundle(options.bundle);
                if (!bundle.open(QIODevice::ReadOnly) || bundle.size() <= 0 ||
                    bundle.size() > bundleLimit)
                    throw std::runtime_error("the app bundle is missing or too large");
                factory.registerType(QStringLiteral("View"), QByteArray(viewQml));
                factory.registerType(
                    QStringLiteral("Text"),
                    QByteArray("import QtQuick\nText { textFormat: Text.PlainText }"));
                factory.registerType(QStringLiteral("Image"), QByteArray(imageQml));
                factory.registerType(QStringLiteral("ScrollView"), QByteArray(scrollQml));
                factory.registerType(QStringLiteral("TextInput"),
                                     QByteArray(rnqnx::views::textInputQml()));
                for (const char *name : {"View", "Image", "ScrollView", "TextInput"})
                    adapter.mapComponent(QString::fromLatin1(name), QString::fromLatin1(name));
                adapter.mapComponent(QStringLiteral("Paragraph"), QStringLiteral("Text"));
                adapter.setTouchDispatcher(&touch);

                host = std::make_unique<rnqnx::runtime::QtReactHost>(adapter);
                host->delegate().setTouchDispatcher(&touch);
                const auto dispatcher =
                    std::make_shared<rnqnx::nitro::QtNitroDispatcher>(host->taskQueue());
                rnqnx::nitro::SailTubeBackend::registerClasses();
                rnqnx::nitro::installQnxNitroRuntime(host->runtime(), dispatcher);
                backend = std::make_shared<rnqnx::nitro::SailTubeBackend>(dispatcher, engine, http);
                rnqnx::nitro::SailTubeBackend::activate(backend);
                host->addTeardownHook([held = backend] { held->teardown(); });
                host->installTurboModuleBinding();
                host->installComponentProvider();
                host->installPlatformConstants();
                host->installTimers();
                if (!host->evaluate(bundle.readAll().toStdString(),
                                    bundle.fileName().toStdString()))
                    throw std::runtime_error(host->lastError().toStdString());
                dimensions = QSize(qRound(item.width()), qRound(item.height()));
                host->setWindowSize(dimensions.width(), dimensions.height(),
                                    window->devicePixelRatio());
                host->startSurface(surfaceId, "SailTube", dimensions.width(), dimensions.height());
                started = true;

                connect(&item, &QQuickItem::widthChanged, this, &MountedApp::requestResize);
                connect(&item, &QQuickItem::heightChanged, this, &MountedApp::requestResize);
                connect(&item, &QQuickItem::visibleChanged, this, &MountedApp::refreshTouch);
                connect(&item, &QQuickItem::enabledChanged, this, &MountedApp::refreshTouch);
                connect(window, &QQuickWindow::activeFocusItemChanged, this,
                        &MountedApp::refreshEditor);
                engine.onShowing = [this] { Q_EMIT showingVideoChanged(); };
                refreshTouch();
            }
            ~MountedApp() override {
                engine.onShowing = {};
                if (window) {
                    window->disconnect(this);
                    window->removeEventFilter(&touch);
                }
                if (started)
                    host->stopSurface(surfaceId);
                host.reset();
                // A constructor that threw never ran the host's teardown hook.
                if (backend)
                    backend->teardown();
            }
            void sendInput(const QString &kind, int steps) override {
                backend->sendInput(kind.toStdString(), steps);
            }
            void setForeground(bool visible) override {
                foreground = visible;
                engine.setForeground(visible);
                refreshTouch();
                refreshEditor();
            }
            QQuickItem *editTarget() const override {
                return editor;
            }
            bool showingVideo() const override {
                return engine.showing();
            }
        };
    }

    App *mount(QQuickItem *root, const MountOptions &options) {
        if (!root || !qmlEngine(root) || !root->window() || root->width() < smallestSide ||
            root->height() < smallestSide)
            return nullptr;
        try {
            return new MountedApp(*root, *qmlEngine(root), options);
        } catch (const std::exception &error) {
            qWarning("SailTube could not start: %s", error.what());
            return nullptr;
        }
    }
}
