#pragma once

#include <stdint.h>

#include "codeword.h"

namespace pocsag {

struct Address {
    uint32_t ric = 0;
    uint8_t function = 0;
};

// Decode an address codeword at its position in a 16-codeword batch. A frame
// consists of two codewords, so codeword indexes 0/1 are frame 0, 2/3 frame 1,
// and so on.
bool decodeAddress(const DecodedCodeword& codeword, uint8_t batchCodewordIndex, Address& address);

}  // namespace pocsag

