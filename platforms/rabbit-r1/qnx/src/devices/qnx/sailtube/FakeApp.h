#pragma once
#include "../../../apps/sailtube/native/cpp/SailTubeMount.h"
#include <QStringList>

/** Stands in for SailTube in the shell's own test, which has no React Native runtime. */
class FakeSailTube final : public sailtube::App {
    Q_OBJECT
    Q_PROPERTY(QStringList log MEMBER log)
    QStringList log;
    QQuickItem *field   = nullptr;
    bool        playing = false;

  public:
    using App::App;
    Q_INVOKABLE void pretend(bool video, QQuickItem *target) {
        playing = video;
        field   = target;
        Q_EMIT showingVideoChanged();
        Q_EMIT editTargetChanged();
    }
    void sendInput(const QString &kind, int steps) override {
        log.append(QStringLiteral("%1 %2").arg(kind).arg(steps));
    }
    void setForeground(bool foreground) override {
        log.append(foreground ? QStringLiteral("front") : QStringLiteral("hidden"));
        if (!foreground)
            pretend(false, nullptr);
    }
    QQuickItem *editTarget() const override {
        return field;
    }
    bool showingVideo() const override {
        return playing;
    }
};
