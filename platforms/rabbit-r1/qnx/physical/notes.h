#ifndef R1_NOTES_H
#define R1_NOTES_H

#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

enum { R1_NOTES_MAX = 6, R1_NOTE_CHARS = 384 };
struct r1_notes {
  int count;
  char text[R1_NOTES_MAX][R1_NOTE_CHARS + 1];
};

static inline int r1_note_new(struct r1_notes *n) {
  if (!n || n->count < 0 || n->count >= R1_NOTES_MAX) return -1;
  memset(n->text[n->count], 0, sizeof n->text[0]);
  return n->count++;
}

static inline void r1_note_delete(struct r1_notes *n, int index) {
  if (!n || index < 0 || index >= n->count || n->count > R1_NOTES_MAX) return;
  --n->count;
  if (index < n->count)
    memmove(n->text[index], n->text[index + 1],
            (size_t)(n->count - index) * sizeof n->text[0]);
  memset(n->text[n->count], 0, sizeof n->text[0]);
}

static inline int r1_note_ascii(unsigned char c) {
  return c == '\n' || (c >= 32 && c <= 126);
}

static inline void r1_note_key(struct r1_notes *n, int index, char key) {
  if (!n || index < 0 || index >= n->count || n->count > R1_NOTES_MAX) return;
  char *s = n->text[index];
  char *end = memchr(s, 0, sizeof n->text[0]);
  if (!end) return;
  if (key == '\b') {
    if (end != s) end[-1] = 0;
  } else if (r1_note_ascii((unsigned char)key) && end - s < R1_NOTE_CHARS) {
    *end = key;
    end[1] = 0;
  }
}

/* One serialized owner, including loads. Named RAM survives worker exit.
 * Never open an arbitrary filesystem path or truncate a live snapshot. */
enum { R1_NOTES_BYTES = 16384, R1_NOTES_V1 = 0x52314e31 };
struct r1_notes_slot {
  atomic_uint commit;
  uint32_t crc;
  uint32_t sequence;
  unsigned char count;
  char text[R1_NOTES_MAX][R1_NOTE_CHARS + 1];
};
struct r1_notes_store { struct r1_notes_slot slot[2]; };
_Static_assert(ATOMIC_INT_LOCK_FREE == 2 && sizeof(atomic_uint) == 4,
               "Notes requires lock-free 32-bit commits");
_Static_assert(sizeof(struct r1_notes_store) <= R1_NOTES_BYTES, "Notes RAM size");

static inline uint32_t r1_notes_crc(const struct r1_notes_slot *s) {
  const unsigned char *p = (const unsigned char *)s;
  uint32_t crc = UINT32_MAX;
  for (size_t i = offsetof(struct r1_notes_slot, sequence);
       i < offsetof(struct r1_notes_slot, text) + sizeof s->text; ++i) {
    crc ^= p[i];
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
  }
  return ~crc;
}

/* Require a terminator in every row and zero unused bytes. */
static inline int r1_notes_valid(int count, const char *text) {
  if (count < 0 || count > R1_NOTES_MAX) return 0;
  for (int row = 0; row < R1_NOTES_MAX; ++row) {
    int ended = row >= count;
    for (int j = 0; j <= R1_NOTE_CHARS; ++j) {
      unsigned char c = (unsigned char)*text++;
      if (!c) ended = 1;
      else if (ended || !r1_note_ascii(c)) return 0;
    }
    if (!ended) return 0;
  }
  return 1;
}

/* -1 for a fresh object or an interrupted first publication, -2 for damage. */
static inline int r1_notes_latest(const struct r1_notes_store *store) {
  int best = -1, damaged = 0;
  for (int i = 0; i < 2; ++i) {
    const struct r1_notes_slot *s = &store->slot[i];
    unsigned mark = atomic_load_explicit(&s->commit, memory_order_acquire);
    if (!mark) continue;
    if (mark != R1_NOTES_V1 || !s->sequence || s->crc != r1_notes_crc(s) ||
        !r1_notes_valid(s->count, (const char *)&s->text)) {
      damaged = 1;
      continue;
    }
    if (best >= 0 && s->sequence == store->slot[best].sequence) return -2;
    if (best < 0 || s->sequence > store->slot[best].sequence) best = i;
  }
  return best < 0 && damaged ? -2 : best;
}

