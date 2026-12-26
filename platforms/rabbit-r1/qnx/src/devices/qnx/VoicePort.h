#pragma once
#if defined(__QNXNTO__) && !defined(R1_TEST_VOICE)
#include "voice-config.h"
#endif
#if defined(__QNXNTO__) || defined(R1_TEST_VOICE)
#include "VoiceAudio.h"
#endif
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

// Dedicated, board-provisioned TS 27.007 voice channel. The board must
// supply registration and a duplex route or paired PCM devices. Never scan raw modem interfaces.
class VoicePort {
  public:
    enum State {
        Offline,
        Checking,
        NoService,
        Ready,
        Dialing,
        Ringing,
        Incoming,
        Active,
        Ending,
        Failed,
        Held
    };
    State state = Offline;
    VoicePort() = default;
#ifdef R1_TEST_VOICE
    explicit VoicePort(int testFd, int handset, int radio)
        : fd(testFd)
        , testHandset(handset)
        , testRadio(radio) {}
    bool streaming() const {
        return audio.active();
    }
#endif
    VoicePort(const VoicePort &)            = delete;
    VoicePort &operator=(const VoicePort &) = delete;
    ~VoicePort() {
        silence();
        if (fd >= 0)
            ::close(fd);
    }
    bool dial(const std::string &n) {
        size_t start = !n.empty() && n[0] == '+' ? 1 : 0;
        if (state != Ready || n.size() < start + 5 || n.size() > start + 15 ||
            n.find_first_not_of("0123456789", start) != std::string::npos)
            return false;
        consent  = OutgoingCall;
        outgoing = "ATD" + n + ";";
        state    = Dialing;
        due      = 0;
        return true;
    }
    void answer() {
        if (state == Incoming) {
            consent = AnsweredCall;
            queued  = "ATA";
            state   = Dialing;
        }
    }
    void end() {
        silence();
        if (!outgoing.empty()) {
            outgoing.clear();
            state = Ready;
            return;
        }
        if ((state >= Dialing && state <= Active) || state == Held) {
            queued = "AT+CHUP";
            state  = Ending;
        }
    }
    void poll(long long now) {
        control(now);
#ifdef R1_VOICE_PCM
        audio.refresh();
        if (state != Active) {
            audio.stop();
        } else if (consent == NoConsent || (started && !audio.active())) {
            drop(now);
        } else if (!started) {
#ifdef R1_TEST_VOICE
            started = audio.start(::dup(testHandset), ::dup(testRadio));
#else
            int radio = openVoiceDevice(R1_VOICE_RADIO);
            started   = radio >= 0 && audio.start(openVoiceDevice(R1_VOICE_HANDSET), radio);
#endif
            if (!started)
                drop(now);
        }
        if (state != Active)
            started = false;
#endif
    }

