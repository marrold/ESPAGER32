#pragma once

#include <Arduino.h>

namespace board {

void begin();
void setBacklight(bool enabled);
// 1 (dim) to 8 (full). Applies now if the backlight is on.
void setBrightness(uint8_t level);
const char* wakeCauseName(esp_sleep_wakeup_cause_t cause);
[[noreturn]] void enterDeepSleep();

}  // namespace board

