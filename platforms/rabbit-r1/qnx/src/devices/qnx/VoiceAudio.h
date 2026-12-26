#pragma once
#include <atomic>
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <system_error>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

inline bool voiceDeviceReady(const char *path) {
    struct stat s{};
    return ::lstat(path, &s) == 0 && S_ISCHR(s.st_mode) && !(s.st_mode & (S_IROTH | S_IWOTH)) &&
        ::access(path, R_OK | W_OK) == 0;
}

inline int openVoiceDevice(const char *path) {
    if (!voiceDeviceReady(path))
        return -1;
    int flags = O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    int fd = ::open(path, flags);
    if (fd < 0)
        return -1;
    struct stat s{};
    if (::fstat(fd, &s) || !S_ISCHR(s.st_mode) || (s.st_mode & (S_IROTH | S_IWOTH))) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// Both endpoints must expose identical, paced S16LE mono at 16 kHz.
// Each direction holds at most 10 ms. No microphone samples are retained.
class VoiceAudio {
    struct Pipe {
        unsigned char data[320]{};
        size_t        pos = 0, size = 0;
        using Clock                = std::chrono::steady_clock;
        Clock::time_point progress = Clock::now();
        bool              pump(int src, int dst) {
            auto now = Clock::now();
            if (now - progress > std::chrono::milliseconds(500))
                return false;
            bool    sending = pos < size;
            ssize_t n =
                sending ? ::write(dst, data + pos, size - pos) : ::read(src, data, sizeof data);
            if (n < 0)
                return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
            if (!n)
                return false;
            if (sending)
                pos += n;
            else {
                pos  = 0;
                size = n;
            }
            progress = now;
            return true;
        }
    };
    std::atomic<unsigned> heartbeat{0};
    std::atomic<bool>     running{false};
    std::thread           worker;
    int                   local = -1, modem = -1;
    void                  run() {
        Pipe     up, down;
        auto     last = std::chrono::steady_clock::now();
        unsigned tick = heartbeat.load();
        while (running) {
            unsigned next = heartbeat.load();
            if (next != tick) {
                last = std::chrono::steady_clock::now();
                tick = next;
            }
            if (std::chrono::steady_clock::now() - last > std::chrono::seconds(2))
                break;
            if (!up.pump(local, modem) || !down.pump(modem, local))
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        running = false;
    }

  public:
    VoiceAudio()                              = default;
    VoiceAudio(const VoiceAudio &)            = delete;
    VoiceAudio &operator=(const VoiceAudio &) = delete;
    ~VoiceAudio() {
        stop();
    }
    void stop() {
        running = false;
        if (worker.joinable())
            worker.join();
        if (local >= 0)
            ::close(local);
        if (modem >= 0)
            ::close(modem);
        local = modem = -1;
    }
    void refresh() {
        ++heartbeat;
    }
    bool active() const {
        return running;
    }
    bool start(int handset, int radio) {
        stop();
        local = handset;
        modem = radio;
        if (local < 0 || modem < 0) {
            stop();
            return false;
        }
        running = true;
        try {
            worker = std::thread(&VoiceAudio::run, this);
        } catch (const std::system_error &) {
            stop();
            return false;
        }
        return true;
    }
};
