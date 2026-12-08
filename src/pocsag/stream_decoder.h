#pragma once

#include <stdint.h>

#include "page_assembler.h"

namespace pocsag {

// Converts a raw, asynchronous POCSAG bit stream into 16-codeword batches.
// Sync polarity is detected automatically and sync words may contain up to two
// bit errors. A preamble is required for the first batch; each following batch
// must start with a sync word immediately, otherwise the transmission has ended.
class StreamDecoder {
public:
    void reset();
    bool feedBit(bool rawBit, Page& completed);

    // Start where a radio has already matched the first 16 bits of a sync word.
    // The following bits must complete it.
    void beginAfterHalfSync(bool inverted);
    // True when no batch is being received or awaited.
    bool idle() const { return !receivingBatch_ && !expectContinuationSync_; }
    bool inverted() const { return inverted_; }

    uint32_t syncCount() const { return syncCount_; }
    uint32_t batchCount() const { return batchCount_; }
    bool batchLocked() const { return receivingBatch_; }

private:
    void startBatch(bool inverted);

    PageAssembler assembler_;
    uint64_t transitions_ = 0;
    uint32_t syncWindow_ = 0;
    uint32_t codeword_ = 0;
    uint32_t syncCount_ = 0;
    uint32_t batchCount_ = 0;
    uint16_t preambleCountdown_ = 0;
    uint8_t continuationBits_ = 0;
    uint8_t codewordBits_ = 0;
    uint8_t codewordIndex_ = 0;
    bool previousRawBit_ = false;
    bool havePreviousRawBit_ = false;
    bool expectContinuationSync_ = false;
    bool receivingBatch_ = false;
    bool inverted_ = false;
};

// Reconstructs bit runs from CHANGE-edge timestamps on the CC1101
// asynchronous data output. Each bit is decided by which level occupied most of
// its window, so short glitches are outvoted. Rising edges nudge the window phase so
// crystal and transmitter error do not accumulate.
class EdgeBitDecoder {
public:
    static constexpr uint32_t kDefaultBaud = 1200U;

    explicit EdgeBitDecoder(uint32_t baud = kDefaultBaud) { setBaud(baud); }
    // Change the speed. Also resets.
    void setBaud(uint32_t baud) {
        periodQ8_ = static_cast<int32_t>((256000000U + baud / 2U) / baud);
        reset();
    }

    void reset();
    bool feedEdge(uint32_t timestampUs, bool levelAfterEdge, StreamDecoder& stream, Page& completed);

    // Emit any bits completed by timestampUs while the level has not changed,
    // so the end of a transmission does not wait for another edge.
    bool advance(uint32_t timestampUs, StreamDecoder& stream, Page& completed);

private:
    int32_t periodQ8_ = 0;  // Bit period in 1/256 us.
    uint32_t lastTimeUs_ = 0;
    int32_t windowQ8_ = 0;  // Time elapsed within the current bit window.
    int32_t highQ8_ = 0;    // Portion of that time spent high.
    bool level_ = false;
    bool haveEdge_ = false;
};

}  // namespace pocsag
