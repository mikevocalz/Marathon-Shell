/* marathon_media_core.h: C ABI v1 of crates/marathon-media-core.
 *
 * Native boundary for apps that link the library (QNX); not a JS API.
 * Inputs are borrowed for the call. Outputs are Rust-owned allocations,
 * each freed once by its paired mmc_free_*. Every call blocks: call from
 * one worker thread per library, never the JS or Qt GUI thread.
 *
 * Outputs: zero-initialise every MmcPage and MmcBytes before the call
 * and free it after, success or not; a failed call leaves it as it was.
 * Empty results have count/len 0 with a non-NULL pointer: test the
 * count, not the pointer. Reusing a filled output without freeing leaks.
 *
 * Errors: every MmcError* may be NULL. If not, it must be zeroed or last
 * passed to mmc_free_error; the call frees any message it holds and
 * leaves the outcome there. A panic inside the library is caught at the
 * boundary, closes that library and returns MMC_PANIC.
 *
 * Struct layouts are pinned by tests on both sides (src/lib.rs tests and
 * tests/harness.cpp static_asserts). Change both with the struct. */
#ifndef MARATHON_MEDIA_CORE_H
#define MARATHON_MEDIA_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int64_t MmcLibrary; /* 0 = invalid; ids are never reused */

typedef enum MmcStatus {
    MMC_OK          = 0,
    MMC_NOT_FOUND   = 1, /* no item with that id */
    MMC_INVALID     = 2, /* a NULL, non-UTF-8 or out-of-range argument */
    MMC_IO          = 3,
    MMC_DB          = 4,
    MMC_FULL        = 5, /* no room; the message starts with MMC_CODE_STORAGE_FULL */
    MMC_UNSUPPORTED = 6, /* not in this build, or a newer database */
    MMC_CANCELLED   = 7,
    MMC_CLOSED      = 8, /* the library handle is closed or was never open */
    MMC_PANIC       = 9,
    MMC_BUSY        = 10 /* another process holds the database */
} MmcStatus;

/* Stable code at the start of every MMC_FULL message. */
#define MMC_CODE_STORAGE_FULL "r1/storage-full"

typedef struct MmcError {
    int32_t status;  /* MmcStatus */
    char   *message; /* NUL-terminated UTF-8, Rust-owned, or NULL */
} MmcError;

typedef struct MmcBytes {
    uint8_t *ptr; /* Rust-owned; {NULL, 0} is valid and frees to nothing */
    size_t   len;
} MmcBytes;

typedef struct MmcStr {
    const uint8_t *ptr; /* borrowed UTF-8, not NUL-terminated; NULL if len 0 */
    size_t         len;
} MmcStr;

typedef enum MmcKind {
    MMC_PHOTO = 0,
    MMC_VIDEO = 1
} MmcKind;
typedef enum MmcFlags {
    MMC_FAVOURITE = 1u << 0,
    MMC_TRASHED   = 1u << 1
} MmcFlags;

typedef struct MmcItem {
    int64_t  id;
    int64_t  taken_ms;
    int64_t  trashed_ms; /* 0 unless MMC_TRASHED */
    uint32_t width;      /* as shown (EXIF orientation applied); 0 if unknown */
    uint32_t height;
    uint32_t flags;    /* MmcFlags */
    uint32_t path_off; /* the file's path: bytes [off, off + len) of MmcPage.strings */
    uint32_t path_len;
    uint32_t thumb_off; /* its thumbnail's path; len 0 = none */
    uint32_t thumb_len;
    uint32_t album_off; /* its album's name; len 0 = no album */
    uint32_t album_len;
    uint8_t  kind; /* MmcKind */
    uint8_t  reserved[3];
    int64_t  trash_expires_at_ms; /* when mmc_purge_expired deletes it; 0 outside the
                                * trash or while its trash time predates a set clock */
} MmcItem;

typedef struct MmcCursor {
    int64_t key;
    int64_t id; /* 0 = the top (in MmcQuery) or no further page (in MmcPage) */
} MmcCursor;

