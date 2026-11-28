#include "nfc.h"

#include <Wire.h>
#include <driver/gpio.h>

#include "pins.h"

namespace board {

namespace {

constexpr uint8_t kPn532Address = 0x24U;

bool responds() {
    // The first access can only wake the chip, so try twice.
    for (int attempt = 0; attempt < 2; ++attempt) {
        Wire.beginTransmission(kPn532Address);
        if (Wire.endTransmission() == 0) return true;
        delay(2);
    }
    return false;
}

}  // namespace

NfcPowerDown powerDownNfc() {
    NfcPowerDown result;
    pinMode(kNfcReset, OUTPUT);
    digitalWrite(kNfcReset, HIGH);
    delay(10);
    result.respondedBefore = responds();

    digitalWrite(kNfcReset, LOW);
    delay(2);
    result.respondsAfter = responds();
    // Stay low through light sleep.
    gpio_sleep_sel_dis(kNfcReset);
    return result;
}

}  // namespace board
