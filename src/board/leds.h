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
    // Show charge progress whenever no alert is running: a comet circling in a
    // colour for the level, then steady green once nearly full.
    void setCharging(bool charging, uint8_t percent) {
        charging_ = charging;
        percent_ = percent;
    }
    void update(uint32_t nowMs);
    // Blank the ring, waiting until it has been sent.
    void off();
    // Whether an alert is running.
    bool active() const { return active_; }
    // Whether the processor must stay awake to finish with the LEDs.
    bool busy() const;

private:
    struct Colour {
        uint8_t red;
        uint8_t green;
        uint8_t blue;
    };

    static constexpr size_t kLeds = 8U;
    static constexpr size_t kSymbols = kLeds * 24U;

    static void drawComet(uint8_t (&levels)[kLeds], uint32_t step, uint8_t peak);
    // Returns false if the previous frame is still being sent.
    bool show(const uint8_t (&levels)[kLeds], const Colour& colour);

    rmt_data_t symbols_[kSymbols]{};
    uint32_t startedMs_ = 0;
    uint32_t lastFrameMs_ = 0;
    bool ready_ = false;
    bool active_ = false;
    bool charging_ = false;
    bool lit_ = false;
    uint8_t percent_ = 0;
    uint8_t red_ = 0;
    uint8_t green_ = 255;
    uint8_t blue_ = 0;
};

}  // namespace board
