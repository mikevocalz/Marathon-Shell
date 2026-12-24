#pragma once
#include <QAudioBufferOutput>
#include <QObject>
#include <QTimer>
#include <atomic>

namespace sailtube {
    /** Where decoded sound goes when Qt has no audio device of its own. */
    struct PcmPort {
        virtual ~PcmPort() = default;
        /** Called on the decoder's thread. Returns the frames taken; the rest are dropped. */
        virtual unsigned write(const qint16 *samples, unsigned frames) = 0;
        /** Called on the GUI thread, several times a second while `active` and once when it ends. */
        virtual void keep(bool active) = 0;
    };

    /**
     * Sends a player's sound to a PcmPort as 48 kHz mono PCM16. The R1 has no
     * QNX sound driver, so its speaker is reached through Marathon's audio
     * worker and not through QAudioOutput.
     */
    class PcmRoute final : public QObject {
      public:
        PcmRoute(PcmPort &port, QObject *parent);
        QAudioBufferOutput *output() {
            return &buffers;
        }
        void                setActive(bool active);
        static QAudioFormat format();

      private:
        PcmPort           &target;
        QAudioBufferOutput buffers;
        QTimer             heartbeat;
        std::atomic_bool   open{false};
    };
}
