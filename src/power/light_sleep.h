#pragma once

#include <stdint.h>

namespace power {

enum class Wake { Radio, Preamble, Button, Timer };

// Keep the pins that power and receive with the radio in their normal state
// while asleep.
void prepare();

// Sleep until the radio raises GDO0 (or GDO2, if watching for a preamble), a
// button is pressed, or the time passes. Memory and peripherals are retained.
Wake lightSleep(uint32_t maximumMs, bool watchPreamble);

}  // namespace power
