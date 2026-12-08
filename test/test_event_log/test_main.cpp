#include <unity.h>

#include <string>

#include "clock/time_page.h"
#include "config/protocol.h"
#include "storage/event_log.h"

namespace {

class MemoryFile : public storage::EventFile {
public:
    std::string text;
    int writes = 0;
    std::string read() override { return text; }
    bool append(const std::string& more) override {
        text += more;
        ++writes;
        return true;
    }
    bool write(const std::string& all) override {
        text = all;
        ++writes;
        return true;
    }
};

uint32_t iso(const char* text) {
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(timepage::parseIso(text, epoch));
    return epoch;
}

void test_lines_carry_utc_times() {
    MemoryFile file;
    storage::EventLog log(file);
    TEST_ASSERT_TRUE(log.add(iso("2026-11-29T22:29:00"), "Booted (Power on)"));
    TEST_ASSERT_TRUE(log.add(iso("2026-11-29T22:30:00"), "Battery 83%"));
    TEST_ASSERT_EQUAL_STRING(
        "2026-11-29T22:29:00Z Booted (Power on)\n2026-11-29T22:30:00Z Battery 83%\n",
        file.text.c_str());
    TEST_ASSERT_EQUAL_UINT32(2, log.lines().size());
    TEST_ASSERT_EQUAL_STRING("2026-11-29T22:30:00Z Battery 83%", log.lines()[1].c_str());
    TEST_ASSERT_TRUE(log.clear());
    TEST_ASSERT_EQUAL_UINT32(0, log.lines().size());
}

void test_a_full_log_drops_its_older_half() {
    MemoryFile file;
    storage::EventLog log(file);
    const uint32_t start = iso("2026-11-29T00:00:00");
    for (uint32_t i = 0; i < 1000; ++i) log.add(start + i, "Battery " + std::to_string(i % 100) + "%");
    TEST_ASSERT_TRUE(file.text.size() <= storage::EventLog::kMaxBytes);
    TEST_ASSERT_TRUE(file.text.size() > storage::EventLog::kMaxBytes / 3U);
    // Whole lines only, ending with the newest.
    TEST_ASSERT_EQUAL_STRING("2026-11-29T", file.text.substr(0, 11).c_str());
    const std::vector<std::string> lines = log.lines();
    TEST_ASSERT_EQUAL_STRING("2026-11-29T00:16:39Z Battery 99%", lines.back().c_str());
}

void test_battery_is_logged_at_thresholds_going_down() {
    storage::BatteryWatch watch;
    TEST_ASSERT_EQUAL_STRING("Battery 83%", watch.start(83, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(81, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 80%", watch.update(80, false).c_str());
    // Wavering across 80 is not logged again.
    TEST_ASSERT_EQUAL_STRING("", watch.update(81, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(80, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(71, false).c_str());
    // A jump past two thresholds logs once.
    TEST_ASSERT_EQUAL_STRING("Battery 58%", watch.update(58, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(55, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 10%", watch.update(10, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(6, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 5%", watch.update(5, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(1, false).c_str());
}

void test_charging_is_logged_going_up() {
    storage::BatteryWatch watch;
    TEST_ASSERT_EQUAL_STRING("Battery 12%, on charge", watch.start(12, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 20% (charging)", watch.update(20, true).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(19, true).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(20, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 30% (charging)", watch.update(30, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 100% (charging)", watch.update(100, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Off charge, battery 100%", watch.update(100, false).c_str());
    // Going down again starts from where it came off.
    TEST_ASSERT_EQUAL_STRING("", watch.update(99, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 90%", watch.update(90, false).c_str());
    TEST_ASSERT_EQUAL_STRING("On charge, battery 88%", watch.update(88, true).c_str());
    TEST_ASSERT_EQUAL_STRING("", watch.update(89, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Battery 90% (charging)", watch.update(90, true).c_str());
}

void test_the_log_is_exported_over_serial() {
    MemoryFile file;
    storage::EventLog log(file);
    log.add(iso("2026-11-29T22:29:00"), "Booted (Power on)");
    config::Config config;
    const config::DeviceInfo device = {"1.2.3", "board", false, nullptr};
    auto send = [&](const std::string& line) {
        return config::handleCommand(line, config, device, nullptr, nullptr, 0, &log);
    };
    const config::Reply hello = send("hello abc");
    TEST_ASSERT_TRUE(hello.lines[0].find("\"eventlog\"") != std::string::npos);
    const config::Reply exported = send("log export");
    TEST_ASSERT_EQUAL_UINT32(2, exported.lines.size());
    TEST_ASSERT_EQUAL_STRING("= 2026-11-29T22:29:00Z Booted (Power on)", exported.lines[0].c_str());
    TEST_ASSERT_EQUAL_STRING("OK", exported.lines[1].c_str());
    TEST_ASSERT_EQUAL_STRING("OK", send("log clear").lines[0].c_str());
    TEST_ASSERT_EQUAL_UINT32(0, log.lines().size());
    TEST_ASSERT_EQUAL_STRING("ERR use log export or clear", send("log delete").lines[0].c_str());
    // Off by default, and a setting.
    TEST_ASSERT_FALSE(config.eventLog);
    TEST_ASSERT_EQUAL_STRING("OK", send("set eventlog on").lines[0].c_str());
    TEST_ASSERT_TRUE(config.eventLog);
    // Without a log, the commands are unknown.
    const config::Reply none = config::handleCommand("log export", config, device);
    TEST_ASSERT_EQUAL_STRING("ERR unknown command, try help", none.lines[0].c_str());
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_lines_carry_utc_times);
    RUN_TEST(test_a_full_log_drops_its_older_half);
    RUN_TEST(test_battery_is_logged_at_thresholds_going_down);
    RUN_TEST(test_charging_is_logged_going_up);
    RUN_TEST(test_the_log_is_exported_over_serial);
    return UNITY_END();
}
