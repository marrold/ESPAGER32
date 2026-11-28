#include "leds.h"

#include "pins.h"

namespace board {

namespace {

constexpr uint32_t kFrameMs = 30U;
constexpr uint32_t kStepMs = 60U;
constexpr uint32_t kSpinMs = 1440U;  // Three turns.
constexpr uint32_t kFlashMs = 120U;
constexpr uint32_t kDurationMs = kSpinMs + 6U * kFlashMs;  // Three flashes.

}  // namespace

bool PageLights::begin() {
    // 10 MHz gives 0.1 us ticks.
    ready_ = rmtInit(kRgbData, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000U);
    const uint8_t off[kLeds] = {};
    show(off);
    return ready_;
}

void PageLights::start(uint32_t nowMs) {
    startedMs_ = nowMs;
    lastFrameMs_ = nowMs - kFrameMs;
    active_ = true;
}

void PageLights::update(uint32_t nowMs) {
    if (!active_ || nowMs - lastFrameMs_ < kFrameMs) return;
    lastFrameMs_ = nowMs;
    const uint32_t elapsed = nowMs - startedMs_;

    uint8_t levels[kLeds] = {};
    if (elapsed >= kDurationMs) {
        active_ = false;
    } else if (elapsed < kSpinMs) {
        const size_t head = (elapsed / kStepMs) % kLeds;
        levels[head] = 255U;
        levels[(head + kLeds - 1U) % kLeds] = 90U;
        levels[(head + kLeds - 2U) % kLeds] = 25U;
    } else if (((elapsed - kSpinMs) / kFlashMs) % 2U == 0U) {
        for (uint8_t& level : levels) level = 255U;
    }
    show(levels);
}

void PageLights::show(const uint8_t (&levels)[kLeds]) {
    if (!ready_ || !rmtTransmitCompleted(kRgbData)) return;
    size_t symbol = 0;
    for (const uint8_t level : levels) {
        // WS2812 order is green, red, blue, most significant bit first.
        const uint32_t grb = (static_cast<uint32_t>(green_ * level / 255U) << 16U) |
                             (static_cast<uint32_t>(red_ * level / 255U) << 8U) |
                             static_cast<uint32_t>(blue_ * level / 255U);
        for (int bit = 23; bit >= 0; --bit) {
            const bool one = (grb & (1UL << bit)) != 0U;
            symbols_[symbol].level0 = 1;
            symbols_[symbol].duration0 = one ? 8 : 4;
            symbols_[symbol].level1 = 0;
            symbols_[symbol].duration1 = one ? 4 : 8;
            ++symbol;
        }
    }
    rmtWriteAsync(kRgbData, symbols_, kSymbols);
}

}  // namespace board
