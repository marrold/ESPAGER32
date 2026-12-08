#pragma once

#include <SPI.h>
#include <stdint.h>

namespace board {

// Only run in builds with -DESPAGER32_RAIL_TEST=1 (see platformio.ini).
// A one-off experiment for POWER.md: whether the CC1101 is powered from the
// GPIO15 rail with the LEDs and amplifier, and how much that rail draws.
struct RailTest {
    enum class Radio : uint8_t { NotFound, Shared, Separate };
    Radio radio = Radio::NotFound;
    // Battery current with the rail on minus with it off, in tenths of a
    // milliamp. Only measured on battery.
    bool measured = false;
    int32_t railTenthsMa = 0;
    int32_t onTenthsMa = 0;   // Whole board, rail on.
    int32_t offTenthsMa = 0;  // Whole board, rail off.
};

// Call after board::begin() and beginBattery(), before the display or the
// radio is started: it starts and ends the SPI bus itself, and leaves the
// CC1101 reset. Takes about 7 seconds on battery, 0.3 seconds on USB.
RailTest runRailTest(SPIClass& spi);

const char* railRadioName(RailTest::Radio radio);

}  // namespace board
