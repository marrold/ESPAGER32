#pragma once

#include <TFT_eSPI.h>

#include <string>
#include <vector>

#include "board/battery.h"
#include "themes.h"
#include "controller.h"
#include "storage/message_log.h"

namespace ui {

// One decoded page, whatever became of it, for the Rx list list.
struct Reception {
    enum class Kind : uint8_t { Stored, Repeat, Unlisted, Time, Rubric, Ident };
    uint32_t ric = 0;
    std::string transmitter;  // From a DAPNET transmitter ident page, or empty.
    uint8_t function = 0;
    int16_t rssiDbm = 0;   // Zero if not measured.
    uint32_t atMs = 0;     // millis() when heard.
    uint32_t clock = 0;    // Wall-clock seconds, or zero if the clock was unset.
    Kind kind = Kind::Stored;
};
constexpr size_t kMaxReceptions = 20U;

struct Diagnostics {
    std::vector<Reception> receptions;  // Newest first, at most kMaxReceptions.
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
    // Battery current while asleep and not receiving, in tenths of a milliamp,
    // averaged since the battery saver level last changed. Zero if not measured.
    uint32_t sleepTenthsMa = 0;
    // The boot-time GPIO15 rail experiment (POWER.md).
    const char* railRadio = "--";
    bool railMeasured = false;
    int32_t railTenthsMa = 0;
    bool pluggedIn = false;
    uint32_t frequencyHz = 0;
    uint32_t baud = 0;
    uint32_t filteredPages = 0;  // Pages to RICs that are not configured.
    const char* wakeCause = "unknown";
};

// Draws the controller's state. Each frame is composed off screen and sent in
// one transfer.
class Renderer {
public:
    Renderer(TFT_eSPI& display, const storage::MessageLog& log, const config::RicTable& rics)
        : display_(display),
          frame_(&display),
          paneA_(&display),
          paneB_(&display),
          log_(log),
          rics_(rics) {}

    void begin();
    void draw(const Controller& controller, const board::BatteryStatus& battery,
              const Diagnostics& diagnostics, uint32_t nowMs);
    bool animating(const Controller& controller) const;
    size_t pageCount(const storage::Message& message);
    void showPoweringOff();
    // The owner is shown below the version, if set.
    void showBoot(const std::string& owner = std::string());
    void setTheme(uint8_t index);
    void showRebooting();
    // A full-screen message with a smaller line below it.
    void showNotice(const char* title, const char* detail);

private:
    TFT_eSPI& canvas();
    uint16_t accent_ = kThemes[kDefaultTheme].colour;
    bool german_ = false;  // Spell out German characters in messages.
    std::vector<std::string> bodyLines(const storage::Message& message);
    void drawBar(const std::string& title, const Controller& controller,
                 const board::BatteryStatus& battery, uint32_t clockNow);
    // Returns the left edge of what it drew.
    int drawBattery(const board::BatteryStatus& battery, uint16_t background);
    // The mute symbol, ending at the given x.
    void drawMuted(int right, uint16_t color);
    void drawHome(const Controller& controller);
    void drawSettingsHome(const Controller& controller);
    // Icons in a row that slides to the selected one, with its label below.
    // badges holds counts for the first items; showDots adds a position row.
    void drawCarousel(const uint8_t* const* icons, const char* const* labels, int count,
                      int selected, float position, const std::vector<size_t>& badges,
                      bool showDots);
    void drawIcon(const uint8_t* alpha, int x, int y, uint16_t color);
    // At half size: 36 by 32 pixels.
    void drawSmallIcon(const uint8_t* alpha, int x, int y, uint16_t color);
    void drawList(const Controller& controller, uint32_t elapsedMs);
    // Draw a message with its top at the given row and its body scrolled down by
    // the given number of pixels.
    void drawMessage(TFT_eSPI& target, const storage::Message& message, int scroll, int top);
    void drawInfo(const storage::Message& message);
    void drawConfirm(const Controller& controller);
    void drawLevel(uint8_t level, uint8_t maximum, const std::string& label);
    void drawUnlock(const Controller& controller);
    // Each row may have a short note at its right-hand end.
    void drawMenu(const std::vector<const char*>& items, size_t selected,
                  const std::vector<std::string>& notes = std::vector<std::string>());
    void drawGroups(const Controller& controller);
    void drawRics(const Controller& controller, uint32_t frequencyHz);
    void drawRubrics(const Controller& controller);
    void drawReceptions(const Controller& controller, const Diagnostics& diagnostics,
                        uint32_t nowMs);
    // Shorten text with ".." until it fits the width.
    std::string fitted(TFT_eSPI& target, std::string value, int width, uint8_t font);
    void drawDiagnostics(const Diagnostics& diagnostics, const board::BatteryStatus& battery,
                         size_t top, uint32_t nowMs);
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
    const config::RicTable& rics_;
    storage::Scope scope_;  // The list the shown message belongs to.
    bool buffered_ = false;
    bool panes_ = false;
    uint32_t shownId_ = 0;
    size_t shownPage_ = 0;  // Scroll position, in lines.
    float scroll_ = 0.0f;   // Animated body offset, in pixels.
    float slide_ = 1.0f;  // Progress from 0 to 1.
    int slideDirection_ = 1;
    float homePosition_ = 0.0f;
    float settingsPosition_ = 0.0f;
    uint32_t lastFrameMs_ = 0;
};

}  // namespace ui
