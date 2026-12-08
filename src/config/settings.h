#pragma once

#include <stdint.h>

#include <string>

#include "clock/time_zone.h"
#include "ric_table.h"
#include "ui/controller.h"
#include "ui/themes.h"
#include "radio/baud.h"

namespace config {

constexpr uint32_t kDefaultFrequencyHz = 438800000U;

// Whether this build can be told to receive RICs that are not configured.
#if defined(ESPAGER32_ALL_RICS) && ESPAGER32_ALL_RICS
constexpr bool kAllRicsBuild = true;
#else
constexpr bool kAllRicsBuild = false;
#endif

// How long repeats of a page are ignored.
constexpr ui::Interval kDedupe[] = {{"", "off", 0},        {"", "1m", 60000},
                                    {"", "5m", 300000},    {"", "15m", 900000},
                                    {"", "30m", 1800000},  {"", "1h", 3600000}};
constexpr uint8_t kDedupeCount = sizeof(kDedupe) / sizeof(kDedupe[0]);
constexpr uint8_t kDefaultDedupe = 4U;

// Everything a user can change.
struct Config {
    uint8_t volume = ui::kMaxVolume;
    uint8_t ringtone = audio::kDefaultRingtone;
    uint8_t ledColour = ui::kDefaultLedColour;
    uint8_t reminder = ui::kDefaultReminder;
    uint8_t brightness = ui::kDefaultBrightness;
    uint8_t timeout = ui::kDefaultTimeout;
    bool keyLock = true;
    uint8_t saver = static_cast<uint8_t>(ui::Saver::Low);
    bool showAll = false;
    uint8_t dedupe = kDefaultDedupe;
    bool mute = false;
    bool chargeLights = true;
    uint8_t theme = ui::kDefaultTheme;
    bool german = false;  // Spell out German characters.
    bool eventLog = false;  // Keep a log of boots and battery levels in flash.
    uint32_t baud = radio::kDefaultBaud;
    bool rubrics = false;  // Receive DAPNET rubrics (news) as groups.
    uint32_t rubricRic = kRubricNewsRic;  // Where rubric news arrives.
    uint32_t rubricNameRic = kRubricNameRic;  // Where rubric names arrive.
    RubricSelection rubricSelection;
    RubricNames rubricNames;
    uint8_t timeZone = timezone_rules::kDefaultZone;  // Local time; the clock keeps UTC.
    uint8_t dst = timezone_rules::kDefaultDst;
    std::string owner;  // Shown on screen; may be empty.
    uint32_t frequencyHz = kDefaultFrequencyHz;
    RicTable rics;
};

constexpr size_t kMaxOwnerLength = 24U;
// Printable ASCII without leading or trailing spaces, or empty.
bool validOwner(const std::string& owner);

bool validFrequency(uint32_t hz);
// Parse megahertz, such as "439.9875". Does not check the range.
bool parseFrequency(const std::string& text, uint32_t& hz);
// Megahertz with at least three decimal places.
std::string formatFrequency(uint32_t hz);

// The RIC list as a JSON array, used for storage.
std::string encodeRics(const RicTable& rics);
bool decodeRics(const std::string& json, RicTable& rics);

// The whole configuration as one line of JSON.
std::string exportConfig(const Config& config, bool allRicsBuild);
// Apply an exported configuration. Settings left out keep their values, and a
// RIC list replaces the current one. Nothing changes if any part is invalid.
bool importConfig(const std::string& json, Config& config, bool allRicsBuild,
                  std::string& error);

// Individual settings by name, as used by the serial protocol.
extern const char* const kSettingKeys[];
extern const size_t kSettingKeyCount;
bool getSetting(const Config& config, const std::string& key, bool allRicsBuild,
                std::string& value);
bool setSetting(Config& config, const std::string& key, const std::string& value,
                bool allRicsBuild, std::string& error);

bool equalsIgnoreCase(const std::string& left, const std::string& right);

}  // namespace config
