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
    TEST_ASSERT_EQUAL_UINT32(second, log.ids(storage::Scope())[0]);
    TEST_ASSERT_EQUAL_UINT32(first, log.ids(storage::Scope())[1]);
    TEST_ASSERT_EQUAL_UINT32(2, store.records.size());
}

void test_identical_pages_are_ignored_within_the_window() {
    FakeStore store;
    MessageLog log(store);
    log.setDuplicateWindow(60000);
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 0));
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 30000));
    // Each repeat restarts the window.
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(89, 3, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 0, "hello", 80000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 140000));
}

void test_stored_messages_suppress_repeats_after_a_restart() {
    FakeStore store;
    MessageLog before(store);
    before.add(88, 3, "hello", 0, 1000000);
    Message saved;
    TEST_ASSERT_TRUE(storage::decodeRecord(store.records.begin()->second, saved));

    MessageLog log(store);
    log.restore({saved});
    log.setDuplicateWindow(1800000);
    TEST_ASSERT_EQUAL_UINT32(0, log.add(88, 3, "hello", 0, 1001799));
    // A clock moved backwards still matches.
    MessageLog moved(store);
    moved.restore({saved});
    TEST_ASSERT_EQUAL_UINT32(0, moved.add(88, 3, "hello", 0, 999000));
    // Too old, or an unknown age, counts as new.
    MessageLog later(store);
    later.restore({saved});
    TEST_ASSERT_NOT_EQUAL(0, later.add(88, 3, "hello", 0, 1001800));
    MessageLog unset(store);
    unset.restore({saved});
    TEST_ASSERT_NOT_EQUAL(0, unset.add(88, 3, "hello", 0, 0));
}

void test_repeats_are_kept_when_dedupe_is_off() {
    FakeStore store;
    MessageLog log(store);
    log.setDuplicateWindow(0);
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 0, 1000000));
    TEST_ASSERT_NOT_EQUAL(0, log.add(88, 3, "hello", 0, 1000000));
}

