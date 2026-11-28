#include "board.h"

#include <TFT_eSPI.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "pins.h"

namespace board {

namespace {

void deselectSpiDevices() {
    const gpio_num_t chipSelects[] = {kCc1101Cs, kSdCs, kTftCs, kNrf24Cs};
    for (const gpio_num_t pin : chipSelects) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, HIGH);
    }
}

constexpr uint8_t kDriverSteps = 16U;
uint8_t wantedStep = kDriverSteps;
uint8_t currentStep = 0;  // Zero is off.
portMUX_TYPE backlightLock = portMUX_INITIALIZER_UNLOCKED;

// The AW9364 turns on at full current. Each short low pulse then steps it down
// one of 16 levels, wrapping round. Holding it low for 3 ms turns it off.
void applyStep(uint8_t step) {
    if (step == 0U) {
        digitalWrite(kTftBacklight, LOW);
        delay(3);
        currentStep = 0;
        return;
    }
    if (currentStep == 0U) {
        digitalWrite(kTftBacklight, HIGH);
        delayMicroseconds(30);
        currentStep = kDriverSteps;
    }
    const uint8_t pulses = (currentStep + kDriverSteps - step) % kDriverSteps;
    for (uint8_t i = 0; i < pulses; ++i) {
        // A stretched low pulse would turn the driver off.
        portENTER_CRITICAL(&backlightLock);
        digitalWrite(kTftBacklight, LOW);
        delayMicroseconds(2);
        digitalWrite(kTftBacklight, HIGH);
        portEXIT_CRITICAL(&backlightLock);
        delayMicroseconds(2);
    }
    currentStep = step;
}

}  // namespace

void begin() {
    // Release output holds established before the previous deep sleep.
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(kSharedPeripheralPower);
    gpio_hold_dis(kTftBacklight);
    gpio_hold_dis(kNfcReset);

    // Keep bus clients deselected before any library starts the shared SPI bus.
    deselectSpiDevices();

    pinMode(kSharedPeripheralPower, OUTPUT);
    digitalWrite(kSharedPeripheralPower, HIGH);

    // Do not clock an uninitialised WS2812 input during board bring-up.
    pinMode(kRgbData, OUTPUT);
    digitalWrite(kRgbData, LOW);

    pinMode(kTftBacklight, OUTPUT);
    setBacklight(false);

    pinMode(kEncoderA, INPUT_PULLUP);
    pinMode(kEncoderB, INPUT_PULLUP);
    pinMode(kEncoderButton, INPUT_PULLUP);
    pinMode(kBackButton, INPUT_PULLUP);

    // Select the 434 MHz path deterministically even though Stage 1 does not
    // start the radio. This prevents the RF switch inputs from floating.
    pinMode(kRfSwitch1, OUTPUT);
    pinMode(kRfSwitch0, OUTPUT);
    digitalWrite(kRfSwitch1, HIGH);
    digitalWrite(kRfSwitch0, HIGH);
}

void setBacklight(bool enabled) { applyStep(enabled ? wantedStep : 0U); }

void setBrightness(uint8_t level) {
    if (level < 1U) level = 1U;
    if (level > kDriverSteps / 2U) level = kDriverSteps / 2U;
    wantedStep = static_cast<uint8_t>(level * 2U);
    if (currentStep != 0U) applyStep(wantedStep);
}

const char* wakeCauseName(esp_sleep_wakeup_cause_t cause) {
    switch (cause) {
        case ESP_SLEEP_WAKEUP_EXT0:
            return "back button";
        case ESP_SLEEP_WAKEUP_EXT1:
            return "external GPIO";
        case ESP_SLEEP_WAKEUP_TIMER:
            return "timer";
        case ESP_SLEEP_WAKEUP_UNDEFINED:
            return "power-on/reset";
        default:
            return "other";
    }
}

[[noreturn]] void enterDeepSleep() {
    setBacklight(false);

    // Prevent a held button from causing an immediate wake loop.
    while (digitalRead(kBackButton) == LOW) {
        delay(10);
    }
    delay(50);

    digitalWrite(kSharedPeripheralPower, LOW);
    gpio_hold_en(kSharedPeripheralPower);
    gpio_hold_en(kTftBacklight);
    digitalWrite(kNfcReset, LOW);
    gpio_hold_en(kNfcReset);
    gpio_deep_sleep_hold_en();

    rtc_gpio_deinit(kBackButton);
    rtc_gpio_init(kBackButton);
    rtc_gpio_set_direction(kBackButton, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(kBackButton);
    rtc_gpio_pulldown_dis(kBackButton);

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    esp_sleep_enable_ext0_wakeup(kBackButton, LOW);
    Serial.flush();
    esp_deep_sleep_start();

    // esp_deep_sleep_start() never returns.
    abort();
}

}  // namespace board

