#pragma once

#include <Arduino.h>

namespace board {

// Shared SPI bus.
static constexpr gpio_num_t kSpiMosi = GPIO_NUM_9;
static constexpr gpio_num_t kSpiMiso = GPIO_NUM_10;
static constexpr gpio_num_t kSpiClock = GPIO_NUM_11;

// SPI chip selects. Every inactive device must remain deselected.
static constexpr gpio_num_t kCc1101Cs = GPIO_NUM_12;
static constexpr gpio_num_t kSdCs = GPIO_NUM_13;
static constexpr gpio_num_t kTftCs = GPIO_NUM_41;
static constexpr gpio_num_t kNrf24Cs = GPIO_NUM_44;

static constexpr gpio_num_t kTftDc = GPIO_NUM_16;
static constexpr gpio_num_t kTftBacklight = GPIO_NUM_21;

static constexpr gpio_num_t kEncoderA = GPIO_NUM_4;
static constexpr gpio_num_t kEncoderB = GPIO_NUM_5;
static constexpr gpio_num_t kEncoderButton = GPIO_NUM_0;
static constexpr gpio_num_t kBackButton = GPIO_NUM_6;

// I2C bus with the battery fuel gauge.
static constexpr gpio_num_t kI2cSda = GPIO_NUM_8;
static constexpr gpio_num_t kI2cScl = GPIO_NUM_18;

// PN532 NFC controller reset (RSTPD_N), active low. Unused: held low.
static constexpr gpio_num_t kNfcReset = GPIO_NUM_45;

// I2S speaker amplifier. GPIO40 must not also be configured as the TFT reset.
static constexpr gpio_num_t kSpeakerBitClock = GPIO_NUM_46;
static constexpr gpio_num_t kSpeakerWordSelect = GPIO_NUM_40;
static constexpr gpio_num_t kSpeakerData = GPIO_NUM_7;

static constexpr gpio_num_t kSharedPeripheralPower = GPIO_NUM_15;
static constexpr gpio_num_t kRgbData = GPIO_NUM_14;

static constexpr gpio_num_t kCc1101Gdo0 = GPIO_NUM_3;
static constexpr gpio_num_t kCc1101Gdo2 = GPIO_NUM_38;
static constexpr gpio_num_t kRfSwitch1 = GPIO_NUM_47;
static constexpr gpio_num_t kRfSwitch0 = GPIO_NUM_48;

}  // namespace board

