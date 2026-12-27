// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace R1Frame {
    enum class Outcome {
        Published,
        BusyBeforeGrab,
        BusyAfterGrab,
        InvalidImage
    };

    inline bool retryNextTick(Outcome outcome) {
        return outcome == Outcome::BusyBeforeGrab || outcome == Outcome::BusyAfterGrab;
    }

    // Check before grabbing, but still acquire the guard at publication. A reader
    // may take it between those operations; never hold it across Qt rendering.
    template <typename Capture, typename Publish>
    Outcome tryCapture(bool displayBusy, Capture capture, Publish publish) {
        if (displayBusy)
            return Outcome::BusyBeforeGrab;
        return publish(capture());
    }

    // QImage may pad its rows. The shared bridge is always tightly packed RGBA8.
    inline void copyRgba(unsigned char *dest, const unsigned char *source, std::size_t stride,
                         std::size_t rowBytes, std::size_t height) {
        if (stride == rowBytes) {
            std::memcpy(dest, source, rowBytes * height);
            return;
        }
        for (std::size_t row = 0; row < height; ++row)
            std::memcpy(dest + row * rowBytes, source + row * stride, rowBytes);
    }

    struct Totals {
        unsigned published = 0, busyBeforeGrab = 0, busyAfterGrab = 0, invalid = 0, overBudget = 0;
        std::uint64_t p95Us = 0, maxUs = 0;
    };

    class FrameStats {
      public:
        static constexpr unsigned      windowSize = 120;
        static constexpr std::uint64_t budgetUs   = 16667;

        void                           record(Outcome outcome, std::uint64_t elapsedUs) {
            ++attempts;
            if (outcome == Outcome::BusyBeforeGrab) {
                ++totals.busyBeforeGrab;
                return;
            }
            durations[count++] = elapsedUs;
            totals.maxUs       = std::max(totals.maxUs, elapsedUs);
            if (elapsedUs > budgetUs)
                ++totals.overBudget;
            switch (outcome) {
                case Outcome::Published: ++totals.published; break;
                case Outcome::BusyAfterGrab: ++totals.busyAfterGrab; break;
                case Outcome::InvalidImage: ++totals.invalid; break;
                case Outcome::BusyBeforeGrab: break;
            }
        }

        bool ready() const {
            return attempts == windowSize;
        }

        Totals take() {
            if (count) {
                auto p95 = durations.begin() + (count * 95 + 99) / 100 - 1;
                std::nth_element(durations.begin(), p95, durations.begin() + count);
                totals.p95Us = *p95;
            }
            const auto result = totals;
            attempts = count = 0;
            totals           = {};
            return result;
        }

      private:
        std::array<std::uint64_t, windowSize> durations{};
        unsigned                              attempts = 0, count = 0;
        Totals                                totals{};
    };
} // namespace R1Frame