typedef struct MmcQuery {
    MmcStr    album; /* with has_album: this album; "" = items with no album */
    MmcCursor after; /* the previous page's next; {0, 0} = from the top */
    uint32_t  kinds; /* bitmask of 1u << MmcKind; 0 = photos and videos */
    uint32_t  limit; /* 1..512 */
    uint8_t   has_album;
    uint8_t   favourites; /* favourites only */
    uint8_t   trashed;    /* the trash, most recently trashed first */
    uint8_t   reserved[5];
} MmcQuery;

typedef struct MmcPage { /* Rust-owned; free with mmc_free_page */
    MmcItem  *items;
    size_t    count;
    MmcBytes  strings; /* UTF-8 that the items' offsets and lengths index */
    MmcCursor next;
} MmcPage;

typedef struct MmcConfig {
    MmcStr        db_path; /* ":memory:" allowed */
    MmcStr        thumb_dir;
    const MmcStr *roots; /* folders scanned by mmc_scan */
    size_t        root_count;
    uint32_t      thumb_px; /* thumbnail size, 16..4096 */
    uint8_t       store;    /* 0 = directory tree; others MMC_UNSUPPORTED here */
    uint8_t       reserved[3];
    uint64_t      capacity_bytes; /* most the store (roots[0]) may use; 0 = the disk's */
} MmcConfig;

typedef struct MmcCapacity {
    uint64_t used_bytes;       /* what files under roots[0] use */
    uint64_t total_bytes;      /* used plus free, capped at capacity_bytes */
    int64_t  photos_remaining; /* estimate; see mmc_capacity */
    uint32_t trash_days;       /* how long the trash keeps an item */
    uint32_t reserved;
} MmcCapacity;

/* EditFilter in apps/media-shared/src/native/photo-editor.ts. */
typedef enum MmcFilter {
    MMC_FILTER_NONE  = 0,
    MMC_FILTER_MONO  = 1,
    MMC_FILTER_WARM  = 2,
    MMC_FILTER_COOL  = 3,
    MMC_FILTER_VIVID = 4
} MmcFilter;

typedef struct MmcCropRect { /* fractions 0..1 of the photo as shown, before the turn */
    double x;
    double y;
    double width;
    double height;
} MmcCropRect;

/* EditRecipe, field for field. Out-of-range values are MMC_INVALID, never
 * clamped. Crop, then turn clockwise, then mirror left to right. */
typedef struct MmcEditRecipe {
    MmcCropRect crop;                   /* with has_crop */
    double      exposure;               /* -1..1: +-2 stops */
    double      contrast;               /* -1..1: contrast x 2^contrast */
    double      warmth;                 /* -1..1: white balance 6500 K x 2^warmth */
    uint8_t     rotation_quarter_turns; /* 0..3 */
    uint8_t     flipped;
    uint8_t     has_crop;
    uint8_t     filter; /* MmcFilter */
    uint8_t     reserved[4];
} MmcEditRecipe;

typedef struct MmcTask MmcTask; /* cancellation and progress for a long call */

MmcLibrary             mmc_open(const MmcConfig *cfg, MmcError *err);
/* 1 once, 0 if invalid or already closed. Waits for the step running on
 * lib (one item of a scan), then closes the database; a scan in progress
 * stops at its next item with MMC_CLOSED. */
int32_t mmc_close(MmcLibrary lib);

/* Indexes what is new under the roots and drops rows of files that went.
 * Locks the library one item at a time, so other calls on it run between
 * items. task may be NULL. Cancelled: what was added so far stays; a
 * cancelled task stays cancelled, so use a new one for the next scan. */
MmcStatus mmc_scan(MmcLibrary lib, const MmcTask *task, uint32_t *out_added, MmcError *err);
MmcStatus mmc_query(MmcLibrary lib, const MmcQuery *q, MmcPage *out, MmcError *err);
/* [{"name": s, "count": n, "cover": s, "coverAssetId": n,
 *   "coverThumbnailUri": s, "lastModified": n}], newest first; name "" is
 * items with no album. "cover" is the cover photo's path; coverThumbnailUri
 * is a file:// URI, absent until that photo has a thumbnail. */
MmcStatus mmc_albums(MmcLibrary lib, MmcBytes *out_json, MmcError *err);

/* Each takes ids, skips those it does not apply to, and reports how many
 * it changed (out_* may be NULL). */
