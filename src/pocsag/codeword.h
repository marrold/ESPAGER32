#pragma once

#include <stdint.h>

namespace pocsag {

constexpr uint32_t kSyncCodeword = 0x7CD215D8U;
constexpr uint32_t kIdleCodeword = 0x7A89C197U;

enum class CodewordType : uint8_t {
    Address,
    Message,
    Idle,
};

struct DecodedCodeword {
    uint32_t raw = 0;
    uint32_t corrected = 0;
    uint8_t correctedBits = 0;
    bool valid = false;
    CodewordType type = CodewordType::Address;
};

// Validate and, where possible, correct a POCSAG BCH(31,21) codeword with
// even parity. The extended code corrects up to two flipped bits.
DecodedCodeword decodeCodeword(uint32_t raw);

// Exposed for native regression tests and diagnostics.
uint16_t bchSyndrome(uint32_t codeword);
bool hasEvenParity(uint32_t codeword);

}  // namespace pocsag

