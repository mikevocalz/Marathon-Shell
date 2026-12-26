// C++ side of the C ABI, built with ASan and UBSan by
// scripts/ci/media-core-capi-sanitizers.sh: open, scan, page through
// with every page freed, an edit previewed and exported, a caught panic,
// and a double close.
// Usage: harness <empty scratch directory>

#include "marathon_media_core.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <string_view>

// The layouts src/lib.rs's structs_match_the_header pins on the Rust side.
static_assert(sizeof(MmcError) == 16);
static_assert(sizeof(MmcItem) == 72 && offsetof(MmcItem, kind) == 60 &&
              offsetof(MmcItem, trash_expires_at_ms) == 64);
static_assert(sizeof(MmcQuery) == 48 && offsetof(MmcQuery, has_album) == 40);
static_assert(sizeof(MmcPage) == 48 && offsetof(MmcPage, next) == 32);
static_assert(sizeof(MmcConfig) == 64 && offsetof(MmcConfig, capacity_bytes) == 56);
static_assert(sizeof(MmcCapacity) == 32);
static_assert(sizeof(MmcEditRecipe) == 64 && offsetof(MmcEditRecipe, exposure) == 32 &&
              offsetof(MmcEditRecipe, filter) == 59);

namespace {

    namespace fs = std::filesystem;

    int  failures = 0;

    void check(bool ok, const char *what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }

    // A 3x2 RGB PNG.
    constexpr unsigned char kPng[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
        0x52, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x02, 0x08, 0x02, 0x00, 0x00, 0x00, 0x12,
        0x16, 0xf1, 0x4d, 0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x10,
        0x50, 0x30, 0x80, 0x20, 0x06, 0x38, 0x0b, 0x00, 0x15, 0xd4, 0x02, 0x41, 0x34, 0x84, 0x6d,
        0x0a, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

    MmcStr str(std::string_view s) {
        return {reinterpret_cast<const uint8_t *>(s.data()), s.size()};
    }

    // Owns an MmcError; each call reuses it, and the library frees the old
    // message before writing a new one.
    struct Error {
        MmcError e{};
        ~Error() {
            mmc_free_error(&e);
        }
        MmcError *operator&() {
            return &e;
        }
    };

    // Owns one page until it goes out of scope.
    struct Page {
        MmcPage p{};
        ~Page() {
            mmc_free_page(p);
        }
        std::string_view text(uint32_t off, uint32_t len) const {
            return {reinterpret_cast<const char *>(p.strings.ptr) + off, len};
        }
    };

    struct Bytes {
        MmcBytes b{};
        ~Bytes() {
            mmc_free_bytes(b);
        }
    };

} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: harness <scratch dir>\n");
        return 2;
    }
    const fs::path dir  = argv[1];
    const fs::path trip = dir / "Pictures" / "Trip";
    fs::create_directories(trip);
    for (int n = 0; n < 5; ++n) {
        std::ofstream(trip / ("p" + std::to_string(n) + ".png"), std::ios::binary)
            .write(reinterpret_cast<const char *>(kPng), sizeof kPng);
    }
    const std::string db      = (dir / "lib.db").string();
    const std::string thumbs  = (dir / "thumbs").string();
    const std::string root    = (dir / "Pictures").string();
    const MmcStr      roots[] = {str(root)};
    const MmcConfig   cfg{str(db), str(thumbs), roots, 1, 64, 0, {}, 0};

    Error             err;
    const MmcLibrary  lib = mmc_open(&cfg, &err);
    check(lib != 0 && err.e.status == MMC_OK, "open");

    std::unique_ptr<MmcTask, decltype(&mmc_task_free)> task(mmc_task_create(), &mmc_task_free);
    uint32_t                                           added = 0;
    check(mmc_scan(lib, task.get(), &added, &err) == MMC_OK && added == 5, "scan adds five");
    check(mmc_task_progress(task.get()) == 1.0f, "progress reaches 1");

    std::set<int64_t> seen;
    MmcCursor         after{};
    do {
        MmcQuery q{};
        q.after = after;
        q.limit = 2;
        Page page;
        check(mmc_query(lib, &q, &page.p, &err) == MMC_OK, "query");
        for (size_t i = 0; i < page.p.count; ++i) {
            const MmcItem &it = page.p.items[i];
            check(page.text(it.album_off, it.album_len) == "Trip", "album name");
            check(it.width == 3 && it.height == 2, "measured size");
            check(seen.insert(it.id).second, "no item twice");
        }
        after = page.p.next;
    } while (after.id != 0);
    check(seen.size() == 5, "every item paged once");

    Bytes albums;
    check(mmc_albums(lib, &albums.b, &err) == MMC_OK, "albums");
    check(std::string_view(reinterpret_cast<const char *>(albums.b.ptr), albums.b.len)
                  .find("\"count\":5") != std::string_view::npos,
          "album counts five");

    {
        const int64_t id = *seen.begin();
        uint32_t      w = 0, h = 0;
        check(mmc_photo_size(lib, id, &w, &h, &err) == MMC_OK && w == 3 && h == 2, "photo size");
        MmcEditRecipe turn{};
        turn.rotation_quarter_turns = 1;
        turn.filter                 = MMC_FILTER_VIVID;
        Bytes rgba;
        check(mmc_render_preview(lib, id, &turn, 64, &rgba.b, &w, &h, &err) == MMC_OK && w == 2 &&
                  h == 3 && rgba.b.len == 2 * 3 * 4,
              "preview turned");
        Bytes   made_path;
        int64_t made = 0;
        check(mmc_export_copy(lib, id, &turn, 90, 0, &made, &made_path.b, &err) == MMC_OK &&
                  made != 0 &&
                  fs::exists(std::string(reinterpret_cast<const char *>(made_path.b.ptr),
                                         made_path.b.len)),
              "export");
        MmcEditRecipe too_bright{};
        too_bright.exposure = 2.0;
        Bytes none;
        check(mmc_render_preview(lib, id, &too_bright, 64, &none.b, nullptr, nullptr, &err) ==
                      MMC_INVALID &&
                  none.b.ptr == nullptr,
              "recipe out of range refused");
    }

    MmcQuery bad{};
    bad.limit = 0;
    Page unused;
    check(mmc_query(lib, &bad, &unused.p, &err) == MMC_INVALID, "limit 0 refused");
    check(err.e.message != nullptr && std::strstr(err.e.message, "limit") != nullptr,
          "refusal says why");

#ifdef MMC_TESTING
    check(mmc_test_panic(lib, &err) == MMC_PANIC, "panic caught");
    check(mmc_scan(lib, nullptr, nullptr, &err) == MMC_CLOSED, "panic closed the library");
    check(mmc_close(lib) == 0, "closed by the panic");
#else
    check(mmc_close(lib) == 1, "close");
#endif
    check(mmc_close(lib) == 0, "second close");
    check(mmc_close(0) == 0, "close of 0");

    if (failures == 0) {
        std::printf("MMC_CAPI_HARNESS_OK items=%zu\n", seen.size());
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
