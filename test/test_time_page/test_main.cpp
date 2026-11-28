#include <unity.h>

#include "clock/time_page.h"

using timepage::Source;

namespace {

constexpr uint32_t kSample = 1795828530U;  // 2026-11-28 01:15:30.

void test_identifies_alphapoc_time_pages() {
    TEST_ASSERT_TRUE(timepage::source(216, 3) == Source::Utc);
    TEST_ASSERT_TRUE(timepage::source(224, 3) == Source::Local);
    TEST_ASSERT_TRUE(timepage::source(224, 0) == Source::None);
    TEST_ASSERT_TRUE(timepage::source(88, 3) == Source::None);
}

void test_parses_supported_templates() {
    for (const char* text : {"YYYYMMDDHHMMSS261128011530", "YYMMDDHHMMSS261128011530",
                             "000000000000261128011530"}) {
        uint32_t epoch = 0;
        TEST_ASSERT_TRUE(timepage::parse(text, epoch));
        TEST_ASSERT_EQUAL_UINT32(kSample, epoch);
    }
}

void test_rejects_malformed_times() {
    uint32_t epoch = 0;
    for (const char* text :
         {"", "YYYYMMDDHHMMSS", "YYYYMMDDHHMMSS2611280115", "hello 261128011530",
          "YYYYMMDDHHMMSS261328011530", "YYYYMMDDHHMMSS260229011530",
          "YYYYMMDDHHMMSS261128241530"}) {
        TEST_ASSERT_FALSE(timepage::parse(text, epoch));
    }
}

void test_accepts_leap_day() {
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(timepage::parse("YYYYMMDDHHMMSS280229235959", epoch));
    TEST_ASSERT_EQUAL_STRING("29 Feb 23:59", timepage::dateTime(epoch).c_str());
}

void test_formats_dates_and_times() {
    TEST_ASSERT_EQUAL_STRING("28 Nov 01:15", timepage::dateTime(kSample).c_str());
    TEST_ASSERT_EQUAL_STRING("28 Nov 2026 01:15:30", timepage::fullDateTime(kSample).c_str());
    TEST_ASSERT_EQUAL_STRING("", timepage::dateTime(0).c_str());
    TEST_ASSERT_EQUAL_STRING("", timepage::fullDateTime(0).c_str());
    TEST_ASSERT_EQUAL_STRING("01:15", timepage::clockText(kSample).c_str());
    TEST_ASSERT_EQUAL_STRING("--:--", timepage::clockText(0).c_str());
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_identifies_alphapoc_time_pages);
    RUN_TEST(test_parses_supported_templates);
    RUN_TEST(test_rejects_malformed_times);
    RUN_TEST(test_accepts_leap_day);
    RUN_TEST(test_formats_dates_and_times);
    return UNITY_END();
}
