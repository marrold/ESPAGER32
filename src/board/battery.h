#pragma once

#include <stdint.h>

namespace board {

struct BatteryStatus {
    bool valid = false;
    bool charging = false;
    uint8_t percent = 0;
    uint16_t millivolts = 0;
    int16_t milliamps = 0;  // Positive while charging.
};

// Read-only access to the BQ27220 fuel gauge. Its configuration is not changed.
void beginBattery();
BatteryStatus readBattery();

}  // namespace board
