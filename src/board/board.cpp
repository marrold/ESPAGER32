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

}  // namespace

void begin() {
    // Release output holds established before the previous deep sleep.
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(kSharedPeripheralPower);
    gpio_hold_dis(kTftBacklight);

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

void setBacklight(bool enabled) {
    // The board uses an AW9364. Holding the input low disables it; a rising
    // enable selects full brightness, which is sufficient for Stage 1.
    digitalWrite(kTftBacklight, enabled ? HIGH : LOW);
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

