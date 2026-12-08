#include "charger.h"

#include <Wire.h>

namespace board {

namespace {

constexpr uint8_t kChargerAddress = 0x6BU;
constexpr uint8_t kRegPowerPath = 0x09U;
constexpr uint8_t kRegStatus = 0x0BU;
constexpr uint8_t kRegInput = 0x11U;
constexpr uint8_t kRegDevice = 0x14U;
constexpr uint8_t kForceOptimiser = 0x80U;
constexpr uint8_t kBatfetDisable = 0x20U;
constexpr uint8_t kBatfetDelay = 0x08U;
constexpr uint8_t kPowerGood = 0x04U;
constexpr uint8_t kInputAttached = 0x80U;
constexpr uint8_t kPartNumberMask = 0x38U;  // Zero for the BQ25896.

bool readRegister(uint8_t address, uint8_t& value) {
    Wire.beginTransmission(kChargerAddress);
    Wire.write(address);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(kChargerAddress, static_cast<uint8_t>(1)) != 1) return false;
    value = Wire.read();
    return true;
}

bool writeRegister(uint8_t address, uint8_t value) {
    Wire.beginTransmission(kChargerAddress);
    Wire.write(address);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

// Guard against writing to some other part.
bool isExpectedCharger() {
    uint8_t device = 0;
    return readRegister(kRegDevice, device) && (device & kPartNumberMask) == 0U;
}

}  // namespace

bool readExternalPower(bool& present) {
    uint8_t status = 0;
    uint8_t input = 0;
    if (!isExpectedCharger() || !readRegister(kRegStatus, status) ||
        !readRegister(kRegInput, input)) {
        return false;
    }
    present = (status & kPowerGood) != 0U || (input & kInputAttached) != 0U;
    return true;
}

bool enterShippingMode() {
    uint8_t value = 0;
    if (!isExpectedCharger() || !readRegister(kRegPowerPath, value)) return false;
    // Disconnect immediately rather than after the optional delay.
    value &= static_cast<uint8_t>(~(kForceOptimiser | kBatfetDelay));
    return writeRegister(kRegPowerPath, value | kBatfetDisable);
}

bool cancelShippingMode() {
    uint8_t value = 0;
    if (!isExpectedCharger() || !readRegister(kRegPowerPath, value) ||
        (value & kBatfetDisable) == 0U) {
        return false;
    }
    value &= static_cast<uint8_t>(~(kForceOptimiser | kBatfetDisable));
    return writeRegister(kRegPowerPath, value);
}

}  // namespace board
