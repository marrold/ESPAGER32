#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>

#include "audio/beeper.h"
#include "board/board.h"
#include "radio/pocsag_receiver.h"
#include "ui/app.h"
#include "ui/input.h"

namespace {

TFT_eSPI display;
ui::Input input;
ui::App app(display);
radio::PocsagReceiver receiver;
audio::Beeper beeper;
pocsag::Page receivedPage;
uint32_t lastStatsMs = 0;
uint32_t lastEdgeCount = 0;

void reportReceiverStats() {
    const uint32_t now = millis();
    const uint32_t elapsed = now - lastStatsMs;
    if (!receiver.ready() || elapsed < 1000U) return;
    lastStatsMs = now;

    ui::ReceiverStats stats;
    const uint32_t edges = receiver.edgeCount();
    stats.edgesPerSecond = (edges - lastEdgeCount) * 1000U / elapsed;
    lastEdgeCount = edges;
    stats.syncs = receiver.syncCount();
    stats.overflows = receiver.edgeOverflowCount();
    stats.rssiDbm = receiver.rssiDbm();
    stats.marcState = receiver.marcState();
    app.setReceiverStats(stats);
}

}  // namespace

void setup() {
    // Never let logging stall reception or the UI. With USB connected but no
    // program reading it, the default timeout blocks each write for seconds.
    Serial.setTxBufferSize(2048);
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
    delay(150);

    const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
    Serial.printf("T-Embed POCSAG Receiver\nWake cause: %s (%d)\n",
                  board::wakeCauseName(wakeCause), static_cast<int>(wakeCause));

    board::begin();

    display.init();
    // Match Bruce's T-Embed-CC1101 panel startup sequence. This panel can miss
    // the first command immediately after initialization.
    display.setRotation(3);
    display.invertDisplay(true);
    display.setRotation(3);
    display.setTextWrap(false);
    display.fillScreen(TFT_BLACK);
    board::setBacklight(true);

    if (!beeper.begin()) Serial.println("Warning: speaker initialisation failed");

    input.begin();
    app.begin(board::wakeCauseName(wakeCause));

    const bool radioReady = receiver.begin(display.getSPIinstance());
    app.setReceiverStatus(radioReady, receiver.partNumber(), receiver.version());
    Serial.printf("CC1101: %s, part 0x%02X, version 0x%02X, 438.800 MHz, %lu baud\n",
                  radioReady ? "ready" : "not found", receiver.partNumber(), receiver.version(),
                  static_cast<unsigned long>(radio::PocsagReceiver::kBaud));

    Serial.printf("Display: %d x %d\n", display.width(), display.height());
    Serial.println("Ready");
}

void loop() {
    if (receiver.update(receivedPage)) {
        Serial.printf("POCSAG page: RIC=%lu function=%u alpha=\"%s\" numeric=\"%s\"\n",
                      static_cast<unsigned long>(receivedPage.ric), receivedPage.function,
                      receivedPage.alphanumeric.c_str(), receivedPage.numeric.c_str());
        beeper.beep();
        app.showPage(receivedPage);
    }
    beeper.update();
    reportReceiverStats();
    app.update(input.poll());
    delay(1);
}
