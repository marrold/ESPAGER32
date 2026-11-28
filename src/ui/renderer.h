#pragma once

#include <TFT_eSPI.h>

#include <string>
#include <vector>

#include "board/battery.h"
#include "controller.h"
#include "storage/message_log.h"

namespace ui {

struct Diagnostics {
    bool radioReady = false;
    uint8_t partNumber = 0xFF;
    uint8_t version = 0xFF;
    uint8_t marcState = 0;
    int16_t rssiDbm = 0;
    uint32_t edgesPerSecond = 0;
    uint32_t syncs = 0;
    uint32_t pages = 0;
    uint32_t overflows = 0;
    uint32_t droppedPages = 0;
    bool storageReady = false;
    uint32_t failedWrites = 0;
    uint32_t clockNow = 0;  // Wall-clock seconds, or zero if unset.
    // Seconds since each event, or negative if it has not happened.
    int32_t clockSetAge = -1;
    int32_t pageHeardAge = -1;
    uint32_t sleeps = 0;
    uint8_t asleepPercent = 0;
    uint32_t radioWakes = 0;
    uint32_t falseWakes = 0;
    uint32_t preambleWakes = 0;
    uint32_t pagesAsleep = 0;
    bool usbHost = false;
    const char* wakeCause = "unknown";
};

// Draws the controller's state. Each frame is composed off screen and sent in
// one transfer.
class Renderer {
public:
    Renderer(TFT_eSPI& display, const storage::MessageLog& log)
        : display_(display), frame_(&display), paneA_(&display), paneB_(&display), log_(log) {}

    void begin();
    void draw(const Controller& controller, const board::BatteryStatus& battery,
              const Diagnostics& diagnostics, uint32_t nowMs);
    bool animating(const Controller& controller) const;
    size_t pageCount(const storage::Message& message);
    void showPoweringOff();
    void showBoot();

private:
    TFT_eSPI& canvas();
    std::vector<std::string> bodyLines(const storage::Message& message);
    void drawBar(const std::string& title, const Controller& controller,
                 const board::BatteryStatus& battery, uint32_t clockNow);
    void drawBattery(const board::BatteryStatus& battery, uint16_t background);
    void drawHome(const Controller& controller);
    void drawIcon(const uint8_t* alpha, int x, int y, uint16_t color);
    void drawList(const Controller& controller, uint32_t elapsedMs);
    // Draw a message with its top at the given row and its body scrolled down by
    // the given number of pixels.
    void drawMessage(TFT_eSPI& target, const storage::Message& message, int scroll, int top);
    void drawInfo(const storage::Message& message);
    void drawConfirm(const Controller& controller);
    void drawLevel(uint8_t level, uint8_t maximum, const std::string& label);
    void drawUnlock(const Controller& controller);
    void drawMenu(const std::vector<const char*>& items, size_t selected);
    void drawDiagnostics(const Diagnostics& diagnostics, const board::BatteryStatus& battery,
                         size_t top);
    void barText(const std::string& value, int x, uint16_t color, uint16_t background,
                 uint8_t datum);
    void text(const std::string& value, int x, int y, uint8_t font, uint16_t color,
              uint8_t datum = TL_DATUM);

    TFT_eSPI& display_;
    TFT_eSprite frame_;
    // Outgoing and incoming message views for the horizontal slide.
    TFT_eSprite paneA_;
    TFT_eSprite paneB_;
    TFT_eSprite* incoming_ = &paneA_;
    TFT_eSprite* outgoing_ = &paneB_;
    const storage::MessageLog& log_;
    bool buffered_ = false;
    bool panes_ = false;
    uint32_t shownId_ = 0;
    size_t shownPage_ = 0;  // Scroll position, in lines.
    float scroll_ = 0.0f;   // Animated body offset, in pixels.
    float slide_ = 1.0f;  // Progress from 0 to 1.
    int slideDirection_ = 1;
    float homePosition_ = 0.0f;
    uint32_t lastFrameMs_ = 0;
};

}  // namespace ui
