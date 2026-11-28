#pragma once

namespace board {

struct NfcPowerDown {
    bool respondedBefore;  // Answered on I2C while out of reset.
    bool respondsAfter;    // Still answers while held in reset.
};

// Hold the unused PN532 NFC controller in its hard power-down state. Call after
// the I2C bus has started.
NfcPowerDown powerDownNfc();

}  // namespace board
