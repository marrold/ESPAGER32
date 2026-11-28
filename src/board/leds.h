#pragma once

#include <Arduino.h>

namespace board {

// The ring of WS2812 LEDs around the encoder, driven by the RMT peripheral so
// that updates do not block. The shared peripheral rail must be powered.
class PageLights {
public:
    bool begin();
    // Spin a comet around the ring, then flash it.
    void start(uint32_t nowMs);
    // A colour of black disables the animation.
    void setColour(uint8_t red, uint8_t green, uint8_t blue) {
        red_ = red;
        green_ = green;
        blue_ = blue;
    }
    void update(uint32_t nowMs);
    bool active() const { return active_; }

private:
    static constexpr size_t kLeds = 8U;
    static constexpr size_t kSymbols = kLeds * 24U;

    void show(const uint8_t (&levels)[kLeds]);

    rmt_data_t symbols_[kSymbols]{};
    uint32_t startedMs_ = 0;
    uint32_t lastFrameMs_ = 0;
    bool ready_ = false;
    bool active_ = false;
    uint8_t red_ = 0;
    uint8_t green_ = 255;
    uint8_t blue_ = 0;
};

}  // namespace board
