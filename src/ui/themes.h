#pragma once

#include <stdint.h>

namespace ui {

// Screen colours that do not change with the theme, in RGB565.
constexpr uint16_t kSelectedBackground = 0x18E3;

// The accent colour, used for highlights and drawn behind black text. Each has
// at least 4.5:1 contrast against black and the selected row (checked by the
// native tests).
struct Theme {
    const char* name;  // Also the value used by the serial protocol.
    uint16_t colour;   // RGB565.
};

constexpr Theme kThemes[] = {
    {"Blue", 0x04FF},   {"Cyan", 0x269D},   {"Green", 0x4EF0}, {"Lime", 0xA726},
    {"Yellow", 0xFE62}, {"Orange", 0xFC87}, {"Red", 0xFB8E},   {"Pink", 0xF396},
    {"Purple", 0xC43F}, {"White", 0xFFFF},
};
constexpr uint8_t kThemeCount = sizeof(kThemes) / sizeof(kThemes[0]);
constexpr uint8_t kDefaultTheme = 0U;

}  // namespace ui
