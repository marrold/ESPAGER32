#include "light_sleep.h"

#include <driver/gpio.h>
#include <esp_sleep.h>

#include "board/pins.h"

namespace power {

void prepare() {
    const gpio_num_t retained[] = {
        board::kSharedPeripheralPower, board::kRfSwitch0,    board::kRfSwitch1,
        board::kCc1101Cs,              board::kSdCs,         board::kTftCs,
        board::kNrf24Cs,               board::kTftBacklight, board::kRgbData,
        board::kCc1101Gdo0,            board::kEncoderButton, board::kBackButton,
        board::kCc1101Gdo2,
    };
    for (const gpio_num_t pin : retained) gpio_sleep_sel_dis(pin);
}

Wake lightSleep(uint32_t maximumMs, bool watchPreamble) {
    gpio_wakeup_enable(board::kCc1101Gdo0, GPIO_INTR_HIGH_LEVEL);
    if (watchPreamble) gpio_wakeup_enable(board::kCc1101Gdo2, GPIO_INTR_HIGH_LEVEL);
    gpio_wakeup_enable(board::kEncoderButton, GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable(board::kBackButton, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(maximumMs) * 1000ULL);

    esp_light_sleep_start();

    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    const bool radio = gpio_get_level(board::kCc1101Gdo0) != 0;
    const bool preamble = watchPreamble && gpio_get_level(board::kCc1101Gdo2) != 0;
    const bool button = gpio_get_level(board::kEncoderButton) == 0 ||
                        gpio_get_level(board::kBackButton) == 0;

    gpio_wakeup_disable(board::kCc1101Gdo0);
    if (watchPreamble) gpio_wakeup_disable(board::kCc1101Gdo2);
    gpio_wakeup_disable(board::kEncoderButton);
    gpio_wakeup_disable(board::kBackButton);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);

    // A short press may already be released: a GPIO wake that is not the radio
    // was a button.
    if (button || (cause == ESP_SLEEP_WAKEUP_GPIO && !radio && !preamble)) return Wake::Button;
    if (radio) return Wake::Radio;
    return preamble ? Wake::Preamble : Wake::Timer;
}

}  // namespace power
