#pragma once
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>

/* One producer (Marathon) and one board worker. Latest request wins, so a
 * delayed preview can never play after a newer mute or dismissal. */
#ifdef R1_WORKER_TEST
#define R1_SOUND_NODE "/marathon-test-sound"
#else
#define R1_SOUND_NODE "/marathon-sound-v1"
#endif
#define R1_SOUND_MAGIC 0x52415331u
/* R1_STREAM plays app sound from pcm-channel.h. It is the last kind that fits
 * the request's two bits. */
enum {
    R1_QUIET,
    R1_PREVIEW,
    R1_TIMER,
    R1_STREAM
};
enum {
    R1_NO_AUDIO,
    R1_READY,
    R1_PLAYING,
    R1_FAILED
};
struct audio_endpoint {
    uint32_t magic, reserved;
    uint64_t request, status;
};
static inline uint64_t audio_ms(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t))
        return 0;
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static inline struct audio_endpoint *audio_open(int create) {
    int fd = shm_open(R1_SOUND_NODE, O_RDWR | (create ? O_CREAT | O_EXCL : 0), 0600);
    if (fd < 0)
        return NULL;
    struct stat st;
    size_t      size = sizeof(struct audio_endpoint);
#ifdef __APPLE__
    size = (size + getpagesize() - 1) / getpagesize() * getpagesize();
#endif
    void *p = MAP_FAILED;
    if ((!create || !ftruncate(fd, sizeof(struct audio_endpoint))) && !fstat(fd, &st) &&
        st.st_size == (off_t)size && st.st_uid == geteuid() && !(st.st_mode & 0077))
        p = mmap(NULL, sizeof(struct audio_endpoint), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        if (create)
            shm_unlink(R1_SOUND_NODE);
        return NULL;
    }
    struct audio_endpoint *e = (struct audio_endpoint *)p;
    if (create)
        __atomic_store_n(&e->magic, R1_SOUND_MAGIC, __ATOMIC_RELEASE);
    if (__atomic_load_n(&e->magic, __ATOMIC_ACQUIRE) != R1_SOUND_MAGIC) {
        munmap(p, sizeof(*e));
        return NULL;
    }
    return e;
}
static inline unsigned audio_status(const struct audio_endpoint *e, uint64_t now) {
    if (!e || !now)
        return R1_NO_AUDIO;
    uint64_t raw = __atomic_load_n(&e->status, __ATOMIC_ACQUIRE), stamp = raw >> 8;
    unsigned state = raw & 255;
    return stamp && stamp <= now && now - stamp < 1000 && state <= R1_FAILED ? state : 0;
}
static inline int audio_send(struct audio_endpoint *e, unsigned kind, unsigned volume,
                             uint64_t now) {
    if (!e || !now || kind > R1_STREAM || volume > 100)
        return 0;
    unsigned state = audio_status(e, now);
    if (kind && state != R1_READY && state != R1_PLAYING)
        return 0;
    uint64_t prior = __atomic_load_n(&e->request, __ATOMIC_RELAXED);
    uint64_t cmd   = (now << 16) | ((prior + 0x400) & 0xfc00u) | (kind << 8) | volume;
    __atomic_store_n(&e->request, cmd, __ATOMIC_RELEASE);
    return 1;
}
