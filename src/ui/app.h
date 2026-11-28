#pragma once

#include <TFT_eSPI.h>

#include "input.h"
#include "pocsag/page_assembler.h"

namespace ui {

struct ReceiverStats {
    uint32_t syncs = 0;
    uint32_t overflows = 0;
    uint32_t edgesPerSecond = 0;
    int16_t rssiDbm = 0;
    uint8_t marcState = 0;
};

class App {
public:
    explicit App(TFT_eSPI& display);

    void begin(const char* wakeCause);
    void update(const InputEvents& events);
    void setReceiverStatus(bool ready, uint8_t partNumber, uint8_t version);
    void showPage(const pocsag::Page& page);
    void setReceiverStats(const ReceiverStats& stats);

private:
    enum class Screen {
        MainMenu,
        Receive,
        Placeholder,
        Power,
    };

    void draw();
    void drawHeader(const char* title);
    void drawMainMenu();
    void drawMainMenuItem(uint8_t index);
    void drawReceive();
    void drawReceiveStats();
    void drawPlaceholder();
    void drawPower();
    void drawPowerItem(uint8_t index);
    void moveSelection(int8_t amount, uint8_t itemCount);

    TFT_eSPI& display_;
    TFT_eSprite rowSprite_;
    Screen screen_ = Screen::MainMenu;
    uint8_t mainSelection_ = 0;
    uint8_t powerSelection_ = 0;
    const char* placeholderTitle_ = "";
    const char* wakeCause_ = "unknown";
    pocsag::Page latestPage_;
    uint32_t receivedPages_ = 0;
    ReceiverStats stats_;
    uint8_t radioPartNumber_ = 0xFF;
    uint8_t radioVersion_ = 0xFF;
    bool radioReady_ = false;
    bool havePage_ = false;
    bool dirty_ = true;
    bool rowSpriteReady_ = false;
};

}  // namespace ui

