#pragma once

#include <stdint.h>

#include <string>

#include "address.h"
#include "message.h"

namespace pocsag {

struct Page {
    uint32_t ric = 0;
    uint8_t function = 0;
    std::string numeric;
    std::string alphanumeric;
    uint16_t correctedBits = 0;
    uint16_t uncorrectableCodewords = 0;
    // Signal strength, filled in by the radio. Zero if not measured.
    int16_t rssiDbm = 0;
};

class PageAssembler {
public:
    void reset();

    // Feed one of the 16 codewords following a batch sync. Returns true and
    // populates completed when an idle word or a new address closes a page.
    bool feed(uint32_t rawCodeword, uint8_t batchCodewordIndex, Page& completed);

    // Explicitly close a page at end-of-reception. Batch boundaries alone must
    // not call this because a message may continue into the next batch.
    bool finish(Page& completed);
    bool active() const { return active_; }

private:
    void start(const Address& address, uint8_t correctedBits);

    bool active_ = false;
    Page current_;
    MessageDecoder message_;
};

}  // namespace pocsag