MmcStatus mmc_set_favourite(MmcLibrary lib, const int64_t *ids, size_t n, uint8_t on,
                            size_t *out_changed, MmcError *err);
MmcStatus mmc_trash(MmcLibrary lib, const int64_t *ids, size_t n, int64_t now_ms,
                    size_t *out_changed, MmcError *err);
MmcStatus mmc_restore(MmcLibrary lib, const int64_t *ids, size_t n, size_t *out_changed,
                      MmcError *err);
/* Permanent: file, thumbnail and row. Stops at the first that cannot be
 * removed (its row stays) and reports it. */
MmcStatus mmc_delete(MmcLibrary lib, const int64_t *ids, size_t n, size_t *out_deleted,
                     MmcError *err);
/* Deletes what was trashed 30 days or more before now_ms; MMC_IO if some
 * could not be removed (they stay in the trash). */
MmcStatus mmc_purge_expired(MmcLibrary lib, int64_t now_ms, size_t *out_deleted, MmcError *err);

/* How full the store is. It keeps 128 KiB free so R1's largest frame
 * (121 KB) always fits, and is full (mmc_import fails with MMC_FULL) when
 * less than that is free with the trash emptied. photos_remaining is an
 * estimate, never a count: the space above that reserve over the mean
 * size of the files held, or over 69 KB (R1's mean frame) before any. */
MmcStatus mmc_capacity(MmcLibrary lib, MmcCapacity *out, MmcError *err);
/* Writes bytes into roots[0] as name (a plain file name, never replacing
 * a file) and indexes it. Makes room by deleting trashed items, longest
 * in the trash first, and nothing else. It needs the larger of len and
 * the 128 KiB reserve free; when the whole trash would not free that,
 * MMC_FULL and nothing is deleted or written. */
MmcStatus mmc_import(MmcLibrary lib, MmcStr name, const uint8_t *bytes, size_t len, uint8_t kind,
                     int64_t taken_ms, int64_t *out_id, MmcError *err);

/* Editing. Each takes a photo id; MMC_NOT_FOUND for no such item,
 * MMC_INVALID for a video or a recipe out of range. */
MmcStatus mmc_photo_size(MmcLibrary lib, int64_t id, uint32_t *out_width, uint32_t *out_height,
                         MmcError *err);
/* Straight RGBA8, out_width x out_height x 4 bytes, the longer side at most
 * min(max_edge_px, 1024); free with mmc_free_bytes. */
MmcStatus mmc_render_preview(MmcLibrary lib, int64_t id, const MmcEditRecipe *recipe,
                             uint32_t max_edge_px, MmcBytes *out_rgba, uint32_t *out_width,
                             uint32_t *out_height, MmcError *err);
/* The same preview as a JPEG at path, written beside it and renamed over
 * it, so a reader never sees half a file. */
MmcStatus mmc_render_preview_to_file(MmcLibrary lib, int64_t id, const MmcEditRecipe *recipe,
                                     uint32_t max_edge_px, MmcStr path, uint32_t *out_width,
                                     uint32_t *out_height, MmcError *err);
/* A new JPEG beside the photo, "<name> (edited).jpg", added to the library;
 * quality 1..100, max_edge_px 0 = the edited size. out_path is its path;
 * free with mmc_free_bytes. A full disk is MMC_FULL ("r1/storage-full"). */
MmcStatus mmc_export_copy(MmcLibrary lib, int64_t id, const MmcEditRecipe *recipe, uint8_t quality,
                          uint32_t max_edge_px, int64_t *out_id, MmcBytes *out_path, MmcError *err);

MmcTask  *mmc_task_create(void);
void      mmc_task_cancel(const MmcTask *t);
float     mmc_task_progress(const MmcTask *t); /* 0..1 */
void      mmc_task_free(MmcTask *t);

void      mmc_free_bytes(MmcBytes b);
void      mmc_free_page(MmcPage p);
void      mmc_free_error(MmcError *e); /* frees message, resets to MMC_OK */

#ifdef MMC_TESTING
/* Only in builds with the "testing" feature: panics inside lib's guard. */
MmcStatus mmc_test_panic(MmcLibrary lib, MmcError *err);
#endif

#ifdef __cplusplus
}
#endif

#endif
