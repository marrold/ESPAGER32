#include <math.h>

#include <utility>

#include <ArduinoJson.h>
#include <unity.h>

#include "config/protocol.h"
#include "radio/frequency.h"

using config::Config;
using config::Reply;

namespace {

const config::DeviceInfo kNormal = {"1.2.3", "board", false};
const config::DeviceInfo kAllRics = {"1.2.3", "board", true};

Reply run(Config& config, const std::string& line, const config::DeviceInfo& device = kNormal) {
    return config::handleCommand(line, config, device);
}

void expectOk(const Reply& reply) {
    TEST_ASSERT_FALSE(reply.lines.empty());
    TEST_ASSERT_EQUAL_STRING("OK", reply.lines.back().c_str());
}

void expectError(const Reply& reply) {
    TEST_ASSERT_FALSE(reply.lines.empty());
    TEST_ASSERT_EQUAL_INT(0, reply.lines.back().compare(0, 4, "ERR "));
    TEST_ASSERT_FALSE(reply.changed);
}

void test_hello_identifies_the_device_and_echoes_the_nonce() {
    Config config;
    const Reply reply = run(config, "hello 7f3a91");
    expectOk(reply);
    JsonDocument document;
    TEST_ASSERT_FALSE(deserializeJson(document, reply.lines[0].substr(2)));
    TEST_ASSERT_EQUAL_STRING("ESPAGER32", document["device"]);
    TEST_ASSERT_EQUAL_INT(1, document["protocol"].as<int>());
    TEST_ASSERT_EQUAL_STRING("7f3a91", document["nonce"]);
    TEST_ASSERT_EQUAL_STRING("1.2.3", document["firmware"]);
    TEST_ASSERT_EQUAL_UINT32(0, document["features"].size());
    TEST_ASSERT_TRUE(run(config, "hello x", kAllRics).lines[0].find("all-rics") !=
                     std::string::npos);
    expectOk(run(config, "hello"));
    expectError(run(config, "hello \"quoted\""));
}

void test_blank_lines_are_ignored_and_unknown_commands_refused() {
    Config config;
    TEST_ASSERT_TRUE(run(config, "").lines.empty());
    TEST_ASSERT_TRUE(run(config, "   ").lines.empty());
    expectError(run(config, "format flash"));
}

void test_rics_are_added_listed_and_removed() {
    Config config;
    Reply reply = run(config, "ric add 88 personal  Alex Smith ");
    expectOk(reply);
    TEST_ASSERT_TRUE(reply.changed);
    expectOk(run(config, "RIC ADD 1000 Group Weather"));
    reply = run(config, "ric list");
    TEST_ASSERT_EQUAL_STRING("= 88 personal notify=on remind=on muted=off priority=off Alex Smith", reply.lines[0].c_str());
    TEST_ASSERT_EQUAL_STRING("= 1000 group notify=on remind=off muted=off priority=off Weather", reply.lines[1].c_str());
    TEST_ASSERT_FALSE(reply.changed);
    expectOk(run(config, "ric remove 88"));
    TEST_ASSERT_NULL(config.rics.find(88));
    expectError(run(config, "ric remove 88"));
}

void test_ric_choices_survive_a_rename_but_not_a_change_of_type() {
    Config config;
    run(config, "ric add 1000 group Weather");
    expectOk(run(config, "ric remind 1000 on"));
    expectOk(run(config, "ric notify 1000 off"));
    run(config, "ric add 1000 group Storms");
    TEST_ASSERT_TRUE(config.rics.find(1000)->remind);
    TEST_ASSERT_FALSE(config.rics.find(1000)->notify);
    TEST_ASSERT_FALSE(config.rics.reminds(1000));  // Silent.
    run(config, "ric add 1000 personal Me");
    TEST_ASSERT_TRUE(config.rics.find(1000)->notify);
    TEST_ASSERT_TRUE(config.rics.reminds(1000));
}

void test_invalid_ric_commands_are_refused() {
    Config config;
    for (const char* line :
         {"ric add 0 personal A", "ric add 2097152 personal A", "ric add x personal A",
          "ric add 5 friend A", "ric add 5 personal", "ric add 5 personal abcdefghijklmnopq",
          "ric add 5 personal Bad\tName", "ric notify 5 on", "ric nonsense"}) {
        expectError(run(config, line));
    }
    TEST_ASSERT_TRUE(config.rics.entries().empty());
    run(config, "ric add 5 personal A");
    expectError(run(config, "ric notify 5 maybe"));
    expectError(run(config, "ric remove 5 6"));
}

void test_table_holds_32_rics() {
    Config config;
    for (uint32_t ric = 1; ric <= 32; ++ric) {
        expectOk(run(config, "ric add " + std::to_string(ric) + " group abcdefghijklmnop"));
    }
    expectError(run(config, "ric add 33 group one-too-many"));
    expectOk(run(config, "ric add 32 group renamed"));
    // The largest configuration still fits in one line.
    const std::string exported = run(config, "config export").lines[0];
    TEST_ASSERT_TRUE(exported.size() + 16 < config::kMaxLineLength);
}

void test_settings_can_be_read_and_written() {
    Config config;
    expectOk(run(config, "set volume 3"));
    expectOk(run(config, "set ringtone nokia sms"));
    expectOk(run(config, "set led yellow-green"));
    expectOk(run(config, "set reminder 1h"));
    expectOk(run(config, "set brightness 8"));
    expectOk(run(config, "set timeout off"));
    expectOk(run(config, "set keylock off"));
    expectOk(run(config, "set saver high"));
    expectOk(run(config, "freq 439.9875"));
    expectOk(run(config, "set dedupe 5m"));
    expectError(run(config, "set dedupe 2m"));
    expectOk(run(config, "set mute on"));
    expectOk(run(config, "set theme green"));
    expectOk(run(config, "set german on"));
    expectOk(run(config, "set baud 512"));
    expectError(run(config, "set baud 9600"));
    expectOk(run(config, "set rubrics on"));
    expectError(run(config, "set rubrics maybe"));
    expectOk(run(config, "set rubricric 1031"));
    expectError(run(config, "set rubricric 4512"));
    expectError(run(config, "set rubricnameric 1031"));  // The news RIC.
    expectError(run(config, "set rubricric 0"));
    expectOk(run(config, "set rubricselect locked"));
    expectError(run(config, "set rubricselect closed"));
    expectOk(run(config, "set timezone europe/london"));
    expectError(run(config, "set timezone Europe/Atlantis"));
    expectError(run(config, "set timezone Europe"));
    expectOk(run(config, "set dst +1"));
    expectError(run(config, "set dst on"));
    expectOk(run(config, "set owner Matthew Harrold"));
    expectError(run(config, "set theme mauve"));
    expectError(run(config, "set owner 0123456789012345678901234"));
    TEST_ASSERT_EQUAL_UINT32(439987500, config.frequencyHz);
    const Reply reply = run(config, "get");
    const char* const expected[] = {"= volume 3",       "= ringtone Nokia SMS",
                                    "= led Yellow-green", "= reminder 1h",
                                    "= brightness 8",   "= timeout off",
                                    "= keylock off",    "= saver high",
                                    "= frequency 439.9875", "= dedupe 5m",
                                    "= mute on", "= chargelights on",
                                    "= theme Green", "= owner Matthew Harrold",
                                    "= german on", "= baud 512", "= rubrics on",
                                    "= rubricric 1031", "= rubricnameric 4512", "= rubricselect locked",
                                    "= timezone Europe/London", "= dst +1", "= eventlog off"};
    TEST_ASSERT_EQUAL_UINT32(24, reply.lines.size());
    for (int i = 0; i < 23; ++i) TEST_ASSERT_EQUAL_STRING(expected[i], reply.lines[i].c_str());
    TEST_ASSERT_EQUAL_STRING("= saver high", run(config, "get saver").lines[0].c_str());
    for (const char* line : {"set volume 11", "set volume -1", "set brightness 0", "set saver max",
                             "set nothing 1", "set keylock yes", "freq 500.0", "freq 438.",
                             "freq abc", "freq 4294.967296", "get nothing"}) {
        expectError(run(config, line));
    }
    TEST_ASSERT_EQUAL_UINT8(3, config.volume);
}

void test_show_all_needs_a_build_that_supports_it() {
    Config config;
    expectError(run(config, "set showall on"));
    expectError(run(config, "get showall"));
    expectError(run(config, "config import {\"version\":1,\"settings\":{\"showall\":true}}"));
    expectOk(run(config, "config import {\"version\":1,\"settings\":{\"showall\":false}}"));
    TEST_ASSERT_TRUE(run(config, "config export").lines[0].find("showall") == std::string::npos);
    expectOk(run(config, "set showall on", kAllRics));
    TEST_ASSERT_TRUE(config.showAll);
}

void test_config_export_can_be_imported() {
    Config original;
    run(original, "ric add 88 personal Alex \"M\" \\ S");
    run(original, "ric add 1000 group Weather");
    run(original, "ric notify 1000 off");
    run(original, "set volume 2");
    run(original, "set saver off");
    run(original, "set keylock off");
    run(original, "freq 439.9875");
    run(original, "set timezone America/St_Johns");
    run(original, "set dst off");
    const std::string json = run(original, "config export").lines[0].substr(2);
    Config copy;
    const Reply reply = run(copy, "config import " + json);
    expectOk(reply);
    TEST_ASSERT_TRUE(reply.changed);
    TEST_ASSERT_EQUAL_STRING(json.c_str(), config::exportConfig(copy, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Alex \"M\" \\ S", copy.rics.find(88)->name.c_str());
}

void test_import_keeps_what_it_leaves_out() {
    Config config;
    run(config, "ric add 88 personal Alex");
    run(config, "set volume 4");
    expectOk(run(config, "config import {\"version\":1,\"settings\":{\"brightness\":2}}"));
    TEST_ASSERT_EQUAL_UINT8(4, config.volume);
    TEST_ASSERT_EQUAL_UINT8(2, config.brightness);
    TEST_ASSERT_NOT_NULL(config.rics.find(88));
    expectOk(run(config, "config import {\"version\":1,\"settings\":{\"timezone\":\"Europe/Berlin\"}}"));
    TEST_ASSERT_EQUAL_STRING("Europe/Berlin", timezone_rules::zoneName(config.timeZone));
    // The time zones can be listed.
    const Reply zones = run(config, "timezones");
    expectOk(zones);
    TEST_ASSERT_EQUAL_UINT32(timezone_rules::kZoneCount, zones.lines.size() - 1U);
    TEST_ASSERT_EQUAL_STRING("= UTC UTC", zones.lines[0].c_str());
    expectOk(run(config,
                 "config import {\"version\":1,\"rics\":[{\"ric\":5,\"type\":\"group\","
                 "\"name\":\"G\"}]}"));
    TEST_ASSERT_NULL(config.rics.find(88));
    TEST_ASSERT_FALSE(config.rics.find(5)->remind);
}

void test_bad_import_changes_nothing() {
    Config config;
    run(config, "ric add 88 personal Alex");
    const std::string before = config::exportConfig(config, false);
    const char* const bad[] = {
        "",
        "{",
        "[]",
        "{}",
        "{\"version\":2}",
        "{\"version\":1,\"settings\":[]}",
        "{\"version\":1,\"settings\":{\"volume\":1,\"brightness\":99}}",
        "{\"version\":1,\"settings\":{\"volume\":1,\"colour\":2}}",
        "{\"version\":1,\"settings\":{\"frequency_hz\":500000000}}",
        "{\"version\":1,\"settings\":{\"volume\":1},\"rics\":{}}",
        "{\"version\":1,\"rics\":[{\"ric\":5,\"type\":\"group\"}]}",
        "{\"version\":1,\"rics\":[{\"ric\":5,\"type\":\"other\",\"name\":\"a\"}]}",
        "{\"version\":1,\"rics\":[{\"ric\":-5,\"type\":\"group\",\"name\":\"a\"}]}",
        "{\"version\":1,\"rics\":[{\"ric\":5,\"type\":\"group\",\"name\":\"a\",\"notify\":1}]}",
        "{\"version\":1,\"rics\":[{\"ric\":5,\"type\":\"group\",\"name\":\"a\"},"
        "{\"ric\":5,\"type\":\"group\",\"name\":\"b\"}]}",
    };
    for (const char* json : bad) {
        expectError(run(config, std::string("config import ") + json));
        TEST_ASSERT_EQUAL_STRING(before.c_str(), config::exportConfig(config, false).c_str());
    }
}

void test_stored_ric_list_round_trips() {
    Config config;
    run(config, "ric add 88 personal Alex");
    run(config, "ric add 1000 group Weather");
    config::RicTable copy;
    TEST_ASSERT_TRUE(config::decodeRics(config::encodeRics(config.rics), copy));
    TEST_ASSERT_EQUAL_UINT32(2, copy.entries().size());
    TEST_ASSERT_FALSE(config::decodeRics("garbage", copy));
    TEST_ASSERT_EQUAL_UINT32(2, copy.entries().size());
}

void test_labels_and_categories() {
    config::RicTable table;
    table.put(config::makeRic(88, false, "Alex"));
    TEST_ASSERT_EQUAL_STRING("Alex", table.label(88).c_str());
    TEST_ASSERT_EQUAL_STRING("RIC 89", table.label(89).c_str());
    TEST_ASSERT_TRUE(table.alerts(89));
    TEST_ASSERT_FALSE(table.reminds(89));
    TEST_ASSERT_TRUE(storage::Kind::Unlisted == table.kind(89));
}

void test_reboot_is_requested_after_ok() {
    Config config;
    const Reply reply = run(config, "reboot");
    expectOk(reply);
    TEST_ASSERT_TRUE(reply.reboot);
    TEST_ASSERT_FALSE(reply.changed);
}

void test_frequency_register_and_text() {
    TEST_ASSERT_EQUAL_HEX32(0x10E07E, radio::frequencyWord(438800000));
    TEST_ASSERT_EQUAL_STRING("438.800", config::formatFrequency(438800000).c_str());
    TEST_ASSERT_EQUAL_STRING("439.9875", config::formatFrequency(439987500).c_str());
    TEST_ASSERT_EQUAL_STRING("433.000001", config::formatFrequency(433000001).c_str());
    uint32_t hz = 0;
    TEST_ASSERT_TRUE(config::parseFrequency("439", hz));
    TEST_ASSERT_EQUAL_UINT32(439000000, hz);
}

void test_line_reader_splits_and_rejects_long_lines() {
    config::LineReader reader;
    using Result = config::LineReader::Result;
    for (const char c : std::string("get\r")) TEST_ASSERT_TRUE(Result::Pending == reader.add(c));
    TEST_ASSERT_TRUE(Result::Line == reader.add('\n'));
    TEST_ASSERT_EQUAL_STRING("get", reader.line().c_str());
    for (size_t i = 0; i <= config::kMaxLineLength; ++i) reader.add('a');
    TEST_ASSERT_TRUE(Result::TooLong == reader.add('\n'));
    reader.add('x');
    TEST_ASSERT_TRUE(Result::Line == reader.add('\n'));
    TEST_ASSERT_EQUAL_STRING("x", reader.line().c_str());
}

void test_accepts_only_the_three_bands() {
    for (const uint32_t hz : {300000000U, 348000000U, 387000000U, 464000000U, 779000000U,
                              928000000U}) {
        TEST_ASSERT_TRUE(config::validFrequency(hz));
    }
    for (const uint32_t hz : {0U, 299999999U, 348000001U, 386999999U, 464000001U, 778999999U,
                              928000001U}) {
        TEST_ASSERT_FALSE(config::validFrequency(hz));
    }
}

void test_selects_antenna_and_calibration_by_frequency() {
    radio::AntennaSwitch antenna = radio::antennaSwitch(radio::bandFor(315000000));
    TEST_ASSERT_TRUE(antenna.sw1);
    TEST_ASSERT_FALSE(antenna.sw0);
    antenna = radio::antennaSwitch(radio::bandFor(438800000));
    TEST_ASSERT_TRUE(antenna.sw1);
    TEST_ASSERT_TRUE(antenna.sw0);
    antenna = radio::antennaSwitch(radio::bandFor(868000000));
    TEST_ASSERT_FALSE(antenna.sw1);
    TEST_ASSERT_TRUE(antenna.sw0);
    TEST_ASSERT_FALSE(radio::upperVco(430499999));
    TEST_ASSERT_TRUE(radio::upperVco(430500000));
    TEST_ASSERT_FALSE(radio::upperVco(315000000));
    TEST_ASSERT_TRUE(radio::upperVco(915000000));
}

struct MemoryStore : storage::Store {
    bool save(const storage::Message&) override { return true; }
    void remove(uint32_t) override {}
};

Reply send(config::MessageTransfer& transfer, const std::string& line) {
    Config config;
    return config::handleCommand(line, config, kNormal, &transfer);
}

void test_messages_survive_export_and_import() {
    MemoryStore store;
    storage::MessageLog source(store);
    source.add(88, 3, "line \"one\"\nline\x04two", 0, 1795828530, 2, 1, -72);
    source.add(1000, 0, "123", 0);
    config::MessageTransfer from(source);
    const Reply exported = send(from, "messages export");
    expectOk(exported);
    TEST_ASSERT_EQUAL_UINT32(3, exported.lines.size());
    TEST_ASSERT_TRUE(exported.lines[0].find("\"received\":\"2026-11-28T01:15:30\"") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(exported.lines[0].find("\\u0004") != std::string::npos);
    TEST_ASSERT_TRUE(exported.lines[1].find("\"received\":null") != std::string::npos);

    storage::MessageLog target(store);
    target.add(5, 3, "replaced", 0);
    config::MessageTransfer to(target);
    expectOk(send(to, "messages begin"));
    for (size_t i = 0; i + 1U < exported.lines.size(); ++i) {
        expectOk(send(to, "messages add " + exported.lines[i].substr(2)));
    }
    TEST_ASSERT_EQUAL_UINT32(1, target.all().size());  // Unchanged until committed.
    const Reply committed = send(to, "messages commit");
    expectOk(committed);
    TEST_ASSERT_TRUE(committed.messagesReplaced);
    TEST_ASSERT_EQUAL_UINT32(2, target.all().size());
    for (size_t i = 0; i < 2U; ++i) {
        TEST_ASSERT_EQUAL_STRING(exported.lines[i].c_str(),
                                 ("= " + config::encodeMessage(target.all()[i])).c_str());
    }
}

void test_bad_message_imports_are_refused() {
    MemoryStore store;
    storage::MessageLog log(store);
    log.add(88, 3, "kept", 0);
    config::MessageTransfer transfer(log);
    expectError(send(transfer, "messages commit"));
    expectError(send(transfer, "messages add {\"ric\":1,\"function\":3,\"text\":\"a\"}"));
    expectOk(send(transfer, "messages begin"));
    for (const char* json :
         {"", "{}", "{\"ric\":1,\"text\":\"a\"}", "{\"ric\":9999999,\"function\":3,\"text\":\"a\"}",
          "{\"ric\":1,\"function\":4,\"text\":\"a\"}",
          "{\"ric\":1,\"function\":3,\"text\":\"a\",\"read\":1}",
          "{\"ric\":1,\"function\":3,\"text\":\"a\",\"received\":\"yesterday\"}"}) {
        expectError(send(transfer, std::string("messages add ") + json));
    }
    TEST_ASSERT_EQUAL_STRING("kept", log.all()[0].text.c_str());
    Config config;
    expectError(config::handleCommand("messages export", config, kNormal));
}

void test_old_alert_name_is_still_read() {
    config::RicTable rics;
    TEST_ASSERT_TRUE(config::decodeRics(
        "[{\"ric\":5,\"type\":\"group\",\"name\":\"a\",\"alert\":false}]", rics));
    TEST_ASSERT_FALSE(rics.find(5)->notify);
}

void test_mute_and_priority_are_configured_per_ric() {
    Config config;
    expectOk(run(config, "ric add 1000 group News"));
    expectOk(run(config, "ric mute 1000 on"));
    expectOk(run(config, "ric priority 1000 on"));
    expectOk(run(config, "ric add 1000 group Headlines"));  // Renaming keeps both.
    Config copy;
    expectOk(run(copy, "config import " + config::exportConfig(config, false)));
    TEST_ASSERT_TRUE(copy.rics.find(1000)->muted);
    TEST_ASSERT_TRUE(copy.rics.find(1000)->priority);
    expectError(run(copy, "config import {\"version\":1,\"rics\":[{\"ric\":5,"
                          "\"type\":\"group\",\"name\":\"a\",\"priority\":1}]}"));
}

void test_owner_can_be_cleared_and_must_be_text() {
    Config config;
    expectOk(run(config, "set owner Alex"));
    expectOk(run(config, "set owner"));
    TEST_ASSERT_TRUE(config.owner.empty());
    expectError(run(config, "config import {\"version\":1,\"settings\":{\"owner\":5}}"));
    expectOk(run(config, "config import {\"version\":1,\"settings\":{\"owner\":\"Sam\"}}"));
    TEST_ASSERT_EQUAL_STRING("Sam", config.owner.c_str());
}

namespace contrast {
double channel(double value) {
    value /= 255.0;
    return value <= 0.03928 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4);
}
double luminance(uint16_t rgb565) {
    const double r = ((rgb565 >> 11) & 31) * 255.0 / 31.0;
    const double g = ((rgb565 >> 5) & 63) * 255.0 / 63.0;
    const double b = (rgb565 & 31) * 255.0 / 31.0;
    return 0.2126 * channel(r) + 0.7152 * channel(g) + 0.0722 * channel(b);
}
double ratio(uint16_t a, uint16_t b) {
    double x = luminance(a), y = luminance(b);
    if (x < y) std::swap(x, y);
    return (x + 0.05) / (y + 0.05);
}
}  // namespace contrast

void test_every_theme_has_enough_contrast() {
    for (const ui::Theme& theme : ui::kThemes) {
        TEST_ASSERT_TRUE_MESSAGE(contrast::ratio(theme.colour, 0x0000) >= 4.5, theme.name);
        TEST_ASSERT_TRUE_MESSAGE(contrast::ratio(theme.colour, ui::kSelectedBackground) >= 4.5,
                                 theme.name);
    }
}

void test_sha256_matches_known_digests() {
    TEST_ASSERT_EQUAL_STRING(
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        config::sha256Hex("abc").c_str());
    TEST_ASSERT_EQUAL_STRING(
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        config::sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq").c_str());
}

config::PinLock makeLock() {
    return config::PinLock([]() { return std::string("0011223344556677"); });
}

void test_pin_guards_rics_frequency_and_owner_only() {
    config::PinLock pin = makeLock();
    Config config;
    auto send = [&](const std::string& line, uint32_t now = 1000) {
        return config::handleCommand(line, config, kNormal, nullptr, &pin, now);
    };
    expectOk(send("ric add 88 personal Alex"));  // No PIN yet.
    expectOk(send("pin set 1234"));
    TEST_ASSERT_TRUE(pin.stored().find("1234") == std::string::npos);
    expectOk(send("lock"));
    for (const char* line : {"ric add 89 personal Sam", "ric notify 88 off", "ric remove 88",
                             "freq 439.000", "set frequency 439.000", "set owner Thief", "set baud 512", "set rubricric 1031",
                             "set rubricselect locked", "pin clear",
                             "pin set 9999"}) {
        expectError(send(line));
    }
    expectError(send("config import {\"version\":1,\"settings\":{\"frequency_hz\":439000000}}"));
    expectError(send("config import {\"version\":1,\"rics\":[]}"));
    expectError(send("config import {\"version\":1,\"settings\":{\"owner\":\"Thief\"}}"));
    TEST_ASSERT_TRUE(config.owner.empty());
    TEST_ASSERT_EQUAL_UINT32(1, config.rics.entries().size());
    TEST_ASSERT_EQUAL_UINT32(config::kDefaultFrequencyHz, config.frequencyHz);
    // Other settings, and imports that leave both alone, are allowed.
    expectOk(send("set volume 3"));
    expectOk(send("config import " + config::exportConfig(config, false)));
    expectOk(send("unlock 1234"));
    expectOk(send("freq 439.000"));
    expectOk(send("ric remove 88"));
    // An idle session locks itself again.
    expectError(send("ric add 89 personal Sam", 1000 + config::PinLock::kIdleLockMs));
    TEST_ASSERT_TRUE(send("hello x").lines[0].find("\"pin\":true") != std::string::npos);
}

void test_wrong_pins_slow_down_and_survive_restart() {
    config::PinLock pin = makeLock();
    pin.set("1234", 0);
    pin.lock();
    uint32_t wait = 0;
    for (int i = 0; i < 3; ++i) {
        TEST_ASSERT_TRUE(pin.unlock("0000", 0, wait) == config::PinLock::Result::Wrong);
    }
    TEST_ASSERT_TRUE(pin.unlock("1234", 0, wait) == config::PinLock::Result::Wait);
    TEST_ASSERT_EQUAL_UINT32(1000, wait);
    // The count and the wait carry over a restart.
    config::PinLock restarted = makeLock();
    restarted.load(pin.stored(), pin.failures(), 50);
    TEST_ASSERT_TRUE(restarted.unlock("1234", 60, wait) == config::PinLock::Result::Wait);
    TEST_ASSERT_TRUE(restarted.unlock("1234", 1050, wait) == config::PinLock::Result::Ok);
    TEST_ASSERT_EQUAL_UINT8(0, restarted.failures());
    TEST_ASSERT_FALSE(config::PinLock::validPin("123"));
    TEST_ASSERT_FALSE(config::PinLock::validPin("12a4"));
    TEST_ASSERT_FALSE(config::PinLock::validPin("123456789"));
}

// Encode as DAPNET Core's SkyperProtocol does.
std::string shifted(const std::string& text) {
    std::string out;
    for (const char c : text) out += static_cast<char>(c + 1);
    return out;
}

void test_rubric_pages_decode_as_dapnet_sends_them() {
    uint8_t rubric = 0;
    uint8_t slot = 0;
    std::string text;
    // Rubric 3, named "Wetter"; news 2 of rubric 3.
    const std::string name = std::string("1") + char(3 + 0x1F) + char(10 + 0x20) + shifted("Wetter");
    TEST_ASSERT_TRUE(config::parseRubricName(name, rubric, text));
    TEST_ASSERT_EQUAL_UINT8(3, rubric);
    TEST_ASSERT_EQUAL_STRING("Wetter", text.c_str());
    const std::string news = std::string() + char(3 + 0x1F) + char(2 + 0x20) + shifted("Sonnig, 21 C");
    TEST_ASSERT_TRUE(config::parseRubricNews(news, rubric, slot, text));
    TEST_ASSERT_EQUAL_UINT8(3, rubric);
    TEST_ASSERT_EQUAL_UINT8(2, slot);
    TEST_ASSERT_EQUAL_STRING("Sonnig, 21 C", text.c_str());
    // Not in either form.
    TEST_ASSERT_FALSE(config::parseRubricName("2Xyz", rubric, text));
    TEST_ASSERT_FALSE(config::parseRubricNews(std::string(1, char(0x1F)) + "!x", rubric, slot, text));
    TEST_ASSERT_FALSE(config::parseRubricNews(std::string() + char(0x22) + ' ', rubric, slot, text));
}

void test_rubrics_are_listed_as_silent_groups() {
    config::Rubrics rubrics;
    config::RicTable rics;
    rics.setRubrics(&rubrics);
    rics.put(config::makeRic(100, true, "Club"));
    rubrics.know(7);
    TEST_ASSERT_TRUE(rubrics.setName(3, "  Wetter\x01 "));
    TEST_ASSERT_FALSE(rubrics.setName(3, "Wetter"));
    // Hidden until enabled, and until chosen.
    rubrics.toggle(3);
    rubrics.toggle(7);
    TEST_ASSERT_EQUAL_UINT32(1, rics.groups().size());
    rubrics.setEnabled(true);
    const std::vector<config::Ric> groups = rics.groups();
    TEST_ASSERT_EQUAL_UINT32(3, groups.size());
    TEST_ASSERT_EQUAL_UINT32(config::rubricRic(3), groups[1].ric);
    TEST_ASSERT_EQUAL_STRING("Wetter", groups[1].name.c_str());
    TEST_ASSERT_EQUAL_STRING("Rubric 7", groups[2].name.c_str());
    TEST_ASSERT_EQUAL_STRING("Wetter", rics.label(config::rubricRic(3)).c_str());
    TEST_ASSERT_TRUE(rics.kind(config::rubricRic(7)) == storage::Kind::Group);
    TEST_ASSERT_FALSE(rics.alerts(config::rubricRic(7)));
    TEST_ASSERT_FALSE(rics.reminds(config::rubricRic(7)));
    // Hidden ones are left out.
    config::RubricSelection selection;
    selection.choice[3] = config::RubricChoice::Shown;
    selection.choice[7] = config::RubricChoice::Hidden;
    rubrics.setSelection(selection);
    TEST_ASSERT_EQUAL_UINT32(2, rics.groups().size());
    // Replacing the RIC list keeps the rubrics.
    config::RicTable other;
    rics = other;
    TEST_ASSERT_EQUAL_UINT32(1, rics.groups().size());
    // Nothing chosen shows nothing.
    rubrics.setSelection(config::RubricSelection());
    TEST_ASSERT_EQUAL_UINT32(0, rics.groups().size());
    // Names survive saving.
    config::Rubrics loaded;
    loaded.decodeNames(rubrics.encodeNames() + "x=bad\n96=bad\n");
    TEST_ASSERT_EQUAL_STRING("Wetter", loaded.label(3).c_str());
    TEST_ASSERT_TRUE(loaded.known(3));
    // Known rubrics without a name are kept too.
    TEST_ASSERT_TRUE(loaded.known(7));
    TEST_ASSERT_EQUAL_STRING("Rubric 7", loaded.label(7).c_str());
    TEST_ASSERT_FALSE(loaded.known(8));
}

void test_rubric_news_survives_export_and_import() {
    MemoryStore store;
    storage::MessageLog source(store);
    source.add(config::rubricRic(3), 3, "Sonnig", 0, 0, 0, 0, 0, 2);
    const std::string line = config::encodeMessage(source.all()[0]);
    TEST_ASSERT_TRUE(line.find("\"slot\":2") != std::string::npos);
    storage::Message decoded;
    std::string error;
    TEST_ASSERT_TRUE(config::decodeMessage(line, decoded, error));
    TEST_ASSERT_EQUAL_UINT32(config::rubricRic(3), decoded.ric);
    TEST_ASSERT_EQUAL_UINT8(2, decoded.slot);
    // Between the real RICs and the rubrics is refused.
    TEST_ASSERT_FALSE(config::decodeMessage(
        "{\"ric\":2097152,\"function\":3,\"text\":\"x\"}", decoded, error));
}

void test_rubric_selection_follows_its_mode() {
    config::PinLock pin = makeLock();
    config::Rubrics rubrics;
    rubrics.setName(3, "Wetter");
    rubrics.know(7);
    const config::DeviceInfo device = {"1.2.3", "board", false, &rubrics};
    Config config;
    config.rubricNames = rubrics.names();
    auto send = [&](const std::string& line) {
        return config::handleCommand(line, config, device, nullptr, &pin, 1000);
    };
    // Heard rubrics are hidden until shown.
    TEST_ASSERT_FALSE(config.rubricSelection.shown(3));
    expectOk(send("rubric hide 7"));
    expectOk(send("rubric show 31"));  // Not heard yet.
    expectError(send("rubric show 96"));
    const Reply list = send("rubric list");
    TEST_ASSERT_EQUAL_UINT32(4, list.lines.size());
    TEST_ASSERT_EQUAL_STRING("= 3 hidden default Wetter", list.lines[0].c_str());
    TEST_ASSERT_EQUAL_STRING("= 7 hidden hide", list.lines[1].c_str());
    TEST_ASSERT_EQUAL_STRING("= 31 shown show", list.lines[2].c_str());
    // Choices survive export and import.
    Config copy;
    std::string error;
    TEST_ASSERT_TRUE(config::importConfig(config::exportConfig(config, false), copy, false, error));
    TEST_ASSERT_TRUE(copy.rubricSelection == config.rubricSelection);
    TEST_ASSERT_FALSE(config::importConfig(
        "{\"version\":1,\"rubric_choices\":{\"shown\":[0]}}", copy, false, error));
    // Saved form.
    config::RubricSelection loaded;
    loaded.decode(config.rubricSelection.encode());
    TEST_ASSERT_TRUE(loaded == config.rubricSelection);
    // With a PIN, choices and the mode need it over serial.
    expectOk(send("pin set 1234"));
    expectOk(send("lock"));
    expectError(send("rubric hide 3"));
    expectError(send("set rubricselect locked"));
    expectOk(send("unlock 1234"));
    expectOk(send("set rubricselect locked"));
    expectOk(send("lock"));
    // Locked: unchosen rubrics are hidden, and choices need the PIN.
    TEST_ASSERT_FALSE(config.rubricSelection.shown(5));
    TEST_ASSERT_TRUE(config.rubricSelection.shown(31));
    expectError(send("rubric show 3"));
    expectError(send("config import {\"version\":1,\"rubric_choices\":{}}"));
    TEST_ASSERT_FALSE(config.rubricSelection.shown(3));
    // Nor can the pager change them.
    rubrics.setSelection(config.rubricSelection);
    TEST_ASSERT_FALSE(rubrics.toggle(31));
    TEST_ASSERT_TRUE(rubrics.shown(31));
}

void test_rubric_names_can_be_edited_with_the_pin() {
    config::PinLock pin = makeLock();
    const config::DeviceInfo device = {"1.2.3", "board", false, nullptr};
    Config config;
    auto send = [&](const std::string& line) {
        return config::handleCommand(line, config, device, nullptr, &pin, 1000);
    };
    expectOk(send("rubric name 28 Ham radio news"));
    expectOk(send("rubric name 5"));  // Known, without a name.
    expectError(send("rubric name 29 Seventeen letters"));
    TEST_ASSERT_EQUAL_STRING("Ham radio news", config.rubricNames.name[28].c_str());
    TEST_ASSERT_TRUE(config.rubricNames.known[5]);
    const Reply list = send("rubric list");
    TEST_ASSERT_EQUAL_STRING("= 5 hidden default", list.lines[0].c_str());
    TEST_ASSERT_EQUAL_STRING("= 28 hidden default Ham radio news", list.lines[1].c_str());
    // Names survive export and import, which replaces them all.
    const std::string json = config::exportConfig(config, false);
    TEST_ASSERT_TRUE(json.find("\"rubric_names\":{\"5\":\"\",\"28\":\"Ham radio news\"}") !=
                     std::string::npos);
    Config copy;
    std::string error;
    TEST_ASSERT_TRUE(config::importConfig(json, copy, false, error));
    TEST_ASSERT_TRUE(copy.rubricNames == config.rubricNames);
    TEST_ASSERT_TRUE(config::importConfig(
        "{\"version\":1,\"rubric_names\":{\"7\":\"Wetter\"}}", copy, false, error));
    TEST_ASSERT_FALSE(copy.rubricNames.known[28]);
    TEST_ASSERT_EQUAL_STRING("Wetter", copy.rubricNames.name[7].c_str());
    for (const char* bad : {"{\"0\":\"x\"}", "{\"96\":\"x\"}", "{\"7\":3}",
                            "{\"7\":\"Seventeen letters\"}", "[]"}) {
        TEST_ASSERT_FALSE_MESSAGE(config::importConfig(std::string("{\"version\":1,\"rubric_names\":") +
                                                           bad + "}", copy, false, error), bad);
    }
    // The names RIC is spelt rubric_name_ric in the JSON.
    TEST_ASSERT_TRUE(config::importConfig(
        "{\"version\":1,\"settings\":{\"rubric_name_ric\":4513}}", copy, false, error));
    TEST_ASSERT_EQUAL_UINT32(4513, copy.rubricNameRic);
    // Forgetting drops the name and the choice.
    expectOk(send("rubric show 28"));
    expectOk(send("rubric forget 28"));
    TEST_ASSERT_FALSE(config.rubricNames.known[28]);
    TEST_ASSERT_FALSE(config.rubricSelection.shown(28));
    // With a PIN, names and the names RIC need it.
    expectOk(send("pin set 1234"));
    expectOk(send("lock"));
    expectError(send("rubric name 5 Sport"));
    expectError(send("set rubricnameric 4600"));
    expectError(send("config import {\"version\":1,\"rubric_names\":{}}"));
    TEST_ASSERT_TRUE(config.rubricNames.known[5]);
    TEST_ASSERT_EQUAL_UINT32(4512, config.rubricNameRic);
    expectOk(send("unlock 1234"));
    expectOk(send("rubric name 5 Sport"));
}

void test_skyper_activation_calls_are_recognised() {
    // As DAPNET Core builds them for RIC 1234567 (low bits 7), expiring 11/26.
    const uint32_t ric = 1234567;
    const std::string call = "9)<::;;?";
    TEST_ASSERT_TRUE(config::isActivationCall(ric, 2, call));
    TEST_ASSERT_TRUE(config::isActivationCall(ric, 2, "9)<::;;;"));  // An older expiry.
    TEST_ASSERT_FALSE(config::isActivationCall(ric, 3, call));
    TEST_ASSERT_FALSE(config::isActivationCall(ric + 1, 2, call));
    TEST_ASSERT_TRUE(config::isActivationCall(8, 2, "2\"533448"));
}

void test_transmitter_idents_are_recognised() {
    std::string name;
    TEST_ASSERT_TRUE(config::parseTransmitterIdent(8, 3, "db0abc", name));
    TEST_ASSERT_EQUAL_STRING("db0abc", name.c_str());
    TEST_ASSERT_TRUE(config::parseTransmitterIdent(8, 3, " dl-sbg-zentral-nord ", name));
    TEST_ASSERT_EQUAL_STRING("dl-sbg-zentral-n", name.c_str());  // Cut to 16.
    name.clear();
    TEST_ASSERT_FALSE(config::parseTransmitterIdent(9, 3, "db0abc", name));
    TEST_ASSERT_FALSE(config::parseTransmitterIdent(8, 0, "db0abc", name));
    TEST_ASSERT_FALSE(config::parseTransmitterIdent(8, 3, "   ", name));
    TEST_ASSERT_FALSE(config::parseTransmitterIdent(8, 3, "two\nlines", name));
    TEST_ASSERT_FALSE(config::parseTransmitterIdent(8, 3, std::string(33, 'x'), name));
    TEST_ASSERT_TRUE(name.empty());
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_sha256_matches_known_digests);
    RUN_TEST(test_pin_guards_rics_frequency_and_owner_only);
    RUN_TEST(test_wrong_pins_slow_down_and_survive_restart);
    RUN_TEST(test_owner_can_be_cleared_and_must_be_text);
    RUN_TEST(test_every_theme_has_enough_contrast);
    RUN_TEST(test_old_alert_name_is_still_read);
    RUN_TEST(test_mute_and_priority_are_configured_per_ric);
    RUN_TEST(test_messages_survive_export_and_import);
    RUN_TEST(test_rubric_pages_decode_as_dapnet_sends_them);
    RUN_TEST(test_rubrics_are_listed_as_silent_groups);
    RUN_TEST(test_rubric_news_survives_export_and_import);
    RUN_TEST(test_rubric_selection_follows_its_mode);
    RUN_TEST(test_skyper_activation_calls_are_recognised);
    RUN_TEST(test_rubric_names_can_be_edited_with_the_pin);
    RUN_TEST(test_transmitter_idents_are_recognised);
    RUN_TEST(test_bad_message_imports_are_refused);
    RUN_TEST(test_accepts_only_the_three_bands);
    RUN_TEST(test_selects_antenna_and_calibration_by_frequency);
    RUN_TEST(test_hello_identifies_the_device_and_echoes_the_nonce);
    RUN_TEST(test_blank_lines_are_ignored_and_unknown_commands_refused);
    RUN_TEST(test_rics_are_added_listed_and_removed);
    RUN_TEST(test_ric_choices_survive_a_rename_but_not_a_change_of_type);
    RUN_TEST(test_invalid_ric_commands_are_refused);
    RUN_TEST(test_table_holds_32_rics);
    RUN_TEST(test_settings_can_be_read_and_written);
    RUN_TEST(test_show_all_needs_a_build_that_supports_it);
    RUN_TEST(test_config_export_can_be_imported);
    RUN_TEST(test_import_keeps_what_it_leaves_out);
    RUN_TEST(test_bad_import_changes_nothing);
    RUN_TEST(test_stored_ric_list_round_trips);
    RUN_TEST(test_labels_and_categories);
    RUN_TEST(test_reboot_is_requested_after_ok);
    RUN_TEST(test_frequency_register_and_text);
    RUN_TEST(test_line_reader_splits_and_rejects_long_lines);
    return UNITY_END();
}
