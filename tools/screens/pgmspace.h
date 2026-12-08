// Host stand-in: flash and RAM are the same thing here.
#pragma once

#include <stdint.h>

#define PROGMEM
#define pgm_read_byte(address) (*reinterpret_cast<const uint8_t*>(address))
