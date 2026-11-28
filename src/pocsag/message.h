#pragma once

#include <stdint.h>

#include <string>

#include "codeword.h"

namespace pocsag {

class MessageDecoder {
public:
    void reset();
    bool append(const DecodedCodeword& codeword);

    const std::string& numeric() const { return numeric_; }
    const std::string& alphanumeric() const { return alphanumeric_; }

private:
    void appendNumericBit(bool bit);
    void appendAlphaBit(bool bit);

    std::string numeric_;
    std::string alphanumeric_;
    uint8_t numericValue_ = 0;
    uint8_t numericBitCount_ = 0;
    uint8_t alphaValue_ = 0;
    uint8_t alphaBitCount_ = 0;
    bool alphaFinished_ = false;
};

}  // namespace pocsag