void test_signal_strength_survives_storage() {
    FakeStore store;
    MessageLog log(store);
    log.add(88, 3, "hello", 0, 0, 0, 0, -72);
    Message out;
    TEST_ASSERT_TRUE(storage::decodeRecord(store.records.begin()->second, out));
    TEST_ASSERT_EQUAL_INT16(-72, out.rssiDbm);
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
    log.removeAll(storage::Scope(), false, limit);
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

// RICs below 100 are personal, 100 to 199 are groups, and others are unlisted.
struct TestPolicy : storage::Policy {
    storage::Kind kind(uint32_t ric) const override {
        if (ric < 100U) return storage::Kind::Personal;
        return ric < 200U ? storage::Kind::Group : storage::Kind::Unlisted;
    }
    bool reminds(uint32_t ric) const override { return ric < 100U; }
};

size_t held(const MessageLog& log, uint32_t ric) {
    size_t result = 0;
    for (const bool read : {false, true}) {
        storage::Scope scope;
        scope.group = ric >= 100U && ric < 200U;
        scope.ric = ric;
        for (const uint32_t id : log.ids(scope)) {
            if (log.find(id)->ric == ric && log.find(id)->read == read) ++result;
        }
    }
    return result;
}

void fill(MessageLog& log, uint32_t ric, int count) {
    for (int i = 0; i < count; ++i) log.add(ric, 3, std::to_string(i), 0);
}

void test_each_category_has_its_own_limit() {
    FakeStore store;
    TestPolicy policy;
    MessageLog log(store);
    log.setPolicy(&policy);
    const uint32_t first = log.add(1, 3, "keep me", 0);
    fill(log, 100, 30);
    fill(log, 101, 5);
    fill(log, 500, 60);
    TEST_ASSERT_NOT_NULL(log.find(first));
    TEST_ASSERT_EQUAL_UINT32(20, held(log, 100));
    TEST_ASSERT_EQUAL_UINT32(5, held(log, 101));
    TEST_ASSERT_EQUAL_UINT32(50, held(log, 500));
    // Personal RICs share one limit.
    fill(log, 2, 50);
    TEST_ASSERT_NULL(log.find(first));
    TEST_ASSERT_EQUAL_UINT32(50, held(log, 2));
    TEST_ASSERT_EQUAL_UINT32(125, store.records.size());
}

void test_total_limit_trims_only_groups() {
    FakeStore store;
    TestPolicy policy;
    MessageLog log(store);
    log.setPolicy(&policy);
    fill(log, 1, 50);
    fill(log, 500, 50);
    for (uint32_t group = 100; group < 110; ++group) fill(log, group, 20);
    TEST_ASSERT_EQUAL_UINT32(MessageLog::kTotalCapacity, log.count(false));
    TEST_ASSERT_EQUAL_UINT32(50, held(log, 1));
    TEST_ASSERT_EQUAL_UINT32(50, held(log, 500));
    TEST_ASSERT_EQUAL_UINT32(MessageLog::kTotalCapacity, store.records.size());
}

void test_non_repeating_pages_arrive_acknowledged() {
    FakeStore store;
    TestPolicy policy;
    MessageLog log(store);
    log.setPolicy(&policy);
    const uint32_t group = log.add(100, 3, "rain", 0);
    TEST_ASSERT_TRUE(log.find(group)->acknowledged);
    TEST_ASSERT_FALSE(log.find(group)->read);
    TEST_ASSERT_FALSE(log.anyUnacknowledged());
    log.add(1, 3, "you", 0);
    TEST_ASSERT_TRUE(log.anyUnacknowledged());
}

void test_scopes_separate_groups_from_the_inbox() {
    FakeStore store;
    TestPolicy policy;
    MessageLog log(store);
    log.setPolicy(&policy);
    log.add(1, 3, "a", 0);
    log.add(100, 3, "b", 0);
    log.add(101, 3, "c", 0);
    log.add(500, 3, "d", 0);
    storage::Scope group;
    group.group = true;
    group.ric = 100;
    TEST_ASSERT_EQUAL_UINT32(2, log.unread(storage::Scope()));
    TEST_ASSERT_EQUAL_UINT32(1, log.unread(group));
    log.markAllRead(group, log.newestId());
    TEST_ASSERT_EQUAL_UINT32(0, log.unread(group));
    TEST_ASSERT_EQUAL_UINT32(3, log.count(false));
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

void test_slotted_messages_replace_their_slot() {
    FakeStore store;
    MessageLog log(store);
    const uint32_t first = log.add(150U, 3U, "old news", 1000U, 0, 0, 0, 0, 2);
    TEST_ASSERT_NOT_EQUAL(0U, first);
    log.setRead(first, true);
    // The same text again changes nothing, even with dedupe off.
    log.setDuplicateWindow(0);
    TEST_ASSERT_EQUAL_UINT32(0, log.add(150U, 3U, "old news", 2000U, 0, 0, 0, 0, 2));
    TEST_ASSERT_TRUE(log.find(first)->read);
    // New text replaces it, unread; other slots are left alone.
    const uint32_t other = log.add(150U, 3U, "other", 3000U, 0, 0, 0, 0, 3);
    const uint32_t second = log.add(150U, 3U, "new news", 4000U, 0, 0, 0, 0, 2);
    TEST_ASSERT_NULL(log.find(first));
    TEST_ASSERT_FALSE(log.find(second)->read);
    TEST_ASSERT_NOT_NULL(log.find(other));
    TEST_ASSERT_EQUAL_UINT32(2, log.all().size());
    TEST_ASSERT_EQUAL(1U, store.records.count(second));
    TEST_ASSERT_EQUAL(0U, store.records.count(first));
    // Going back to earlier text is not mistaken for a repeat.
    log.setDuplicateWindow(MessageLog::kDefaultDuplicateWindowMs);
    TEST_ASSERT_NOT_EQUAL(0U, log.add(150U, 3U, "old news", 5000U, 0, 0, 0, 0, 2));
    // The slot survives storage.
    Message out;
    TEST_ASSERT_TRUE(storage::decodeRecord(store.records.rbegin()->second, out));
    TEST_ASSERT_EQUAL_UINT8(2, out.slot);
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_record_round_trip);
    RUN_TEST(test_reads_version_one_records);
    RUN_TEST(test_rejects_damaged_records);
    RUN_TEST(test_new_messages_are_unread_saved_and_newest_first);
    RUN_TEST(test_identical_pages_are_ignored_within_the_window);
    RUN_TEST(test_stored_messages_suppress_repeats_after_a_restart);
    RUN_TEST(test_repeats_are_kept_when_dedupe_is_off);
    RUN_TEST(test_signal_strength_survives_storage);
    RUN_TEST(test_deleted_message_does_not_return_on_repeat);
    RUN_TEST(test_full_log_evicts_oldest_read_then_oldest_unread);
    RUN_TEST(test_restore_keeps_state_and_continues_ids);
    RUN_TEST(test_bulk_actions_spare_newer_messages);
    RUN_TEST(test_failed_writes_are_counted_and_message_kept);
    RUN_TEST(test_each_category_has_its_own_limit);
    RUN_TEST(test_total_limit_trims_only_groups);
    RUN_TEST(test_non_repeating_pages_arrive_acknowledged);
    RUN_TEST(test_scopes_separate_groups_from_the_inbox);
    RUN_TEST(test_message_text_follows_function);
    RUN_TEST(test_slotted_messages_replace_their_slot);
    return UNITY_END();
}
