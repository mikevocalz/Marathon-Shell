#include "PcmRoute.h"
#include <QAudioBuffer>
#include <QAudioFormat>

namespace sailtube {
    QAudioFormat PcmRoute::format() {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Int16);
        return format;
    }

    PcmRoute::PcmRoute(PcmPort &port, QObject *parent)
        : QObject(parent)
        , target(port)
        , buffers(format()) {
        // Direct: the samples go out on the thread that made them, so a busy
        // GUI thread cannot starve the speaker.
        connect(
            &buffers, &QAudioBufferOutput::audioBufferReceived, this,
            [this](const QAudioBuffer &buffer) {
                if (open && buffer.format() == format())
                    target.write(buffer.constData<qint16>(), unsigned(buffer.frameCount()));
            },
            Qt::DirectConnection);
        heartbeat.setInterval(100);
        connect(&heartbeat, &QTimer::timeout, this, [this] { target.keep(true); });
    }

    void PcmRoute::setActive(bool active) {
        if (open == active)
            return;
        open = active;
        target.keep(active);
        if (active)
            heartbeat.start();
        else
            heartbeat.stop();
    }
}