  private:
    enum Permission {
        NoConsent,
        OutgoingCall,
        AnsweredCall
    } consent = NoConsent;
#ifdef R1_VOICE_PCM
    VoiceAudio audio;
    bool       started = false;
#endif
    void silence() {
        consent = NoConsent;
#ifdef R1_VOICE_PCM
        audio.stop();
        started = false;
#endif
    }
    void control(long long now) {
        if (fd < 0) {
            if (now < due)
                return;
#if defined(__QNXNTO__) && !defined(R1_TEST_VOICE)
#ifdef R1_VOICE_PCM
            if (!voiceDeviceReady(R1_VOICE_RADIO) || !voiceDeviceReady(R1_VOICE_HANDSET))
                return drop(now);
#endif
            fd = openVoiceDevice(R1_VOICE_AT);
            if (fd < 0)
                return drop(now);
#else
            return;
#endif
        }
        char       buf[512];
        const auto n = ::read(fd, buf, sizeof buf);
        if (!n || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
            return drop(now);
        for (int i = 0; i < n; i++) {
            if (buf[i] == '\r' || buf[i] == '\n') {
                if (!input.empty())
                    receive(input, now);
                input.clear();
            } else if (input.size() < 512)
                input += buf[i];
            else
                return drop(now);
        }
        if (!pending.empty()) {
            if (now >= deadline)
                drop(now);
            return;
        }
        if (!queued.empty())
            pending.swap(queued);
        else if (now < due)
            return;
        else if (state <= Ready || state == Failed) {
            if (state != Ready)
                state = Checking;
            pending = "AT+CPIN?";
        } else
            pending = "AT+CLCC";
        observed       = Ready;
        result         = false;
        deadline       = now + 5000;
        const auto cmd = pending + "\r";
        if (::write(fd, cmd.data(), cmd.size()) != static_cast<ssize_t>(cmd.size()))
            drop(now);
    }

    int fd = -1;
#ifdef R1_TEST_VOICE
    int testHandset, testRadio;
#endif
    long long   deadline = 0, due = 0;
    bool        result   = false;
    State       observed = Ready;
    std::string pending, queued, outgoing, input;
    void        finish(State next, long long when) {
        silence();
        outgoing.clear();
        pending.clear();
        queued.clear();
        state = next;
        due   = when;
    }
    void drop(long long now) {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
        input.clear();
        finish(Offline, now + 5000);
    }
    void receive(const std::string &s, long long now) {
        if (s == "RING") {
            if (!outgoing.empty())
                silence();
            outgoing.clear();
            if (queued.find("ATD") == 0)
                queued = "AT+CLCC";
            due = 0;
            return;
        }
        if (s == "NO CARRIER" || s == "NO ANSWER" || s == "BUSY") {
            finish((state == Active || state == Held || state == Incoming || state == Ending) ?
                       Checking :
                       Failed,
                   now + 1500);
            return;
        }
        if (pending.empty())
            return;
        if (s == "ERROR" || s.find("+CME ERROR:") == 0) {
            if (state == Active || state == Held || state == Ending)
                return drop(now);
            const bool cancel = queued == "AT+CHUP";
            finish(Failed, now + 2000);
            if (cancel)
                queued = "AT+CHUP";
            return;
        }
        int a, b, c, m, x;
        if (pending == "AT+CPIN?" && s == "+CPIN: READY")
            result = true;
        if (pending == "AT+CREG?" && std::sscanf(s.c_str(), "+CREG: %3d,%3d", &a, &b) == 2)
            result = b == 1 || b == 5;
        if (pending == "AT+CLCC" && s.find("+CLCC:") == 0) {
            const State values[] = {Active, Held, Dialing, Ringing, Incoming, Incoming};
            if (std::sscanf(s.c_str(), "+CLCC: %3d,%3d,%3d,%3d,%3d", &a, &b, &c, &m, &x) != 5 ||
                m || x || a <= 0 || b < 0 || b > 1 || c < 0 || c > 5 || observed != Ready ||
                (c == 0 && consent != (b == 0 ? OutgoingCall : AnsweredCall)))
                observed = NoService;
            else if (observed == Ready)
                observed = values[c];
        }
        if (s != "OK")
            return;
        if (pending == "AT+CPIN?" || pending == "AT+CREG?") {
            if (!result) {
                finish(NoService, now + 3000);
                return;
            }
            queued = pending == "AT+CPIN?" ? "AT+CREG?" : "AT+CLCC";
        } else if (pending == "AT+CLCC") {
            if (observed == NoService)
                return drop(now);
            if (observed == Incoming || (observed == Ready && outgoing.empty()))
                silence();
            if (!outgoing.empty() && observed == Ready)
                queued = outgoing;
            outgoing.clear();
            if (queued == "ATA" && observed != Incoming)
                queued.clear();
            if (queued.empty())
                state = observed;
            due = now + (observed == Ready ? 3000 : 500);
        } else if (queued.empty())
            queued = "AT+CLCC";
        pending.clear();
    }
};
