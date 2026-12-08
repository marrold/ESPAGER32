#include <unity.h>

#include "clock/time_page.h"
#include "clock/time_zone.h"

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

void test_reads_skyper_and_swissphone_time() {
    TEST_ASSERT_TRUE(timepage::source(2504, 0) == Source::Utc);
    TEST_ASSERT_TRUE(timepage::source(2504, 3) == Source::None);
    TEST_ASSERT_TRUE(timepage::source(200, 3) == Source::Utc);
    TEST_ASSERT_TRUE(timepage::source(208, 3) == Source::Local);
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(timepage::parse("011530   281126", timepage::Format::Skyper, epoch));
    TEST_ASSERT_EQUAL_UINT32(kSample, epoch);
    TEST_ASSERT_TRUE(timepage::parse("011530 281126", timepage::Format::Skyper, epoch));
    TEST_ASSERT_FALSE(timepage::parse("011530", timepage::Format::Skyper, epoch));
    TEST_ASSERT_FALSE(timepage::parse("011530 x 281126", timepage::Format::Skyper, epoch));
    TEST_ASSERT_TRUE(timepage::parse("XTIME=0115281126XTIME=0115281126",
                                     timepage::Format::Swissphone, epoch));
    TEST_ASSERT_EQUAL_UINT32(kSample - 30U, epoch);
    TEST_ASSERT_FALSE(timepage::parse("XTIME=011528", timepage::Format::Swissphone, epoch));
    TEST_ASSERT_TRUE(timepage::format(224) == timepage::Format::AlphaPoc);
}

timezone_rules::Zone zoneOf(int16_t offset, timezone_rules::Dst dst) {
    timezone_rules::Zone zone;
    zone.offset = offset;
    zone.dst = dst;
    return zone;
}

uint32_t iso(const char* text) {
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(timepage::parseIso(text, epoch));
    return epoch;
}

void test_summer_time_follows_eu_rules() {
    using timezone_rules::Dst;
    const timezone_rules::Zone uk = zoneOf(0, Dst::Eu);
    const timezone_rules::Zone berlin = zoneOf(60, Dst::Eu);
    // 2026: last Sundays are 29 March and 25 October, changing at 01:00 UTC.
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-03-29T00:59:59"), uk));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-03-29T01:00:00"), uk));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-10-25T00:59:59"), berlin));
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-10-25T01:00:00"), berlin));
    TEST_ASSERT_EQUAL_UINT32(iso("2026-11-29T23:30:00"),
                             timezone_rules::localTime(iso("2026-11-29T22:30:00"), berlin));
    TEST_ASSERT_EQUAL_UINT32(iso("2026-07-01T13:00:00"),
                             timezone_rules::localTime(iso("2026-07-01T12:00:00"), uk));
    TEST_ASSERT_EQUAL_UINT32(0, timezone_rules::localTime(0, berlin));
}

void test_summer_time_follows_us_rules() {
    using timezone_rules::Dst;
    const timezone_rules::Zone eastern = zoneOf(-300, Dst::Us);
    // 2026: 8 March 02:00 EST (07:00 UTC) to 1 November 02:00 EDT (06:00 UTC).
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-03-08T06:59:59"), eastern));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-03-08T07:00:00"), eastern));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-11-01T05:59:59"), eastern));
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-11-01T06:00:00"), eastern));
    TEST_ASSERT_EQUAL_UINT32(iso("2026-07-01T08:00:00"),
                             timezone_rules::localTime(iso("2026-07-01T12:00:00"), eastern));
    const timezone_rules::Zone india = zoneOf(330, Dst::Off);
    TEST_ASSERT_EQUAL_UINT32(iso("2026-07-01T17:30:00"),
                             timezone_rules::localTime(iso("2026-07-01T12:00:00"), india));
}

