#include "address.h"

namespace pocsag {

bool decodeAddress(const DecodedCodeword& codeword, uint8_t batchCodewordIndex, Address& address) {
    if (!codeword.valid || codeword.type != CodewordType::Address || batchCodewordIndex >= 16U) {
        return false;
    }

    const uint32_t addressField = (codeword.corrected >> 13U) & 0x3FFFFU;
    const uint8_t frame = batchCodewordIndex / 2U;
    address.ric = (addressField << 3U) | frame;
    address.function = static_cast<uint8_t>((codeword.corrected >> 11U) & 0x03U);
    return true;
}

}  // namespace pocsag