static inline int r1_notes_fail(int error) {
  errno = error;
  return -1;
}

/* shm_open("/name") addresses /dev/shmem/name on QNX. The prefix
 * check also prevents accidental use of the caller's working directory. */
static inline int r1_notes_map(const char *path, int save,
                               struct r1_notes_store **out) {
  const char prefix[] = "/dev/shmem/";
  if (!path || strncmp(path, prefix, sizeof prefix - 1))
    return r1_notes_fail(EINVAL);
  const char *name = path + sizeof prefix - 2;
  if (!name[1] || name[1] == '.' || strchr(name + 1, '/'))
    return r1_notes_fail(EINVAL);
  int fd = shm_open(name, save ? O_RDWR | O_CREAT : O_RDONLY, 0600);
  if (fd < 0) return !save && errno == ENOENT ? 0 : -1;
  struct stat st = {0};
  int error = 0;
  if (fstat(fd, &st)) error = errno;
  else if (st.st_uid != geteuid() || (st.st_mode & 0777) != 0600)
    error = EACCES;
  else if (st.st_size == 0) {
    if (save && ftruncate(fd, R1_NOTES_BYTES)) error = errno;
  } else if (st.st_size != R1_NOTES_BYTES) error = EINVAL;

  void *map = MAP_FAILED;
  if (!error && (save || st.st_size)) {
    map = mmap(NULL, R1_NOTES_BYTES, PROT_READ | (save ? PROT_WRITE : 0),
               MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) error = errno;
  }
  if (close(fd) && !error) error = errno;
  if (error) {
    if (map != MAP_FAILED) munmap(map, R1_NOTES_BYTES);
    return r1_notes_fail(error);
  }
  if (map == MAP_FAILED) return 0;
  *out = map;
  return 1;
}

static inline int r1_notes_load(struct r1_notes *n, const char *path) {
  if (!n) return r1_notes_fail(EINVAL);
  struct r1_notes_store *store = NULL;
  int opened = r1_notes_map(path, 0, &store);
  if (opened < 0) return -1;
  struct r1_notes next = {0};
  if (opened) {
    int i = r1_notes_latest(store);
    if (i >= 0) {
      next.count = store->slot[i].count;
      memcpy(next.text, store->slot[i].text, sizeof next.text);
    }
    if (munmap(store, R1_NOTES_BYTES)) return -1;
    if (i == -2) return r1_notes_fail(EINVAL);
  }
  *n = next;
  return 0;
}

static inline int r1_notes_save(const struct r1_notes *n, const char *path) {
  if (!n || !r1_notes_valid(n->count, (const char *)&n->text))
    return r1_notes_fail(EINVAL);
  struct r1_notes_store *store = NULL;
  if (r1_notes_map(path, 1, &store) < 0) return -1;
  int i = r1_notes_latest(store);
  uint32_t seq = i < 0 ? 0 : store->slot[i].sequence;
  if (i == -2 || seq == UINT32_MAX) {
    munmap(store, R1_NOTES_BYTES);
    return r1_notes_fail(i == -2 ? EINVAL : EOVERFLOW);
  }
  struct r1_notes_slot *s = &store->slot[i == 0 ? 1 : 0];
  /* Invalidate the older copy before reusing it. Publish last, in one
   * aligned store. A crash leaves the other copy untouched. */
  atomic_exchange_explicit(&s->commit, 0, memory_order_acq_rel);
  s->sequence = seq + 1;
  s->count = (unsigned char)n->count;
  memcpy(s->text, n->text, sizeof s->text);
  s->crc = r1_notes_crc(s);
  atomic_store_explicit(&s->commit, R1_NOTES_V1, memory_order_release);
  return munmap(store, R1_NOTES_BYTES);
}
#endif
