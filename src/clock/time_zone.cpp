#include "time_zone.h"

#include <stdio.h>

namespace timezone_rules {

namespace {

constexpr int32_t kSecondsPerDay = 86400;

// Days since 1970-01-01 for a date (Howard Hinnant's days_from_civil).
int32_t daysFromCivil(int32_t year, int32_t month, int32_t day) {
    year -= month <= 2 ? 1 : 0;
    const int32_t era = year / 400;
    const int32_t yearOfEra = year - era * 400;
    const int32_t dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int32_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

int32_t yearOf(int32_t days) {
    days += 719468;
    const int32_t era = days / 146097;
    const int32_t dayOfEra = days - era * 146097;
    const int32_t yearOfEra =
        (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const int32_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const int32_t monthIndex = (5 * dayOfYear + 2) / 153;  // 0 is March.
    return yearOfEra + era * 400 + (monthIndex >= 10 ? 1 : 0);
}

int32_t weekday(int32_t days) { return (days + 4) % 7; }  // 0 is Sunday.

int32_t nthSunday(int32_t year, int32_t month, int32_t n) {
    const int32_t first = daysFromCivil(year, month, 1);
    return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}

int32_t lastSunday(int32_t year, int32_t month) {
    const int32_t next = daysFromCivil(month == 12 ? year + 1 : year, month == 12 ? 1 : month + 1, 1);
    const int32_t last = next - 1;
    return last - weekday(last);
}

}  // namespace

bool findZone(const std::string& name, uint8_t& index) {
    for (uint8_t i = 0; i < kZoneCount; ++i) {
        const char* candidate = kZones[i].name;
        size_t c = 0;
        for (; c < name.size() && candidate[c] != '\0'; ++c) {
            const char a = name[c] >= 'A' && name[c] <= 'Z' ? name[c] + 32 : name[c];
            const char b = candidate[c] >= 'A' && candidate[c] <= 'Z' ? candidate[c] + 32 : candidate[c];
            if (a != b) break;
        }
        if (c == name.size() && candidate[c] == '\0') {
            index = i;
            return true;
        }
    }
    return false;
}

Zone zoneAt(uint8_t index) {
    Zone zone;
    if (index < kZoneCount) {
        zone.offset = kZones[index].offset;
        zone.dst = kZones[index].dst;
    }
    return zone;
}

const char* zoneName(uint8_t index) {
    return kZones[index < kZoneCount ? index : kDefaultZone].name;
}

std::string offsetLabel(uint8_t index) {
    const int16_t minutes = zoneAt(index).offset;
    if (minutes == 0) return "UTC";
    const int size = minutes < 0 ? -minutes : minutes;
    char text[16];
    if (size % 60 == 0) {
        snprintf(text, sizeof(text), "UTC%c%d", minutes < 0 ? '-' : '+', size / 60);
    } else {
        snprintf(text, sizeof(text), "UTC%c%d:%02d", minutes < 0 ? '-' : '+', size / 60,
                 size % 60);
    }
    return text;
}

bool summerTime(uint32_t utc, const Zone& zone) {
    if (zone.dst == Dst::Off) return false;
    const int64_t now = utc;
    const int32_t year = yearOf(static_cast<int32_t>(utc / kSecondsPerDay));
    const int64_t offset = static_cast<int64_t>(zone.offset) * 60;
    const auto at = [](int32_t day, int64_t seconds) {
        return static_cast<int64_t>(day) * kSecondsPerDay + seconds;
    };
    switch (zone.dst) {
        case Dst::Eu:
            return now >= at(lastSunday(year, 3), 3600) && now < at(lastSunday(year, 10), 3600);
        case Dst::Us:
            // 02:00 standard time, and 02:00 summer time (01:00 standard).
            return now >= at(nthSunday(year, 3, 2), 7200 - offset) &&
                   now < at(nthSunday(year, 11, 1), 3600 - offset);
        case Dst::Au:
            // Southern: summer spans the new year. Both change at 02:00 standard.
            return now >= at(nthSunday(year, 10, 1), 7200 - offset) ||
                   now < at(nthSunday(year, 4, 1), 7200 - offset);
        case Dst::Nz:
            return now >= at(lastSunday(year, 9), 7200 - offset) ||
                   now < at(nthSunday(year, 4, 1), 7200 - offset);
        default:
            return false;
    }
}

uint32_t localTime(uint32_t utc, const Zone& zone) {
    if (utc == 0U) return 0U;
    const int32_t shift = (zone.offset + (summerTime(utc, zone) ? 60 : 0)) * 60;
    return static_cast<uint32_t>(static_cast<int64_t>(utc) + shift);
}

}  // namespace timezone_rules

namespace timezone_rules {

bool findDst(const std::string& value, uint8_t& index) {
    for (uint8_t i = 0; i < kDstChoiceCount; ++i) {
        const std::string candidate = kDstChoices[i].value;
        if (candidate.size() != value.size()) continue;
        bool same = true;
        for (size_t c = 0; c < value.size(); ++c) {
            const char lower = value[c] >= 'A' && value[c] <= 'Z' ? value[c] + 32 : value[c];
            same = same && lower == candidate[c];
        }
        if (same) {
            index = i;
            return true;
        }
    }
    return false;
}

uint32_t localTime(uint32_t utc, uint8_t zoneIndex, uint8_t dstChoice) {
    const Zone zone = zoneAt(zoneIndex);
    const int16_t fixed = kDstChoices[dstChoice < kDstChoiceCount ? dstChoice : kDefaultDst].minutes;
    if (utc == 0U || fixed < 0) return localTime(utc, zone);
    return static_cast<uint32_t>(static_cast<int64_t>(utc) + (zone.offset + fixed) * 60);
}

}  // namespace timezone_rules
