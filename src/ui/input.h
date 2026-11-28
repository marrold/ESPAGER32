#pragma once

#include <Arduino.h>

namespace ui {

struct InputEvents {
    int8_t encoder = 0;
    bool select = false;
    bool back = false;
};

class Input {
public:
    void begin();
    InputEvents poll();

private:
    struct DebouncedButton {
        bool stablePressed = false;
        bool sampledPressed = false;
        uint32_t changedAtMs = 0;

        bool update(bool pressed, uint32_t nowMs);
    };

    uint8_t encoderState_ = 0;
    int8_t encoderAccumulator_ = 0;
    DebouncedButton selectButton_;
    DebouncedButton backButton_;
};

}  // namespace ui

