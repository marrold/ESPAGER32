#include "app.h"

#include <Arduino.h>

#include "board/board.h"

namespace ui {

namespace {

constexpr uint16_t kBackground = TFT_BLACK;
constexpr uint16_t kForeground = TFT_WHITE;
constexpr uint16_t kMuted = 0x8410;
constexpr uint16_t kAccent = 0x04FF;
constexpr uint16_t kSelectedBackground = 0x18E3;
constexpr int16_t kMenuRowHeight = 27;

constexpr const char* kMainItems[] = {"Receive", "Messages", "Settings", "Power"};
constexpr const char* kPowerItems[] = {"Deep sleep", "Cancel"};

template <size_t N>
constexpr uint8_t itemCount(const char* const (&)[N]) {
    return static_cast<uint8_t>(N);
}

}  // namespace

App::App(TFT_eSPI& display) : display_(display), rowSprite_(&display) {}

void App::begin(const char* wakeCause) {
    wakeCause_ = wakeCause;
    rowSprite_.setColorDepth(16);
    rowSpriteReady_ = rowSprite_.createSprite(display_.width(), kMenuRowHeight) != nullptr;
    if (!rowSpriteReady_) Serial.println("Warning: menu row sprite allocation failed");
    dirty_ = true;
    draw();
}

void App::setReceiverStatus(bool ready, uint8_t partNumber, uint8_t version) {
    radioReady_ = ready;
    radioPartNumber_ = partNumber;
    radioVersion_ = version;
    if (screen_ == Screen::Receive) dirty_ = true;
}

void App::setReceiverStats(const ReceiverStats& stats) {
    stats_ = stats;
    // Repaint only the two statistics rows to avoid full-screen tearing.
    if (screen_ == Screen::Receive && !dirty_) drawReceiveStats();
}

void App::showPage(const pocsag::Page& page) {
    latestPage_ = page;
    havePage_ = true;
    ++receivedPages_;
    screen_ = Screen::Receive;
    dirty_ = true;
}

void App::moveSelection(int8_t amount, uint8_t count) {
    uint8_t& selection = screen_ == Screen::Power ? powerSelection_ : mainSelection_;
    const uint8_t previous = selection;
    int next = static_cast<int>(selection) + amount;
    while (next < 0) next += count;
    next %= count;

    selection = static_cast<uint8_t>(next);
    if (selection == previous) return;

    // Navigation only changes two rows. Avoid repainting the entire display,
    // which visibly tears because the ST7789 has no frame-buffer synchronization.
    if (screen_ == Screen::Power) {
        drawPowerItem(previous);
        drawPowerItem(selection);
    } else {
        drawMainMenuItem(previous);
        drawMainMenuItem(selection);
    }
}

void App::update(const InputEvents& events) {
    if (events.back && screen_ != Screen::MainMenu) {
        screen_ = Screen::MainMenu;
        dirty_ = true;
    } else if (events.encoder != 0) {
        if (screen_ == Screen::MainMenu) {
            moveSelection(events.encoder, itemCount(kMainItems));
        } else if (screen_ == Screen::Power) {
            moveSelection(events.encoder, itemCount(kPowerItems));
        }
    }

    if (events.select) {
        if (screen_ == Screen::MainMenu) {
            if (mainSelection_ == itemCount(kMainItems) - 1) {
                screen_ = Screen::Power;
                powerSelection_ = 0;
            } else if (mainSelection_ == 0) {
                screen_ = Screen::Receive;
            } else {
                placeholderTitle_ = kMainItems[mainSelection_];
                screen_ = Screen::Placeholder;
            }
            dirty_ = true;
        } else if (screen_ == Screen::Power) {
            if (powerSelection_ == 0) {
                display_.fillScreen(kBackground);
                display_.setTextColor(kForeground, kBackground);
                display_.setTextDatum(MC_DATUM);
                display_.drawString("Sleeping...", display_.width() / 2, display_.height() / 2, 2);
                delay(150);
                display_.writecommand(0x28);  // DISPOFF
                display_.writecommand(0x10);  // SLPIN
                delay(120);
                board::enterDeepSleep();
            }
            screen_ = Screen::MainMenu;
            dirty_ = true;
        }
    }

    draw();
}

void App::draw() {
    if (!dirty_) return;
    dirty_ = false;

    display_.fillScreen(kBackground);
    switch (screen_) {
        case Screen::MainMenu:
            drawMainMenu();
            break;
        case Screen::Receive:
            drawReceive();
            break;
        case Screen::Placeholder:
            drawPlaceholder();
            break;
        case Screen::Power:
            drawPower();
            break;
    }
}

void App::drawReceive() {
    drawHeader("POCSAG 1200 RX");
    display_.setTextDatum(TL_DATUM);
    display_.setTextColor(kForeground, kBackground);
    display_.drawString("438.800 MHz", 8, 39, 2);

    display_.setTextColor(radioReady_ ? TFT_GREEN : TFT_RED, kBackground);
    if (radioReady_) {
        char chip[40];
        snprintf(chip, sizeof(chip), "CC1101 OK  P%02X V%02X", radioPartNumber_, radioVersion_);
        display_.drawString(chip, 8, 62, 1);
    } else {
        display_.drawString("CC1101 NOT FOUND", 8, 62, 1);
    }

    drawReceiveStats();

    if (!havePage_) {
        display_.setTextColor(kForeground, kBackground);
        display_.drawString(radioReady_ ? "Listening..." : "Check radio/power", 8, 111, 2);
        display_.setTextColor(kMuted, kBackground);
        display_.drawString("Waiting for a valid batch", 8, 138, 1);
        return;
    }

    display_.setTextColor(kAccent, kBackground);
    char address[48];
    snprintf(address, sizeof(address), "RIC %lu  F%u",
             static_cast<unsigned long>(latestPage_.ric), latestPage_.function);
    display_.drawString(address, 8, 104, 2);

    const std::string& text = latestPage_.alphanumeric.empty()
                                  ? latestPage_.numeric
                                  : latestPage_.alphanumeric;
    display_.setTextColor(kForeground, kBackground);
    constexpr size_t kCharactersPerLine = 50U;
    for (size_t offset = 0, line = 0; offset < text.size() && line < 4U;
         offset += kCharactersPerLine, ++line) {
        display_.drawString(text.substr(offset, kCharactersPerLine).c_str(),
                            8, 126 + static_cast<int16_t>(line * 11U), 1);
    }
}

void App::drawReceiveStats() {
    display_.setTextDatum(TL_DATUM);
    display_.setTextColor(kMuted, kBackground);
    display_.setTextPadding(display_.width() - 16);
    char line[64];
    snprintf(line, sizeof(line), "Pages %lu  Sync %lu  Ovf %lu",
             static_cast<unsigned long>(receivedPages_),
             static_cast<unsigned long>(stats_.syncs),
             static_cast<unsigned long>(stats_.overflows));
    display_.drawString(line, 8, 78, 1);
    snprintf(line, sizeof(line), "RSSI %d dBm  Edges/s %lu  State %02X", stats_.rssiDbm,
             static_cast<unsigned long>(stats_.edgesPerSecond), stats_.marcState);
    display_.drawString(line, 8, 90, 1);
    display_.setTextPadding(0);
}

void App::drawHeader(const char* title) {
    display_.fillRect(0, 0, display_.width(), 28, kAccent);
    display_.setTextDatum(ML_DATUM);
    display_.setTextColor(TFT_BLACK, kAccent);
    display_.drawString(title, 10, 14, 2);
}

void App::drawMainMenu() {
    drawHeader("POCSAG Receiver");

    for (uint8_t i = 0; i < itemCount(kMainItems); ++i) {
        drawMainMenuItem(i);
    }

    display_.setTextColor(kMuted, kBackground);
    display_.setTextDatum(BL_DATUM);
    display_.drawString(String("Wake: ") + wakeCause_, 8, display_.height() - 6, 1);
}

void App::drawMainMenuItem(uint8_t index) {
    const int16_t y = 48 + static_cast<int16_t>(index) * 27;
    const bool selected = index == mainSelection_;

    if (rowSpriteReady_) {
        rowSprite_.fillSprite(kBackground);
        if (selected) {
            rowSprite_.fillRoundRect(8, 2, display_.width() - 16, 23, 4, kSelectedBackground);
        }
        rowSprite_.setTextDatum(ML_DATUM);
        rowSprite_.setTextColor(selected ? kAccent : kForeground,
                                selected ? kSelectedBackground : kBackground);
        rowSprite_.drawString(kMainItems[index], 17, 12, 2);
        rowSprite_.pushSprite(0, y - 12);
    } else {
        display_.fillRect(0, y - 12, display_.width(), kMenuRowHeight, kBackground);
        if (selected) {
            display_.fillRoundRect(8, y - 10, display_.width() - 16, 23, 4, kSelectedBackground);
        }
        display_.setTextDatum(ML_DATUM);
        display_.setTextColor(selected ? kAccent : kForeground,
                              selected ? kSelectedBackground : kBackground);
        display_.drawString(kMainItems[index], 17, y, 2);
    }
}

void App::drawPlaceholder() {
    drawHeader(placeholderTitle_);
    display_.setTextDatum(MC_DATUM);
    display_.setTextColor(kForeground, kBackground);
    display_.drawString("Stage 1 placeholder", display_.width() / 2, 76, 2);
    display_.setTextColor(kMuted, kBackground);
    display_.drawString("Press Back to return", display_.width() / 2, 106, 1);
}

void App::drawPower() {
    drawHeader("Power");

    for (uint8_t i = 0; i < itemCount(kPowerItems); ++i) {
        drawPowerItem(i);
    }

    display_.setTextColor(kMuted, kBackground);
    display_.setTextDatum(BL_DATUM);
    display_.drawString("Wake with Back button", 8, display_.height() - 6, 1);
}

void App::drawPowerItem(uint8_t index) {
    const int16_t y = 55 + static_cast<int16_t>(index) * 34;
    const bool selected = index == powerSelection_;

    if (rowSpriteReady_) {
        rowSprite_.fillSprite(kBackground);
        if (selected) {
            rowSprite_.fillRoundRect(8, 1, display_.width() - 16, 25, 4, kSelectedBackground);
        }
        rowSprite_.setTextDatum(ML_DATUM);
        rowSprite_.setTextColor(selected ? kAccent : kForeground,
                                selected ? kSelectedBackground : kBackground);
        rowSprite_.drawString(kPowerItems[index], 17, 13, 2);
        rowSprite_.pushSprite(0, y - 13);
    } else {
        display_.fillRect(0, y - 13, display_.width(), kMenuRowHeight, kBackground);
        if (selected) {
            display_.fillRoundRect(8, y - 12, display_.width() - 16, 25, 4, kSelectedBackground);
        }
        display_.setTextDatum(ML_DATUM);
        display_.setTextColor(selected ? kAccent : kForeground,
                              selected ? kSelectedBackground : kBackground);
        display_.drawString(kPowerItems[index], 17, y, 2);
    }
}

}  // namespace ui

