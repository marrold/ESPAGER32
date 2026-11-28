#include "message.h"

namespace pocsag {

namespace {

char numericCharacter(uint8_t value) {
    if (value <= 9U) return static_cast<char>('0' + value);
    constexpr char kSymbols[] = {'*', 'U', ' ', '-', ')', '('};
    return kSymbols[value - 10U];
}

}  // namespace

void MessageDecoder::reset() {
    numeric_.clear();
    alphanumeric_.clear();
    numericValue_ = 0;
    numericBitCount_ = 0;
    alphaValue_ = 0;
    alphaBitCount_ = 0;
    alphaFinished_ = false;
}

bool MessageDecoder::append(const DecodedCodeword& codeword) {
    if (!codeword.valid || codeword.type != CodewordType::Message) return false;

    const uint32_t payload = (codeword.corrected >> 11U) & 0xFFFFFU;
    // POCSAG transmits the most significant payload bit first, while the bits
    // inside each numeric nibble or 7-bit character are least-significant first.
    for (int bit = 19; bit >= 0; --bit) {
        const bool value = (payload & (1UL << bit)) != 0U;
        appendNumericBit(value);
        appendAlphaBit(value);
    }
    return true;
}

void MessageDecoder::appendNumericBit(bool bit) {
    if (bit) numericValue_ |= static_cast<uint8_t>(1U << numericBitCount_);
    ++numericBitCount_;
    if (numericBitCount_ == 4U) {
        numeric_ += numericCharacter(numericValue_);
        numericValue_ = 0;
        numericBitCount_ = 0;
    }
}

void MessageDecoder::appendAlphaBit(bool bit) {
    if (alphaFinished_) return;
    if (bit) alphaValue_ |= static_cast<uint8_t>(1U << alphaBitCount_);
    ++alphaBitCount_;
    if (alphaBitCount_ != 7U) return;

    // ETX/EOT and NUL are commonly used as padding/termination. Do not append
    // the remainder of a padded codeword once one is seen.
    if (alphaValue_ == 0x00U || alphaValue_ == 0x03U || alphaValue_ == 0x04U) {
        alphaFinished_ = true;
    } else if (alphaValue_ == '\r') {
        // Ignore CR; a following LF carries the visible line break.
    } else if (alphaValue_ == '\n' || (alphaValue_ >= 0x20U && alphaValue_ <= 0x7EU)) {
        alphanumeric_ += static_cast<char>(alphaValue_);
    } else {
        alphanumeric_ += '?';
    }

    alphaValue_ = 0;
    alphaBitCount_ = 0;
}

}  // namespace pocsag

