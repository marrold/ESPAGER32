#pragma once

#include <stdint.h>

namespace power {

enum class Wake { Radio, Button, Timer };

// Keep the pins that power and receive with the radio in their normal state
// while asleep.
void prepare();

// Sleep until the radio raises GDO0, a button is pressed, or the time passes.
// Memory and peripherals are retained.
Wake lightSleep(uint32_t maximumMs);

}  // namespace power
