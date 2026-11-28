#include "codeword.h"

namespace pocsag {

namespace {

// x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1
constexpr uint32_t kBchGenerator = 0x769U;

DecodedCodeword makeResult(uint32_t raw, uint32_t corrected, uint8_t correctedBits) {
    DecodedCodeword result;
    result.raw = raw;
    result.corrected = corrected;
    result.correctedBits = correctedBits;
    result.valid = true;
    if (corrected == kIdleCodeword) {
        result.type = CodewordType::Idle;
    } else {
        result.type = (corrected & 0x80000000U) != 0U ? CodewordType::Message : CodewordType::Address;
    }
    return result;
}

bool isValid(uint32_t codeword) {
    return bchSyndrome(codeword) == 0U && hasEvenParity(codeword);
}

}  // namespace

uint16_t bchSyndrome(uint32_t codeword) {
    // Bit zero is the overall parity bit. Divide bits 31..1 (the 31-bit BCH
    // word) by the degree-10 generator and return the remainder.
    uint32_t remainder = codeword >> 1U;
    for (int bit = 30; bit >= 10; --bit) {
        if ((remainder & (1UL << bit)) != 0U) {
            remainder ^= kBchGenerator << (bit - 10);
        }
    }
    return static_cast<uint16_t>(remainder & 0x3FFU);
}

bool hasEvenParity(uint32_t codeword) {
#if defined(__GNUC__)
    return __builtin_parity(codeword) == 0;
#else
    bool odd = false;
    while (codeword != 0U) {
        odd = !odd;
        codeword &= codeword - 1U;
    }
    return !odd;
#endif
}

DecodedCodeword decodeCodeword(uint32_t raw) {
    if (isValid(raw)) return makeResult(raw, raw, 0);

    // Exhaustively test every one- and two-bit error mask. At 512 baud there
    // are only 16 codewords per second, so this small bounded search is cheap
    // on the ESP32 and avoids a large syndrome lookup table.
    for (uint8_t first = 0; first < 32; ++first) {
        const uint32_t candidate = raw ^ (1UL << first);
        if (isValid(candidate)) return makeResult(raw, candidate, 1);
    }

    for (uint8_t first = 0; first < 31; ++first) {
        for (uint8_t second = static_cast<uint8_t>(first + 1U); second < 32; ++second) {
            const uint32_t candidate = raw ^ (1UL << first) ^ (1UL << second);
            if (isValid(candidate)) return makeResult(raw, candidate, 2);
        }
    }

    DecodedCodeword result;
    result.raw = raw;
    result.corrected = raw;
    return result;
}

}  // namespace pocsag

