// SPDX-License-Identifier: Apache-2.0
#include "frame-pacing.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace R1Frame;
    int  grabbed = 0, published = 0;
    auto capture = [&]() { return ++grabbed; };
    auto send    = [&](int revision) {
        assert(revision == 1);
        ++published;
        return Outcome::Published;
    };
    auto raced = [](int) { return Outcome::BusyAfterGrab; };
    assert(tryCapture(true, capture, send) == Outcome::BusyBeforeGrab);
    assert(grabbed == 0 && published == 0);
    assert(tryCapture(false, capture, send) == Outcome::Published);
    assert(grabbed == 1 && published == 1);
    assert(tryCapture(false, capture, raced) == Outcome::BusyAfterGrab);
    assert(grabbed == 2 && published == 1);
    assert(retryNextTick(Outcome::BusyBeforeGrab) && retryNextTick(Outcome::BusyAfterGrab));
    assert(!retryNextTick(Outcome::Published) && !retryNextTick(Outcome::InvalidImage));

    const unsigned char padded[]              = {1, 2, 3, 4, 99, 98, 5, 6, 7, 8, 97, 96};
    const unsigned char packed[]              = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned char       pixels[sizeof packed] = {};
    copyRgba(pixels, padded, 6, 4, 2);
    assert(std::memcmp(pixels, packed, sizeof pixels) == 0);
    copyRgba(pixels, packed, 4, 4, 2);
    assert(std::memcmp(pixels, packed, sizeof pixels) == 0);

    FrameStats stats;
    for (unsigned i = 1; i <= 100; ++i)
        stats.record(Outcome::Published, i * 1000);
    for (unsigned i = 0; i < 20; ++i)
        stats.record(Outcome::BusyBeforeGrab, 1);
    assert(stats.ready());
    const auto totals = stats.take();
    assert(totals.published == 100 && totals.busyBeforeGrab == 20 && totals.overBudget == 84 &&
           totals.p95Us == 95000 && totals.maxUs == 100000);
    assert(!stats.ready() && stats.take().p95Us == 0);
    for (unsigned i = 0; i < FrameStats::windowSize; ++i)
        stats.record(Outcome::BusyBeforeGrab, 500);
    assert(stats.ready() && stats.take().p95Us == 0);
    std::puts("PASS R1 capture backpressure, retry, padded pixels and frame timing");
}
