#pragma once

#include <Arduino.h>

namespace board {

void begin();
void setBacklight(bool enabled);
const char* wakeCauseName(esp_sleep_wakeup_cause_t cause);
[[noreturn]] void enterDeepSleep();

}  // namespace board

