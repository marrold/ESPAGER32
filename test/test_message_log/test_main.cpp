#include <unity.h>

#include <map>

#include "storage/message_log.h"

using storage::Message;
using storage::MessageLog;

namespace {

struct FakeStore : storage::Store {
    std::map<uint32_t, std::string> records;
    bool fail = false;
    bool save(const Message& message) override {
        if (fail) return false;
        records[message.id] = storage::encodeRecord(message);
        return true;
    }
    void remove(uint32_t id) override { records.erase(id); }
};

uint32_t addNumbered(MessageLog& log, int number) {
    return log.add(88U, 3U, "message " + std::to_string(number), 1000U);
}

void test_record_round_trip() {
    Message in;
    in.id = 7;
    in.ric = 2097151;
    in.function = 3;
    in.read = true;
    in.acknowledged = true;
    in.receivedAt = 1795000000;
    in.correctedBits = 3;
    in.lostCodewords = 1;
    in.text = "line one\nline two";
    Message out;
    TEST_ASSERT_TRUE(storage::decodeRecord(storage::encodeRecord(in), out));
    TEST_ASSERT_EQUAL_UINT32(7, out.id);
    TEST_ASSERT_EQUAL_UINT32(2097151, out.ric);
    TEST_ASSERT_EQUAL_UINT8(3, out.function);
    TEST_ASSERT_TRUE(out.read);
    TEST_ASSERT_TRUE(out.acknowledged);
    TEST_ASSERT_EQUAL_UINT32(1795000000, out.receivedAt);
    TEST_ASSERT_EQUAL_UINT16(3, out.correctedBits);
    TEST_ASSERT_EQUAL_UINT16(1, out.lostCodewords);
    TEST_ASSERT_EQUAL_STRING(in.text.c_str(), out.text.c_str());
}

void test_reads_version_one_records() {
    // id 5, RIC 88, function 3, read, text "old", as written by the first format.
    const char bytes[] = "PM\x01\x03\x01\x05\0\0\0X\0\0\0\x03\0old";
    std::string record(bytes, sizeof(bytes) - 1);
    uint32_t crc = 0xFFFFFFFFU;
    for (const char c : record) {
        crc ^= static_cast<uint8_t>(c);
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
    }
    crc = ~crc;
    for (int i = 0; i < 4; ++i) record += static_cast<char>((crc >> (8 * i)) & 0xFFU);
    Message out;
    TEST_ASSERT_TRUE(storage::decodeRecord(record, out));
    TEST_ASSERT_EQUAL_UINT32(5, out.id);
    TEST_ASSERT_EQUAL_UINT32(88, out.ric);
    TEST_ASSERT_EQUAL_UINT32(0, out.receivedAt);
    TEST_ASSERT_TRUE(out.acknowledged);  // Old pages must not start alerting.
    TEST_ASSERT_EQUAL_UINT16(storage::kUnknownQuality, out.correctedBits);
    TEST_ASSERT_EQUAL_STRING("old", out.text.c_str());
}

void test_rejects_damaged_records() {
    Message in;
    in.id = 1;
    in.text = "hello";
    const std::string good = storage::encodeRecord(in);
    Message out;
    for (size_t length = 0; length < good.size(); ++length) {
        TEST_ASSERT_FALSE(storage::decodeRecord(good.substr(0, length), out));
    }
    for (size_t index = 0; index < good.size(); ++index) {
        std::string damaged = good;
        damaged[index] = static_cast<char>(damaged[index] ^ 0x10);
        TEST_ASSERT_FALSE(storage::decodeRecord(damaged, out));
    }
}

void test_new_messages_are_unread_saved_and_newest_first() {
    FakeStore store;
    MessageLog log(store);
    const uint32_t first = addNumbered(log, 1);
    const uint32_t second = addNumbered(log, 2);
    TEST_ASSERT_EQUAL_UINT32(2, log.count(false));
    TEST_ASSERT_EQUAL_UINT32(second, log.ids(false)[0]);
    TEST_ASSERT_EQUAL_UINT32(first, log.ids(false)[1]);
    TEST_ASSERT_EQUAL_UINT32(2, store.records.size());
}

void test_identical_pages_are_ignored_within_a_minute() {
    FakeStore store;
    MessageLog log(store);
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 0));
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 30000));
    // Each repeat restarts the window.
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(89, 3, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 0, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 140000));
}

