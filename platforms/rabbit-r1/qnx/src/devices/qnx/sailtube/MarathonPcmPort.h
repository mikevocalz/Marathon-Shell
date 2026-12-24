#pragma once
#include "../../../apps/sailtube/native/cpp/PcmRoute.h"
#include "../audio-client.h"
#include "../audio/pcm-channel.h"

/** Sends SailTube's sound to the R1 audio worker, at the shell's volume. */
class MarathonPcmPort final : public sailtube::PcmPort {
    MarathonAudio             &audio;
    std::atomic<pcm_channel *> channel{nullptr};
    // The worker makes a new channel when it restarts. The decoder's thread may
    // still be writing to the old mapping, so those stay until the port goes.
    std::vector<pcm_channel *> mapped;
    int                        level = 0, playing = 0;
    uint64_t                   mine = 0;

    // Any other request means an alarm or a test tone took the speaker.
    bool ours() const {
        return mine && audio.request() == mine;
    }
    void close() {
        channel = nullptr;
    }

  public:
    explicit MarathonPcmPort(MarathonAudio &client)
        : audio(client) {}
    ~MarathonPcmPort() override {
        for (auto *old : mapped)
            munmap(old, sizeof(*old));
    }
    void setLevel(int percent) {
        level = percent;
    }
    unsigned write(const qint16 *samples, unsigned frames) override {
        return pcm_write(channel, samples, frames);
    }
    void keep(bool active) override {
        const unsigned state = audio.status();
        if (!active) {
            // Never silence an alarm that started after this video.
            if (ours())
                audio.send(R1_QUIET, 0);
            mine = 0;
            return;
        }
        if (!state || state == R1_FAILED) {
            close();
            return;
        }
        if (!channel) {
            pcm_channel *next = pcm_open(0);
            if (!next)
                return;
            mapped.push_back(next);
            channel = next;
        }
        const bool starting = state == R1_READY && level > 0;
        const bool changing = state == R1_PLAYING && ours() && level != playing;
        if ((starting || changing) && audio.send(R1_STREAM, unsigned(level))) {
            playing = level;
            mine    = audio.request();
        }
    }
};
