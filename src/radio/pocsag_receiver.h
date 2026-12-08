#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "pocsag/page_assembler.h"
#include "pocsag/stream_decoder.h"
#include "radio/baud.h"

namespace radio {

class PocsagReceiver {
public:

    // Configure the radio, then capture and decode on a task pinned to core 0.
    bool begin(SPIClass& spi);
    // Retune. Applies at once if the radio is running; do not call while it is
    // listening for the sleeping processor. Uses SPI, like rssiDbm().
    void setFrequency(uint32_t hz);
    uint32_t frequency() const { return frequencyHz_; }
    // Change the speed, one of radio::kBauds. Like setFrequency().
    void setBaud(uint32_t baud);
    uint32_t baud() const { return baud_; }
    // Fetch the next decoded page, if any, with its signal strength.
    bool take(pocsag::Page& completed);
    // Call often while awake to measure the signal. Uses SPI, like rssiDbm().
    void sampleSignal();

    bool ready() const { return ready_; }
    uint8_t partNumber() const { return partNumber_; }
    uint8_t version() const { return version_; }
    uint32_t edgeOverflowCount() const { return edgeOverflows_; }
    // While the processor sleeps, the radio recovers the bits itself, raises
    // GDO0 on a sync word, and buffers the data. These replace the capture task.
    typedef void (*PageHandler)(const pocsag::Page& page);
    typedef void (*IdleHandler)();
    // With dutyCycle the radio sleeps too, waking about every 300 ms to check for
    // a preamble, which it signals on GDO2.
    void beginSleepListen(bool inverted, bool dutyCycle);
    // Call after a preamble signal: wait for the sync word that should follow.
    bool awaitSync(IdleHandler onIdle);
    void restartSleepListen();
    // Call when GDO0 is high: decode until the transmission ends. Returns false
    // if it was not a sync word after all.
    bool listen(PageHandler onPage, IdleHandler onIdle);
    void checkSleepListen();
    void endSleepListen();
    // Signal polarity of the last sync word seen: 1 inverted, 0 normal, -1 none.
    int8_t polarity() const { return polarity_; }

    uint32_t syncCount() const { return syncs_; }
    uint32_t edgeCount() const { return edgeCount_; }
    uint32_t droppedPageCount() const { return droppedPages_; }
    // These two use SPI, so call them only from the task that draws the display.
    int16_t rssiDbm();
    uint8_t marcState();

private:
    struct Edge {
        uint32_t timestampUs;
        bool level;
    };

    static constexpr uint16_t kEdgeBufferSize = 1024U;
    static constexpr uint8_t kPageQueueLength = 8U;
    static void onGdoEdge(void* receiver);
    static void receiveTask(void* receiver);
    void captureEdge();
    uint8_t receivedBytes();
    bool startCapture();
    bool update(pocsag::Page& completed);
    void addSignal(int16_t dbm);
    // Attach the current measurement to a page.
    void measure(pocsag::Page& page) const;

    bool resetChip();
    bool waitReady(uint32_t timeoutUs = 10000U) const;
    void strobe(uint8_t command);
    void writeRegister(uint8_t address, uint8_t value);
    uint8_t readRegister(uint8_t address, bool status = false);
    void configure();

    QueueHandle_t pages_ = nullptr;
    volatile uint32_t syncs_ = 0;
    volatile int8_t polarity_ = -1;
    volatile bool pauseRequested_ = false;
    volatile bool paused_ = false;
    pocsag::StreamDecoder sleepStream_;
    bool sleepInverted_ = true;
    bool dutyCycle_ = false;
    volatile uint32_t droppedPages_ = 0;
    // Set by the capture task while batches are arriving.
    volatile bool inTransmission_ = false;
    bool wasInTransmission_ = false;
    int32_t signalSum_ = 0;
    uint16_t signalCount_ = 0;
    uint32_t lastSampleMs_ = 0;
    SPIClass* spi_ = nullptr;
    SPISettings settings_{4000000U, MSBFIRST, SPI_MODE0};
    volatile Edge edges_[kEdgeBufferSize]{};
    volatile uint16_t edgeHead_ = 0;
    volatile uint16_t edgeTail_ = 0;
    volatile uint32_t edgeOverflows_ = 0;
    volatile uint32_t edgeCount_ = 0;
    uint32_t lastEdgeUs_ = 0;
    pocsag::StreamDecoder stream_;
    pocsag::EdgeBitDecoder edgeDecoder_{kDefaultBaud};
    volatile uint32_t baud_ = kDefaultBaud;
    uint32_t decoderBaud_ = kDefaultBaud;  // Owned by the capture task.
    uint8_t partNumber_ = 0xFF;
    uint8_t version_ = 0xFF;
    uint32_t frequencyHz_ = 438800000U;
    bool ready_ = false;
};

}  // namespace radio
