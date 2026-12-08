#pragma once

#include <stdint.h>

#include <string>

namespace timezone_rules {

// Summer time rules, as they stand in 2026.
//   Eu: last Sunday of March to last Sunday of October, at 01:00 UTC.
//   Us: second Sunday of March to first Sunday of November, at 02:00 local.
//   Au: first Sunday of October to first Sunday of April, at 02:00 standard.
//   Nz: last Sunday of September to first Sunday of April, at 02:00 standard.
enum class Dst : uint8_t { Off, Eu, Us, Au, Nz };

struct Zone {
    int16_t offset = 0;  // Minutes east of UTC, outside summer time.
    Dst dst = Dst::Off;
};

struct NamedZone {
    const char* name;  // As in the IANA time zone database.
    int16_t offset;
    Dst dst;
};

// The zones a pager can be set to: UTC, then common zones by name. Saved by
// name, so the order may change.
constexpr NamedZone kZones[] = {
    {"UTC", 0, Dst::Off},
    {"Africa/Johannesburg", 120, Dst::Off},
    {"Africa/Lagos", 60, Dst::Off},
    {"Africa/Nairobi", 180, Dst::Off},
    {"America/Anchorage", -540, Dst::Us},
    {"America/Chicago", -360, Dst::Us},
    {"America/Denver", -420, Dst::Us},
    {"America/Halifax", -240, Dst::Us},
    {"America/Los_Angeles", -480, Dst::Us},
    {"America/Mexico_City", -360, Dst::Off},
    {"America/New_York", -300, Dst::Us},
    {"America/Phoenix", -420, Dst::Off},
    {"America/Sao_Paulo", -180, Dst::Off},
    {"America/St_Johns", -210, Dst::Us},
    {"America/Toronto", -300, Dst::Us},
    {"America/Vancouver", -480, Dst::Us},
    {"Asia/Bangkok", 420, Dst::Off},
    {"Asia/Dubai", 240, Dst::Off},
    {"Asia/Hong_Kong", 480, Dst::Off},
    {"Asia/Jakarta", 420, Dst::Off},
    {"Asia/Karachi", 300, Dst::Off},
    {"Asia/Kathmandu", 345, Dst::Off},
    {"Asia/Kolkata", 330, Dst::Off},
    {"Asia/Manila", 480, Dst::Off},
    {"Asia/Seoul", 540, Dst::Off},
    {"Asia/Shanghai", 480, Dst::Off},
    {"Asia/Singapore", 480, Dst::Off},
    {"Asia/Taipei", 480, Dst::Off},
    {"Asia/Tokyo", 540, Dst::Off},
    {"Atlantic/Azores", -60, Dst::Eu},
    {"Atlantic/Canary", 0, Dst::Eu},
    {"Atlantic/Reykjavik", 0, Dst::Off},
    {"Australia/Adelaide", 570, Dst::Au},
    {"Australia/Brisbane", 600, Dst::Off},
    {"Australia/Darwin", 570, Dst::Off},
    {"Australia/Hobart", 600, Dst::Au},
    {"Australia/Melbourne", 600, Dst::Au},
    {"Australia/Perth", 480, Dst::Off},
    {"Australia/Sydney", 600, Dst::Au},
    {"Europe/Amsterdam", 60, Dst::Eu},
    {"Europe/Athens", 120, Dst::Eu},
    {"Europe/Berlin", 60, Dst::Eu},
    {"Europe/Brussels", 60, Dst::Eu},
    {"Europe/Bucharest", 120, Dst::Eu},
    {"Europe/Budapest", 60, Dst::Eu},
    {"Europe/Copenhagen", 60, Dst::Eu},
    {"Europe/Dublin", 0, Dst::Eu},
    {"Europe/Helsinki", 120, Dst::Eu},
    {"Europe/Istanbul", 180, Dst::Off},
    {"Europe/Kyiv", 120, Dst::Eu},
    {"Europe/Lisbon", 0, Dst::Eu},
    {"Europe/London", 0, Dst::Eu},
    {"Europe/Luxembourg", 60, Dst::Eu},
    {"Europe/Madrid", 60, Dst::Eu},
    {"Europe/Moscow", 180, Dst::Off},
    {"Europe/Oslo", 60, Dst::Eu},
    {"Europe/Paris", 60, Dst::Eu},
    {"Europe/Prague", 60, Dst::Eu},
    {"Europe/Riga", 120, Dst::Eu},
    {"Europe/Rome", 60, Dst::Eu},
    {"Europe/Sofia", 120, Dst::Eu},
    {"Europe/Stockholm", 60, Dst::Eu},
    {"Europe/Tallinn", 120, Dst::Eu},
    {"Europe/Vienna", 60, Dst::Eu},
    {"Europe/Vilnius", 120, Dst::Eu},
    {"Europe/Warsaw", 60, Dst::Eu},
    {"Europe/Zurich", 60, Dst::Eu},
    {"Pacific/Auckland", 720, Dst::Nz},
    {"Pacific/Honolulu", -600, Dst::Off},
};
constexpr uint8_t kZoneCount = sizeof(kZones) / sizeof(kZones[0]);
constexpr uint8_t kDefaultZone = 0U;  // UTC

// Finds a zone by name, ignoring case. Returns false if it is not listed.
bool findZone(const std::string& name, uint8_t& index);
// The zone at an index; UTC if out of range.
Zone zoneAt(uint8_t index);
const char* zoneName(uint8_t index);
// The standard-time offset: "UTC", "UTC+1" or "UTC-3:30".
std::string offsetLabel(uint8_t index);

// The DST setting: the zone's own rules, never, or always a fixed shift.
struct DstChoice {
    const char* value;  // As used by the serial protocol.
    const char* label;  // As shown on the pager.
    int16_t minutes;    // Added all year, or -1 to follow the zone's rules.
};
constexpr DstChoice kDstChoices[] = {
    {"auto", "Auto", -1},   {"off", "Off", 0},         {"+0:30", "+30 min", 30},
    {"+1", "+1 hour", 60}, {"+2", "+2 hours", 120},
};
constexpr uint8_t kDstChoiceCount = sizeof(kDstChoices) / sizeof(kDstChoices[0]);
constexpr uint8_t kDefaultDst = 0U;  // Auto
// Finds a choice by value, ignoring case.
bool findDst(const std::string& value, uint8_t& index);

// Whether summer time applies at this UTC time.
bool summerTime(uint32_t utc, const Zone& zone);
// Wall-clock seconds for this UTC time. Zero, meaning unknown, stays zero.
uint32_t localTime(uint32_t utc, const Zone& zone);
// The same, for a zone index and a DST choice.
uint32_t localTime(uint32_t utc, uint8_t zoneIndex, uint8_t dstChoice);

}  // namespace timezone_rules
