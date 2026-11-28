#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "events.h"

namespace ui {

// Samples the encoder and buttons on its own task, so detents are not missed
// while the display or flash is busy.
class Input {
public:
    static constexpr uint32_t kLongPressMs = 600U;

    bool begin();
    bool take(InputEvents& events);
    // Ignore buttons currently held, such as the press that woke the processor.
    void ignoreHeld() { ignoreRequested_ = true; }

private:
    struct DebouncedButton {
        bool stablePressed = false;
        bool sampledPressed = false;
        uint32_t changedAtMs = 0;

        void reset(bool pressed);
        // Returns true when the debounced state changes.
        bool update(bool pressed, uint32_t nowMs);
    };

    static void task(void* input);
    InputEvents poll();

    void syncState();

    QueueHandle_t queue_ = nullptr;
    volatile bool ignoreRequested_ = false;
    uint8_t encoderState_ = 0;
    int8_t encoderAccumulator_ = 0;
    DebouncedButton selectButton_;
    DebouncedButton backButton_;
    uint32_t selectPressedAtMs_ = 0;
    bool selectConsumed_ = true;
};

}  // namespace ui
