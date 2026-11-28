#include "page_assembler.h"

namespace pocsag {

void PageAssembler::reset() {
    active_ = false;
    current_ = Page{};
    message_.reset();
}

void PageAssembler::start(const Address& address, uint8_t correctedBits) {
    active_ = true;
    current_ = Page{};
    current_.ric = address.ric;
    current_.function = address.function;
    current_.correctedBits = correctedBits;
    message_.reset();
}

bool PageAssembler::feed(uint32_t rawCodeword, uint8_t batchCodewordIndex, Page& completed) {
    const DecodedCodeword codeword = decodeCodeword(rawCodeword);
    if (!codeword.valid) {
        if (active_) ++current_.uncorrectableCodewords;
        return false;
    }

    if (codeword.type == CodewordType::Idle) return finish(completed);

    if (codeword.type == CodewordType::Address) {
        Address address;
        if (!decodeAddress(codeword, batchCodewordIndex, address)) return false;

        const bool hadCompletedPage = finish(completed);
        start(address, codeword.correctedBits);
        return hadCompletedPage;
    }

    if (!active_) return false;
    current_.correctedBits += codeword.correctedBits;
    message_.append(codeword);
    return false;
}

bool PageAssembler::finish(Page& completed) {
    if (!active_) return false;
    current_.numeric = message_.numeric();
    current_.alphanumeric = message_.alphanumeric();
    completed = current_;
    active_ = false;
    current_ = Page{};
    message_.reset();
    return true;
}

}  // namespace pocsag

