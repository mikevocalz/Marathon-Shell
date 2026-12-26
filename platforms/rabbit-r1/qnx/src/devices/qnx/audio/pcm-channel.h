#pragma once
#include "endpoint.h"

/* App sound for the board worker: one writer (the app's decoder thread) and one
 * reader (the audio worker), 48 kHz mono PCM16. head and tail count frames since
 * the channel was created and never wrap in practice. The endpoint's R1_STREAM
 * request says when to play; this only carries samples. */
#ifdef R1_WORKER_TEST
#define R1_PCM_NODE "/marathon-test-pcm"
#else
#define R1_PCM_NODE "/marathon-pcm-v1"
#endif
#define R1_PCM_MAGIC  0x52415043u
#define R1_PCM_FRAMES 16384u /* 341 ms, a power of two */
struct pcm_channel {
    uint32_t magic, reserved;
    uint64_t head, tail;
    int16_t  frames[R1_PCM_FRAMES];
};
static inline struct pcm_channel *pcm_open(int create) {
    int fd = shm_open(R1_PCM_NODE, O_RDWR | (create ? O_CREAT | O_EXCL : 0), 0600);
    if (fd < 0)
        return NULL;
    struct stat st;
    size_t      size = sizeof(struct pcm_channel);
#ifdef __APPLE__
    size = (size + getpagesize() - 1) / getpagesize() * getpagesize();
#endif
    void *p = MAP_FAILED;
    if ((!create || !ftruncate(fd, sizeof(struct pcm_channel))) && !fstat(fd, &st) &&
        st.st_size == (off_t)size && st.st_uid == geteuid() && !(st.st_mode & 0077))
        p = mmap(NULL, sizeof(struct pcm_channel), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        if (create)
            shm_unlink(R1_PCM_NODE);
        return NULL;
    }
    struct pcm_channel *c = (struct pcm_channel *)p;
    if (create)
        __atomic_store_n(&c->magic, R1_PCM_MAGIC, __ATOMIC_RELEASE);
    if (__atomic_load_n(&c->magic, __ATOMIC_ACQUIRE) != R1_PCM_MAGIC) {
        munmap(p, sizeof(*c));
        return NULL;
    }
    return c;
}
/* Returns the frames taken. A full channel drops the newest sound, so the
 * writer never waits for the speaker. */
static inline unsigned pcm_write(struct pcm_channel *c, const int16_t *in, unsigned n) {
    if (!c || !in)
        return 0;
    uint64_t head = __atomic_load_n(&c->head, __ATOMIC_RELAXED);
    uint64_t used = head - __atomic_load_n(&c->tail, __ATOMIC_ACQUIRE);
    if (used > R1_PCM_FRAMES)
        return 0;
    if (n > R1_PCM_FRAMES - used)
        n = (unsigned)(R1_PCM_FRAMES - used);
    for (unsigned i = 0; i < n; i++)
        c->frames[(head + i) % R1_PCM_FRAMES] = in[i];
    __atomic_store_n(&c->head, head + n, __ATOMIC_RELEASE);
    return n;
}
/* Copies up to n waiting frames without consuming them. */
static inline unsigned pcm_peek(const struct pcm_channel *c, int16_t *out, unsigned n) {
    if (!c)
        return 0;
    uint64_t tail  = __atomic_load_n(&c->tail, __ATOMIC_RELAXED);
    uint64_t ready = __atomic_load_n(&c->head, __ATOMIC_ACQUIRE) - tail;
    /* A count the writer could not have produced is not sound. */
    if (ready > R1_PCM_FRAMES)
        return 0;
    if (n > ready)
        n = (unsigned)ready;
    for (unsigned i = 0; i < n; i++)
        out[i] = c->frames[(tail + i) % R1_PCM_FRAMES];
    return n;
}
static inline void pcm_consume(struct pcm_channel *c, unsigned n) {
    if (c)
        __atomic_store_n(&c->tail, __atomic_load_n(&c->tail, __ATOMIC_RELAXED) + n,
                         __ATOMIC_RELEASE);
}
/* Reader only: forget sound from before a pause. */
static inline void pcm_flush(struct pcm_channel *c) {
    if (c)
        __atomic_store_n(&c->tail, __atomic_load_n(&c->head, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
}