void test_deleted_message_does_not_return_on_repeat() {
    FakeStore store;
    MessageLog log(store);
    log.remove(log.add(88, 3, "hello", 0));
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 1000));
}

void test_full_log_evicts_oldest_read_then_oldest_unread() {
    FakeStore store;
    MessageLog log(store);
    for (int i = 0; i < 50; ++i) addNumbered(log, i);
    log.setRead(10, true);
    log.setRead(20, true);
    addNumbered(log, 100);
    TEST_ASSERT_NULL(log.find(10));
    TEST_ASSERT_NOT_NULL(log.find(1));
    addNumbered(log, 101);
    TEST_ASSERT_NULL(log.find(20));
    addNumbered(log, 102);
    TEST_ASSERT_NULL(log.find(1));
    TEST_ASSERT_EQUAL_UINT32(50, log.count(false) + log.count(true));
    TEST_ASSERT_EQUAL_UINT32(50, store.records.size());
}

void test_restore_keeps_state_and_continues_ids() {
    FakeStore store;
    MessageLog first(store);
    addNumbered(first, 1);
    first.setRead(addNumbered(first, 2), true);
    std::vector<Message> saved;
    for (const auto& record : store.records) {
        Message message;
        TEST_ASSERT_TRUE(storage::decodeRecord(record.second, message));
        saved.insert(saved.begin(), message);
    }
    MessageLog second(store);
    second.restore(saved);
    TEST_ASSERT_EQUAL_UINT32(1, second.count(false));
    TEST_ASSERT_EQUAL_UINT32(1, second.count(true));
    TEST_ASSERT_EQUAL_UINT32(3, addNumbered(second, 3));
}

void test_bulk_actions_spare_newer_messages() {
    FakeStore store;
    MessageLog log(store);
    addNumbered(log, 1);
    const uint32_t limit = addNumbered(log, 2);
    const uint32_t newer = addNumbered(log, 3);
    log.removeAll(false, limit);
    TEST_ASSERT_EQUAL_UINT32(1, log.count(false));
    TEST_ASSERT_NOT_NULL(log.find(newer));
}

void test_failed_writes_are_counted_and_message_kept() {
    FakeStore store;
    store.fail = true;
    MessageLog log(store);
    TEST_ASSERT_NOT_NULL(log.find(addNumbered(log, 1)));
    TEST_ASSERT_EQUAL_UINT32(1, log.failedWrites());
}

void test_message_text_follows_function() {
    pocsag::Page page;
    page.function = 0;
    page.numeric = "0123   ";
    page.alphanumeric = "junk";
    TEST_ASSERT_EQUAL_STRING("0123", storage::messageText(page).c_str());
    page.function = 3;
    TEST_ASSERT_EQUAL_STRING("junk", storage::messageText(page).c_str());
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_record_round_trip);
    RUN_TEST(test_reads_version_one_records);
    RUN_TEST(test_rejects_damaged_records);
    RUN_TEST(test_new_messages_are_unread_saved_and_newest_first);
    RUN_TEST(test_identical_pages_are_ignored_within_a_minute);
    RUN_TEST(test_deleted_message_does_not_return_on_repeat);
    RUN_TEST(test_full_log_evicts_oldest_read_then_oldest_unread);
    RUN_TEST(test_restore_keeps_state_and_continues_ids);
    RUN_TEST(test_bulk_actions_spare_newer_messages);
    RUN_TEST(test_failed_writes_are_counted_and_message_kept);
    RUN_TEST(test_message_text_follows_function);
    return UNITY_END();
}
