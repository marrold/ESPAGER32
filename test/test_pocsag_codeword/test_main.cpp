#include <unity.h>

#include "pocsag/address.h"
#include "pocsag/codeword.h"
#include "pocsag/message.h"
#include "pocsag/page_assembler.h"
#include "pocsag/stream_decoder.h"

#include <string>
#include <vector>

namespace {

constexpr uint32_t kBchGenerator = 0x769U;

uint32_t encodeCodeword(uint32_t information21) {
    uint32_t bch = (information21 & 0x1FFFFFU) << 10U;
    uint32_t remainder = bch;
    for (int bit = 30; bit >= 10; --bit) {
        if ((remainder & (1UL << bit)) != 0U) {
            remainder ^= kBchGenerator << (bit - 10);
        }
    }
    bch |= remainder & 0x3FFU;

    uint32_t codeword = bch << 1U;
    if (!pocsag::hasEvenParity(codeword)) codeword |= 1U;
    return codeword;
}

uint32_t makeAddressCodeword(uint32_t ric, uint8_t function) {
    const uint32_t addressField = (ric >> 3U) & 0x3FFFFU;
    const uint32_t information21 = (addressField << 2U) | (function & 0x03U);
    return encodeCodeword(information21);
}

std::vector<uint32_t> encodeMessageBits(const std::vector<bool>& bits) {
    std::vector<uint32_t> words;
    for (size_t offset = 0; offset < bits.size(); offset += 20U) {
        uint32_t payload = 0;
        for (size_t index = 0; index < 20U; ++index) {
            payload <<= 1U;
            if (offset + index < bits.size() && bits[offset + index]) payload |= 1U;
        }
        words.push_back(encodeCodeword(0x100000U | payload));
    }
    return words;
}

std::vector<bool> alphaBits(const std::string& text) {
    std::vector<bool> bits;
    for (const char character : text) {
        const uint8_t value = static_cast<uint8_t>(character);
        for (uint8_t bit = 0; bit < 7U; ++bit) bits.push_back((value & (1U << bit)) != 0U);
    }
    // Add EOT so padding in the final codeword is not presented as text.
    for (uint8_t bit = 0; bit < 7U; ++bit) bits.push_back((0x04U & (1U << bit)) != 0U);
    return bits;
}

std::vector<bool> numericBits(const std::string& text) {
    std::vector<bool> bits;
    for (const char character : text) {
        const uint8_t value = static_cast<uint8_t>(character - '0');
        for (uint8_t bit = 0; bit < 4U; ++bit) bits.push_back((value & (1U << bit)) != 0U);
    }
    return bits;
}

void appendWordBits(std::vector<bool>& bits, uint32_t word, bool inverted = false) {
    for (int bit = 31; bit >= 0; --bit) {
        const bool value = (word & (1UL << bit)) != 0U;
        bits.push_back(inverted ? !value : value);
    }
}

std::vector<bool> makePageBatch(bool inverted) {
    std::vector<bool> bits;
    for (uint16_t bit = 0; bit < 96U; ++bit) bits.push_back(((bit & 1U) != 0U) ^ inverted);
    appendWordBits(bits, pocsag::kSyncCodeword, inverted);

    constexpr uint32_t ric = 123456U;  // Frame 0.
    appendWordBits(bits, makeAddressCodeword(ric, 2U), inverted);
    const std::vector<uint32_t> message = encodeMessageBits(alphaBits("AIR TEST"));
    for (const uint32_t word : message) appendWordBits(bits, word, inverted);
    appendWordBits(bits, pocsag::kIdleCodeword, inverted);
    for (size_t index = 2U + message.size(); index < 16U; ++index) {
        appendWordBits(bits, pocsag::kIdleCodeword, inverted);
    }
    return bits;
}

void test_known_protocol_words_are_valid() {
    const pocsag::DecodedCodeword idle = pocsag::decodeCodeword(pocsag::kIdleCodeword);
    TEST_ASSERT_TRUE(idle.valid);
    TEST_ASSERT_EQUAL_UINT8(0, idle.correctedBits);
    TEST_ASSERT_EQUAL(static_cast<int>(pocsag::CodewordType::Idle), static_cast<int>(idle.type));

    TEST_ASSERT_EQUAL_UINT16(0, pocsag::bchSyndrome(pocsag::kSyncCodeword));
    TEST_ASSERT_TRUE(pocsag::hasEvenParity(pocsag::kSyncCodeword));
}

void test_corrects_every_single_bit_position() {
    const uint32_t original = makeAddressCodeword(123456U, 2U);
    for (uint8_t bit = 0; bit < 32; ++bit) {
        const pocsag::DecodedCodeword decoded = pocsag::decodeCodeword(original ^ (1UL << bit));
        TEST_ASSERT_TRUE(decoded.valid);
        TEST_ASSERT_EQUAL_UINT32(original, decoded.corrected);
        TEST_ASSERT_EQUAL_UINT8(1, decoded.correctedBits);
    }
}

void test_corrects_representative_double_bit_errors() {
    const uint32_t original = makeAddressCodeword(765432U, 1U);
    const uint8_t pairs[][2] = {{0, 1}, {0, 31}, {1, 2}, {5, 19}, {11, 30}, {17, 29}};
    for (const auto& pair : pairs) {
        const uint32_t damaged = original ^ (1UL << pair[0]) ^ (1UL << pair[1]);
        const pocsag::DecodedCodeword decoded = pocsag::decodeCodeword(damaged);
        TEST_ASSERT_TRUE(decoded.valid);
        TEST_ASSERT_EQUAL_UINT32(original, decoded.corrected);
        TEST_ASSERT_EQUAL_UINT8(2, decoded.correctedBits);
    }
}

void test_extracts_ric_function_and_frame() {
    // RIC low three bits identify frame 5, so use either codeword slot in that frame.
    constexpr uint32_t ric = 123453U;
    const uint32_t raw = makeAddressCodeword(ric, 3U);
    const pocsag::DecodedCodeword decoded = pocsag::decodeCodeword(raw);

    pocsag::Address address;
    TEST_ASSERT_TRUE(pocsag::decodeAddress(decoded, 10U, address));
    TEST_ASSERT_EQUAL_UINT32(ric, address.ric);
    TEST_ASSERT_EQUAL_UINT8(3, address.function);
}

void test_rejects_message_as_address() {
    const uint32_t message = encodeCodeword(0x100000U | 0x12345U);
    const pocsag::DecodedCodeword decoded = pocsag::decodeCodeword(message);
    TEST_ASSERT_TRUE(decoded.valid);
    TEST_ASSERT_EQUAL(static_cast<int>(pocsag::CodewordType::Message), static_cast<int>(decoded.type));

    pocsag::Address address;
    TEST_ASSERT_FALSE(pocsag::decodeAddress(decoded, 0U, address));
}

void test_decodes_alphanumeric_across_codewords() {
    const std::vector<uint32_t> words = encodeMessageBits(alphaBits("TEST PAGE"));
    TEST_ASSERT_TRUE(words.size() >= 3U);

    pocsag::MessageDecoder message;
    for (const uint32_t word : words) {
        TEST_ASSERT_TRUE(message.append(pocsag::decodeCodeword(word)));
    }
    TEST_ASSERT_EQUAL_STRING("TEST PAGE", message.alphanumeric().c_str());
}

void test_decodes_numeric_symbols() {
    const std::vector<uint32_t> words = encodeMessageBits(numericBits("1234567890"));
    TEST_ASSERT_EQUAL_UINT32(2U, words.size());

    pocsag::MessageDecoder message;
    for (const uint32_t word : words) {
        TEST_ASSERT_TRUE(message.append(pocsag::decodeCodeword(word)));
    }
    TEST_ASSERT_EQUAL_STRING("1234567890", message.numeric().c_str());
}

void test_assembles_page_until_idle() {
    constexpr uint32_t ric = 424245U;  // Frame 5.
    const uint32_t addressWord = makeAddressCodeword(ric, 2U);
    const std::vector<uint32_t> messageWords = encodeMessageBits(alphaBits("HELLO"));

    pocsag::PageAssembler assembler;
    pocsag::Page page;
    TEST_ASSERT_FALSE(assembler.feed(addressWord, 10U, page));
    TEST_ASSERT_TRUE(assembler.active());
    for (const uint32_t word : messageWords) {
        TEST_ASSERT_FALSE(assembler.feed(word, 11U, page));
    }
    TEST_ASSERT_TRUE(assembler.feed(pocsag::kIdleCodeword, 12U, page));
    TEST_ASSERT_FALSE(assembler.active());
    TEST_ASSERT_EQUAL_UINT32(ric, page.ric);
    TEST_ASSERT_EQUAL_UINT8(2U, page.function);
    TEST_ASSERT_EQUAL_STRING("HELLO", page.alphanumeric.c_str());
    TEST_ASSERT_EQUAL_UINT16(0U, page.uncorrectableCodewords);
}

void test_new_address_finishes_previous_page() {
    const uint32_t firstAddress = makeAddressCodeword(1000U, 0U);
    const uint32_t secondAddress = makeAddressCodeword(2001U, 1U);

    pocsag::PageAssembler assembler;
    pocsag::Page page;
    TEST_ASSERT_FALSE(assembler.feed(firstAddress, 0U, page));
    TEST_ASSERT_TRUE(assembler.feed(secondAddress, 2U, page));
    TEST_ASSERT_EQUAL_UINT32(1000U, page.ric);
    TEST_ASSERT_TRUE(assembler.active());

    TEST_ASSERT_TRUE(assembler.finish(page));
    TEST_ASSERT_EQUAL_UINT32(2001U, page.ric);
}

void test_stream_detects_normal_and_inverted_batches() {
    for (const bool inverted : {false, true}) {
        pocsag::StreamDecoder stream;
        pocsag::Page page;
        bool pageReady = false;
        for (const bool bit : makePageBatch(inverted)) {
            if (stream.feedBit(bit, page)) pageReady = true;
        }
        TEST_ASSERT_TRUE(pageReady);
        TEST_ASSERT_EQUAL_UINT32(123456U, page.ric);
        TEST_ASSERT_EQUAL_UINT8(2U, page.function);
        TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
        TEST_ASSERT_EQUAL_UINT32(1U, stream.syncCount());
        TEST_ASSERT_EQUAL_UINT32(1U, stream.batchCount());
    }
}

// Plays a bit stream through the edge decoder. Every high bit can be stretched
// into its neighbours, and every seventh bit can carry a short inverted glitch.
bool decodeEdges(const std::vector<bool>& bits, int32_t skewUs, uint32_t glitchUs, pocsag::Page& page,
                 uint32_t startUs = 1000U, uint32_t baud = 1200U) {
    pocsag::StreamDecoder stream;
    pocsag::EdgeBitDecoder edges(baud);
    bool pageReady = false;
    bool level = false;
    edges.feedEdge(startUs, level, stream, page);
    for (size_t index = 0; index < bits.size(); ++index) {
        const uint32_t start = 10000U + static_cast<uint32_t>(index * 1000000ULL / baud);
        if (bits[index] != level) {
            level = bits[index];
            const uint32_t at = level ? start - skewUs : start + skewUs;
            if (edges.feedEdge(at, level, stream, page)) pageReady = true;
        }
        if (glitchUs != 0U && index % 7U == 3U) {
            if (edges.feedEdge(start + 250000U / baud, !level, stream, page)) pageReady = true;
            if (edges.feedEdge(start + 250000U / baud + glitchUs, level, stream, page)) pageReady = true;
        }
    }
    const uint32_t end = 10000U + static_cast<uint32_t>(bits.size() * 1000000ULL / baud);
    if (edges.advance(end + 5000U, stream, page)) pageReady = true;
    return pageReady;
}

void test_edge_decoder_recovers_supported_baud_rates() {
    for (const uint32_t baud : {512U, 1200U, 2400U}) {
        pocsag::Page page;
        TEST_ASSERT_TRUE(decodeEdges(makePageBatch(false), 0, 0U, page, 1000U, baud));
        TEST_ASSERT_EQUAL_UINT32(123456U, page.ric);
        TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
    }
}

void test_edge_decoder_tolerates_glitches() {
    pocsag::Page page;
    TEST_ASSERT_TRUE(decodeEdges(makePageBatch(false), 0, 120U, page));
    TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
    TEST_ASSERT_EQUAL_UINT16(0U, page.correctedBits);
}

void test_edge_decoder_tolerates_duty_cycle_skew() {
    // Vary the initial clock phase across a whole bit, with either level long.
    for (const int32_t skewUs : {-170, 170}) {
        for (uint32_t startUs = 1000U; startUs < 1833U; startUs += 52U) {
            pocsag::Page page;
            TEST_ASSERT_TRUE(decodeEdges(makePageBatch(false), skewUs, 0U, page, startUs));
            TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
        }
    }
}

void test_stream_resumes_after_hardware_half_sync() {
    for (const bool inverted : {false, true}) {
        const std::vector<bool> bits = makePageBatch(inverted);
        pocsag::StreamDecoder stream;
        pocsag::Page page;
        stream.beginAfterHalfSync(inverted);
        bool pageReady = false;
        // Skip the preamble and the 16 sync bits the radio consumed.
        for (size_t index = 96U + 16U; index < bits.size(); ++index) {
            TEST_ASSERT_FALSE(stream.idle());
            if (stream.feedBit(bits[index], page)) pageReady = true;
        }
        TEST_ASSERT_TRUE(pageReady);
        TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
        for (size_t index = 0; index < 32U; ++index) stream.feedBit(false, page);
        TEST_ASSERT_TRUE(stream.idle());
    }
}

void test_stream_gives_up_on_false_half_sync() {
    pocsag::StreamDecoder stream;
    pocsag::Page page;
    stream.beginAfterHalfSync(true);
    for (size_t index = 0; index < 16U; ++index) {
        TEST_ASSERT_FALSE(stream.feedBit((index % 3U) == 0U, page));
    }
    TEST_ASSERT_TRUE(stream.idle());
    TEST_ASSERT_EQUAL_UINT32(0U, stream.syncCount());
}

void test_stream_tolerates_two_sync_bit_errors() {
    std::vector<bool> bits = makePageBatch(false);
    bits[96 + 3] = !bits[96 + 3];
    bits[96 + 20] = !bits[96 + 20];
    pocsag::StreamDecoder stream;
    pocsag::Page page;
    bool pageReady = false;
    for (const bool bit : bits) {
        if (stream.feedBit(bit, page)) pageReady = true;
    }
    TEST_ASSERT_TRUE(pageReady);
    TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
}

void test_stream_finishes_page_ending_on_batch_boundary() {
    std::vector<bool> bits;
    for (uint16_t bit = 0; bit < 96U; ++bit) bits.push_back((bit & 1U) != 0U);
    appendWordBits(bits, pocsag::kSyncCodeword);
    // The address sits in the last frame, so no idle word follows the message.
    for (size_t index = 0; index < 14U; ++index) appendWordBits(bits, pocsag::kIdleCodeword);
    appendWordBits(bits, makeAddressCodeword(1007U, 0U));
    appendWordBits(bits, encodeMessageBits(alphaBits("A")).front());
    for (size_t index = 0; index < 32U; ++index) bits.push_back(false);

    pocsag::StreamDecoder stream;
    pocsag::Page page;
    bool pageReady = false;
    for (const bool bit : bits) {
        if (stream.feedBit(bit, page)) pageReady = true;
    }
    TEST_ASSERT_TRUE(pageReady);
    TEST_ASSERT_EQUAL_UINT32(1007U, page.ric);
    TEST_ASSERT_EQUAL_STRING("A", page.alphanumeric.c_str());
}

void test_edge_decoder_switches_speed() {
    pocsag::EdgeBitDecoder edges(1200U);
    edges.setBaud(2400U);
    pocsag::StreamDecoder stream;
    pocsag::Page page;
    // A 2400-baud preamble and batch decode after switching.
    const std::vector<bool> bits = makePageBatch(false);
    bool level = false;
    bool ready = false;
    edges.feedEdge(1000U, level, stream, page);
    for (size_t index = 0; index < bits.size(); ++index) {
        const uint32_t start = 10000U + static_cast<uint32_t>(index * 1000000ULL / 2400U);
        if (bits[index] != level) {
            level = bits[index];
            if (edges.feedEdge(start, level, stream, page)) ready = true;
        }
    }
    const uint32_t end = 10000U + static_cast<uint32_t>(bits.size() * 1000000ULL / 2400U);
    if (edges.advance(end + 5000U, stream, page)) ready = true;
    TEST_ASSERT_TRUE(ready);
    TEST_ASSERT_EQUAL_STRING("AIR TEST", page.alphanumeric.c_str());
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_edge_decoder_switches_speed);
    RUN_TEST(test_known_protocol_words_are_valid);
    RUN_TEST(test_corrects_every_single_bit_position);
    RUN_TEST(test_corrects_representative_double_bit_errors);
    RUN_TEST(test_extracts_ric_function_and_frame);
    RUN_TEST(test_rejects_message_as_address);
    RUN_TEST(test_decodes_alphanumeric_across_codewords);
    RUN_TEST(test_decodes_numeric_symbols);
    RUN_TEST(test_assembles_page_until_idle);
    RUN_TEST(test_new_address_finishes_previous_page);
    RUN_TEST(test_stream_detects_normal_and_inverted_batches);
    RUN_TEST(test_edge_decoder_recovers_supported_baud_rates);
    RUN_TEST(test_edge_decoder_tolerates_glitches);
    RUN_TEST(test_edge_decoder_tolerates_duty_cycle_skew);
    RUN_TEST(test_stream_resumes_after_hardware_half_sync);
    RUN_TEST(test_stream_gives_up_on_false_half_sync);
    RUN_TEST(test_stream_tolerates_two_sync_bit_errors);
    RUN_TEST(test_stream_finishes_page_ending_on_batch_boundary);
    return UNITY_END();
}
