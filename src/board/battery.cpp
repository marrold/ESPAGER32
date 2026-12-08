#include "battery.h"

#include <Wire.h>

#include "pins.h"

namespace board {

namespace {

constexpr uint8_t kGaugeAddress = 0x55U;
constexpr uint8_t kVoltage = 0x08U;
constexpr uint8_t kCurrent = 0x0CU;
constexpr uint8_t kAverageCurrent = 0x14U;
constexpr uint8_t kStateOfCharge = 0x2CU;

bool readWord(uint8_t command, uint16_t& value) {
    Wire.beginTransmission(kGaugeAddress);
    Wire.write(command);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(kGaugeAddress, static_cast<uint8_t>(2)) != 2) return false;
    const uint8_t low = Wire.read();
    const uint8_t high = Wire.read();
    value = static_cast<uint16_t>(low | (high << 8U));
    return true;
}

}  // namespace

void beginBattery() {
    Wire.begin(kI2cSda, kI2cScl);
    Wire.setTimeOut(20);
}

BatteryStatus readBattery() {
    BatteryStatus status;
    uint16_t percent = 0;
    uint16_t voltage = 0;
    uint16_t current = 0;
    if (!readWord(kStateOfCharge, percent) || !readWord(kVoltage, voltage) ||
        !readWord(kCurrent, current) || percent > 100U) {
        return status;
    }
    status.valid = true;
    status.percent = static_cast<uint8_t>(percent);
    status.millivolts = voltage;
    status.milliamps = static_cast<int16_t>(current);
    status.charging = status.milliamps > 0;
    return status;
}

bool readAverageCurrent(int16_t& milliamps) {
    uint16_t value = 0;
    if (!readWord(kAverageCurrent, value)) return false;
    milliamps = static_cast<int16_t>(value);
    return true;
}

}  // namespace board
