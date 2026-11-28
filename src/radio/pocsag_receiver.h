#pragma once

#include <Arduino.h>
#include <SPI.h>

#include "pocsag/page_assembler.h"
#include "pocsag/stream_decoder.h"

namespace radio {

class PocsagReceiver {
public:
    static constexpr uint32_t kFrequencyHz = 438800000U;
    static constexpr uint32_t kBaud = 1200U;  // The rate MMDVM transmits.

    bool begin(SPIClass& spi);
    bool update(pocsag::Page& completed);

    bool ready() const { return ready_; }
    uint8_t partNumber() const { return partNumber_; }
    uint8_t version() const { return version_; }
    uint32_t edgeOverflowCount() const { return edgeOverflows_; }
    uint32_t syncCount() const { return stream_.syncCount(); }
    uint32_t batchCount() const { return stream_.batchCount(); }
    uint32_t edgeCount() const { return edgeCount_; }
    int16_t rssiDbm();
    uint8_t marcState();

private:
    struct Edge {
        uint32_t timestampUs;
        bool level;
    };

    static constexpr uint16_t kEdgeBufferSize = 1024U;
    static void IRAM_ATTR onGdoEdge();
    void captureEdge();

    bool resetChip();
    bool waitReady(uint32_t timeoutUs = 10000U) const;
    void strobe(uint8_t command);
    void writeRegister(uint8_t address, uint8_t value);
    uint8_t readRegister(uint8_t address, bool status = false);
    void configure();

    static PocsagReceiver* instance_;
    SPIClass* spi_ = nullptr;
    SPISettings settings_{4000000U, MSBFIRST, SPI_MODE0};
    volatile Edge edges_[kEdgeBufferSize]{};
    volatile uint16_t edgeHead_ = 0;
    volatile uint16_t edgeTail_ = 0;
    volatile uint32_t edgeOverflows_ = 0;
    uint32_t edgeCount_ = 0;
    uint32_t lastEdgeUs_ = 0;
    pocsag::StreamDecoder stream_;
    pocsag::EdgeBitDecoder edgeDecoder_{kBaud};
    uint8_t partNumber_ = 0xFF;
    uint8_t version_ = 0xFF;
    bool ready_ = false;
};

}  // namespace radio
