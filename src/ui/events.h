#pragma once

#include <stdint.h>

namespace ui {

struct InputEvents {
    int8_t encoder = 0;
    bool select = false;      // Short press, reported on release.
    bool longSelect = false;  // Reported once while still held.
    bool back = false;
};

}  // namespace ui