void test_zones_are_found_by_name() {
    uint8_t index = 0;
    TEST_ASSERT_TRUE(timezone_rules::findZone("Europe/London", index));
    TEST_ASSERT_EQUAL_STRING("Europe/London", timezone_rules::zoneName(index));
    TEST_ASSERT_EQUAL_STRING("UTC", timezone_rules::offsetLabel(index).c_str());
    TEST_ASSERT_TRUE(timezone_rules::findZone("asia/kolkata", index));
    TEST_ASSERT_EQUAL_STRING("UTC+5:30", timezone_rules::offsetLabel(index).c_str());
    TEST_ASSERT_TRUE(timezone_rules::findZone("America/St_Johns", index));
    TEST_ASSERT_EQUAL_STRING("UTC-3:30", timezone_rules::offsetLabel(index).c_str());
    TEST_ASSERT_FALSE(timezone_rules::findZone("Europe/Londo", index));
    TEST_ASSERT_FALSE(timezone_rules::findZone("Europe/London2", index));
    TEST_ASSERT_FALSE(timezone_rules::findZone("", index));
    TEST_ASSERT_EQUAL_STRING("UTC", timezone_rules::zoneName(timezone_rules::kZoneCount));
    // Every name is unique.
    for (uint8_t i = 0; i < timezone_rules::kZoneCount; ++i) {
        TEST_ASSERT_TRUE(timezone_rules::findZone(timezone_rules::kZones[i].name, index));
        TEST_ASSERT_EQUAL_UINT8(i, index);
    }
}

void test_dst_can_be_forced_or_turned_off() {
    uint8_t london = 0;
    uint8_t choice = 0;
    TEST_ASSERT_TRUE(timezone_rules::findZone("Europe/London", london));
    const uint32_t winter = iso("2026-12-01T12:00:00");
    const uint32_t summer = iso("2026-07-01T12:00:00");
    TEST_ASSERT_TRUE(timezone_rules::findDst("AUTO", choice));
    TEST_ASSERT_EQUAL_UINT32(winter, timezone_rules::localTime(winter, london, choice));
    TEST_ASSERT_EQUAL_UINT32(summer + 3600, timezone_rules::localTime(summer, london, choice));
    TEST_ASSERT_TRUE(timezone_rules::findDst("off", choice));
    TEST_ASSERT_EQUAL_UINT32(summer, timezone_rules::localTime(summer, london, choice));
    TEST_ASSERT_TRUE(timezone_rules::findDst("+1", choice));
    TEST_ASSERT_EQUAL_UINT32(winter + 3600, timezone_rules::localTime(winter, london, choice));
    TEST_ASSERT_TRUE(timezone_rules::findDst("+0:30", choice));
    TEST_ASSERT_EQUAL_UINT32(summer + 1800, timezone_rules::localTime(summer, london, choice));
    TEST_ASSERT_EQUAL_UINT32(0, timezone_rules::localTime(0, london, choice));
    TEST_ASSERT_FALSE(timezone_rules::findDst("on", choice));
}

void test_southern_summer_time_spans_the_new_year() {
    uint8_t index = 0;
    TEST_ASSERT_TRUE(timezone_rules::findZone("Australia/Sydney", index));
    const timezone_rules::Zone sydney = timezone_rules::zoneAt(index);
    // 2026: ends 5 April 03:00 AEDT (16:00 UTC on the 4th), starts 4 October
    // 02:00 AEST (16:00 UTC on the 3rd).
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-01-15T00:00:00"), sydney));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-04-04T15:59:59"), sydney));
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-04-04T16:00:00"), sydney));
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-10-03T15:59:59"), sydney));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-10-03T16:00:00"), sydney));
    TEST_ASSERT_TRUE(timezone_rules::findZone("Pacific/Auckland", index));
    const timezone_rules::Zone auckland = timezone_rules::zoneAt(index);
    // Starts 27 September 2026 02:00 NZST (14:00 UTC on the 26th).
    TEST_ASSERT_FALSE(timezone_rules::summerTime(iso("2026-09-26T13:59:59"), auckland));
    TEST_ASSERT_TRUE(timezone_rules::summerTime(iso("2026-09-26T14:00:00"), auckland));
    TEST_ASSERT_EQUAL_UINT32(iso("2026-12-01T13:00:00"),
                             timezone_rules::localTime(iso("2026-12-01T00:00:00"), auckland));
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_reads_skyper_and_swissphone_time);
    RUN_TEST(test_identifies_alphapoc_time_pages);
    RUN_TEST(test_parses_supported_templates);
    RUN_TEST(test_summer_time_follows_eu_rules);
    RUN_TEST(test_summer_time_follows_us_rules);
    RUN_TEST(test_zones_are_found_by_name);
    RUN_TEST(test_southern_summer_time_spans_the_new_year);
    RUN_TEST(test_dst_can_be_forced_or_turned_off);
    RUN_TEST(test_rejects_malformed_times);
    RUN_TEST(test_accepts_leap_day);
    RUN_TEST(test_formats_dates_and_times);
    return UNITY_END();
}
