#include "leds.h"

#include "pins.h"

namespace board {

namespace {

constexpr uint32_t kFrameMs = 30U;
constexpr uint32_t kStepMs = 60U;
constexpr uint32_t kSpinMs = 1440U;  // Three turns.
constexpr uint32_t kFlashMs = 120U;
constexpr uint32_t kDurationMs = kSpinMs + 6U * kFlashMs;  // Three flashes.
constexpr uint32_t kChargeStepMs = 120U;
// Dimmer than an alert, as it may be lit for hours and slows charging.
constexpr uint8_t kChargeLevel = 64U;
constexpr uint8_t kMediumPercent = 25U;  // Red below this.
constexpr uint8_t kHighPercent = 75U;    // Yellow below this.
constexpr uint8_t kFullPercent = 95U;    // Steady above this.

}  // namespace

void PageLights::drawComet(uint8_t (&levels)[kLeds], uint32_t step, uint8_t peak) {
    const size_t head = step % kLeds;
    levels[head] = peak;
    levels[(head + kLeds - 1U) % kLeds] = static_cast<uint8_t>(peak * 90U / 255U);
    levels[(head + kLeds - 2U) % kLeds] = static_cast<uint8_t>(peak * 25U / 255U);
}

bool PageLights::begin() {
    // 10 MHz gives 0.1 us ticks.
    ready_ = rmtInit(kRgbData, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000U);
    off();
    return ready_;
}

void PageLights::start(uint32_t nowMs) {
    startedMs_ = nowMs;
    lastFrameMs_ = nowMs - kFrameMs;
    active_ = true;
}

void PageLights::update(uint32_t nowMs) {
    if (nowMs - lastFrameMs_ < kFrameMs) return;
    lastFrameMs_ = nowMs;
    if (active_ && nowMs - startedMs_ >= kDurationMs) active_ = false;

    uint8_t levels[kLeds] = {};
    Colour colour = {red_, green_, blue_};
    bool light = true;
    if (active_) {
        const uint32_t elapsed = nowMs - startedMs_;
        if (elapsed < kSpinMs) {
            drawComet(levels, elapsed / kStepMs, 255U);
        } else if (((elapsed - kSpinMs) / kFlashMs) % 2U == 0U) {
            for (uint8_t& level : levels) level = 255U;
        }
    } else if (charging_) {
        if (percent_ > kFullPercent) {
            colour = {0U, 255U, 0U};
            for (uint8_t& level : levels) level = kChargeLevel;
        } else {
            if (percent_ < kMediumPercent) {
                colour = {255U, 0U, 0U};
            } else if (percent_ < kHighPercent) {
                colour = {255U, 160U, 0U};
            } else {
                colour = {0U, 255U, 0U};
            }
            drawComet(levels, nowMs / kChargeStepMs, kChargeLevel);
        }
    } else if (lit_) {
        light = false;  // Send one blank frame.
    } else {
        return;
    }
    if (show(levels, colour)) lit_ = light;
}

void PageLights::off() {
    active_ = false;
    charging_ = false;
    if (!ready_) return;
    const uint8_t levels[kLeds] = {};
    while (!show(levels, {0U, 0U, 0U})) delay(1);
    while (!rmtTransmitCompleted(kRgbData)) delay(1);
    lit_ = false;
}

bool PageLights::busy() const {
    return active_ || lit_ || (ready_ && !rmtTransmitCompleted(kRgbData));
}

bool PageLights::show(const uint8_t (&levels)[kLeds], const Colour& colour) {
    if (!ready_ || !rmtTransmitCompleted(kRgbData)) return false;
    size_t symbol = 0;
    for (const uint8_t level : levels) {
        // WS2812 order is green, red, blue, most significant bit first.
        const uint32_t grb = (static_cast<uint32_t>(colour.green * level / 255U) << 16U) |
                             (static_cast<uint32_t>(colour.red * level / 255U) << 8U) |
                             static_cast<uint32_t>(colour.blue * level / 255U);
        for (int bit = 23; bit >= 0; --bit) {
            const bool one = (grb & (1UL << bit)) != 0U;
            symbols_[symbol].level0 = 1;
            symbols_[symbol].duration0 = one ? 8 : 4;
            symbols_[symbol].level1 = 0;
            symbols_[symbol].duration1 = one ? 4 : 8;
            ++symbol;
        }
    }
    return rmtWriteAsync(kRgbData, symbols_, kSymbols);
}

}  // namespace board
