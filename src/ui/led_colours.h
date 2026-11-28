#pragma once

#include <stdint.h>

namespace ui {

// Choices for the new-page light. The first entry turns it off.
struct LedColour {
    const char* name;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
};

constexpr LedColour kLedColours[] = {
    {"Off", 0, 0, 0},        {"Green", 0, 255, 0},    {"Yellow-green", 130, 255, 0},
    {"Yellow", 255, 190, 0}, {"Red", 255, 0, 0},      {"Blue", 0, 0, 255},
    {"Cyan", 0, 255, 255},   {"Purple", 180, 0, 255}, {"White", 255, 255, 255},
};
constexpr uint8_t kLedColourCount = sizeof(kLedColours) / sizeof(kLedColours[0]);
constexpr uint8_t kDefaultLedColour = 1U;  // Green.

}  // namespace ui
