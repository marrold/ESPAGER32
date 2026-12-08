#include "rail_test.h"

#include <Arduino.h>

#include "battery.h"
#include "charger.h"
#include "pins.h"

namespace board {

namespace {

constexpr uint8_t kSync1 = 0x04U;
constexpr uint8_t kSync1Reset = 0xD3U;  // Power-on value.
constexpr uint8_t kMarker = 0x5AU;
constexpr uint8_t kPartnum = 0x30U;
constexpr uint8_t kVersion = 0x31U;
constexpr uint8_t kSres = 0x30U;
constexpr uint8_t kSidle = 0x36U;
constexpr uint32_t kRailOffMs = 300U;
// The gauge updates its current once a second.
constexpr uint32_t kSettleMs = 1200U;
constexpr int kReadings = 3;

const SPISettings kSettings{1000000U, MSBFIRST, SPI_MODE0};

void startBus(SPIClass& spi) {
    spi.begin(kSpiClock, kSpiMiso, kSpiMosi, -1);
    pinMode(kCc1101Cs, OUTPUT);
    digitalWrite(kCc1101Cs, HIGH);
}

bool select(SPIClass& spi) {
    spi.beginTransaction(kSettings);
    digitalWrite(kCc1101Cs, LOW);
    const uint32_t started = micros();
    while (digitalRead(kSpiMiso) == HIGH) {
        if (micros() - started > 2000U) return false;
    }
    return true;
}

void deselect(SPIClass& spi) {
    digitalWrite(kCc1101Cs, HIGH);
    spi.endTransaction();
}

bool strobe(SPIClass& spi, uint8_t command) {
    const bool ok = select(spi);
    if (ok) spi.transfer(command);
    deselect(spi);
    return ok;
}

bool readRegister(SPIClass& spi, uint8_t address, bool status, uint8_t& value) {
    const bool ok = select(spi);
    if (ok) {
        spi.transfer(address | (status ? 0xC0U : 0x80U));
        value = spi.transfer(0U);
    }
    deselect(spi);
    return ok;
}

bool writeRegister(SPIClass& spi, uint8_t address, uint8_t value) {
    const bool ok = select(spi);
    if (ok) {
        spi.transfer(address);
        spi.transfer(value);
    }
    deselect(spi);
    return ok;
}

bool reset(SPIClass& spi) {
    if (!strobe(spi, kSres)) return false;
    delay(2);
    return strobe(spi, kSidle);
}

// Average battery current, in tenths of a milliamp (negative while
// discharging).
bool measureCurrent(int32_t& tenths) {
    delay(kSettleMs);
    int32_t sum = 0;
    for (int i = 0; i < kReadings; ++i) {
        if (i != 0) delay(1000);
        const BatteryStatus status = readBattery();
        if (!status.valid) return false;
        sum += status.milliamps;
    }
    tenths = sum * 10 / kReadings;
    return true;
}

// Nothing the processor drives may power the radio through its pins while the
// rail is off, or it could stay alive and look separately powered.
void releasePins(SPIClass& spi) {
    spi.end();
    const gpio_num_t low[] = {kCc1101Cs, kSpiMosi, kSpiClock, kRfSwitch0, kRfSwitch1, kRgbData};
    for (const gpio_num_t pin : low) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
    }
    pinMode(kSpiMiso, INPUT);
}

}  // namespace

RailTest runRailTest(SPIClass& spi) {
    RailTest result;
    startBus(spi);
    uint8_t part = 0xFFU;
    uint8_t version = 0xFFU;
    uint8_t marker = 0U;
    if (!reset(spi) || !readRegister(spi, kPartnum, true, part) ||
        !readRegister(spi, kVersion, true, version) || part != 0x00U || version == 0x00U ||
        version == 0xFFU || !writeRegister(spi, kSync1, kMarker) ||
        !readRegister(spi, kSync1, false, marker) || marker != kMarker) {
        spi.end();
        return result;
    }

    bool external = true;
    const bool onBattery = readExternalPower(external) && !external;
    if (onBattery) result.measured = measureCurrent(result.onTenthsMa);

    releasePins(spi);
    digitalWrite(kSharedPeripheralPower, LOW);
    if (result.measured) {
        result.measured = measureCurrent(result.offTenthsMa);
    } else {
        delay(kRailOffMs);
    }
    digitalWrite(kSharedPeripheralPower, HIGH);
    delay(10);

    digitalWrite(kCc1101Cs, HIGH);
    digitalWrite(kRfSwitch0, HIGH);
    digitalWrite(kRfSwitch1, HIGH);
    startBus(spi);
    uint8_t after = 0U;
    const bool answered = readRegister(spi, kSync1, false, after);
    // A chip that lost power either does not answer until reset or has its
    // power-on value back.
    result.radio = answered && after == kMarker ? RailTest::Radio::Separate : RailTest::Radio::Shared;
    if (!answered || after != kSync1Reset) {
        Serial.printf("Rail test: SYNC1 read %s 0x%02X after the rail was off\n",
                      answered ? "as" : "failed,", after);
    }
    reset(spi);
    spi.end();
    if (result.measured) result.railTenthsMa = result.offTenthsMa - result.onTenthsMa;
    return result;
}

const char* railRadioName(RailTest::Radio radio) {
    switch (radio) {
        case RailTest::Radio::Shared:
            return "Shared";
        case RailTest::Radio::Separate:
            return "Separate";
        default:
            return "Not found";
    }
}

}  // namespace board
