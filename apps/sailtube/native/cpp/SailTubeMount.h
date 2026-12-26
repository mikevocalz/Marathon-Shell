#pragma once
#include <QObject>
#include <QQuickItem>
#include <QString>

namespace sailtube {
    struct PcmPort;

    /** The running app, as the shell that hosts it needs it. No React Native type crosses this header. */
    class App : public QObject {
        Q_OBJECT
        Q_PROPERTY(QQuickItem *editTarget READ editTarget NOTIFY editTargetChanged)
        Q_PROPERTY(bool showingVideo READ showingVideo NOTIFY showingVideoChanged)
      public:
        using QObject::QObject;
        /** `kind` is `wheel`, `action`, `action-long` or `back`; `steps` counts wheel detents. */
        Q_INVOKABLE virtual void sendInput(const QString &kind, int steps) = 0;
        /** Hidden, the app pauses its video. */
        Q_INVOKABLE virtual void setForeground(bool foreground) = 0;
        /** The QML text field being edited, for the shell's keyboard, or null. */
        virtual QQuickItem *editTarget() const = 0;
        /** Moving pictures are on screen. */
        virtual bool showingVideo() const = 0;

      Q_SIGNALS:
        void editTargetChanged();
        void showingVideoChanged();
    };

    struct MountOptions {
        /** The compiled `SailTube.hbc`. */
        QString bundle;
        /** Where sound goes when the system has no Qt audio device. Must outlive the app. */
        PcmPort *port = nullptr;
        /** Accept http media and catalog addresses. For tests. */
        bool allowInsecure = false;
    };
    /** Starts SailTube filling `root`, or returns null and logs why. Deleting the app, or `root`, stops it. */
    App *mount(QQuickItem *root, const MountOptions &options);
}
