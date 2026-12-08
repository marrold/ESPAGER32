#include "time_page.h"

#include <stdio.h>

namespace timepage {

namespace {

constexpr uint32_t kSecondsPerDay = 86400U;
constexpr size_t kDigits = 12U;

bool leapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int daysInMonth(int year, int month) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && leapYear(year) ? 29 : kDays[month - 1];
}

}  // namespace

Source source(uint32_t ric, uint8_t function) {
    if (ric == 2504U) return function == 0U ? Source::Utc : Source::None;
    if (function != 3U) return Source::None;
    if (ric == 216U || ric == 200U) return Source::Utc;
    if (ric == 224U || ric == 208U) return Source::Local;
    return Source::None;
}

Format format(uint32_t ric) {
    if (ric == 2504U) return Format::Skyper;
    if (ric == 200U || ric == 208U) return Format::Swissphone;
    return Format::AlphaPoc;
}

namespace {

// Seconds since 1970 for a time with a two-digit year, or false if invalid.
bool toEpoch(int yy, int month, int day, int hour, int minute, int second, uint32_t& epoch) {
    const int year = 2000 + yy;
    if (year < 2024 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month) ||
        hour > 23 || minute > 59 || second > 59) {
        return false;
    }
    uint32_t days = 0;
    for (int y = 1970; y < year; ++y) days += leapYear(y) ? 366U : 365U;
    for (int m = 1; m < month; ++m) days += daysInMonth(year, m);
    days += day - 1;
    epoch = days * kSecondsPerDay + hour * 3600U + minute * 60U + second;
    return true;
}

// The two-digit numbers in the first run of count digits at or after start.
bool pairsAt(const std::string& text, size_t start, size_t count, int* pairs) {
    if (start + count > text.size()) return false;
    for (size_t i = 0; i < count; ++i) {
        if (text[start + i] < '0' || text[start + i] > '9') return false;
    }
    for (size_t i = 0; i < count / 2U; ++i) {
        pairs[i] = (text[start + 2 * i] - '0') * 10 + (text[start + 2 * i + 1] - '0');
    }
    return true;
}

bool parseSkyper(const std::string& text, uint32_t& epoch) {
    // Six digits of time, any spaces, then six of date.
    const size_t start = text.find_first_of("0123456789");
    int time[3];
    int date[3];
    if (start == std::string::npos || !pairsAt(text, start, 6U, time)) return false;
    const size_t next = text.find_first_of("0123456789", start + 6U);
    if (next == std::string::npos || text.find_first_not_of(' ', start + 6U) != next ||
        !pairsAt(text, next, 6U, date)) {
        return false;
    }
    return toEpoch(date[2], date[1], date[0], time[0], time[1], time[2], epoch);
}

bool parseSwissphone(const std::string& text, uint32_t& epoch) {
    const size_t start = text.find("XTIME=");
    int field[5];  // hh mm dd mm yy
    if (start == std::string::npos || !pairsAt(text, start + 6U, 10U, field)) return false;
    return toEpoch(field[4], field[3], field[2], field[0], field[1], 0, epoch);
}

}  // namespace

bool parse(const std::string& text, Format format, uint32_t& epoch) {
    switch (format) {
        case Format::Skyper:
            return parseSkyper(text, epoch);
        case Format::Swissphone:
            return parseSwissphone(text, epoch);
        case Format::AlphaPoc:
            break;
    }
    return parse(text, epoch);
}

bool parse(const std::string& text, uint32_t& epoch) {
    const size_t start = text.find_first_not_of("YMDHSymdhs");
    if (start == std::string::npos) return false;
    size_t end = text.find_first_not_of("0123456789", start);
    if (end == std::string::npos) end = text.size();
    if (end - start < kDigits) return false;

    // If digits fill the template too, the actual time is the last group.
    const size_t offset = end - kDigits;
    int field[6];
    for (int i = 0; i < 6; ++i) {
        field[i] = (text[offset + 2 * i] - '0') * 10 + (text[offset + 2 * i + 1] - '0');
    }
    return toEpoch(field[0], field[1], field[2], field[3], field[4], field[5], epoch);
}

namespace {

struct Calendar {
    unsigned day;
    const char* month;
    int year;
    unsigned hour;
    unsigned minute;
    unsigned second;
    unsigned monthNumber;
};

Calendar split(uint32_t epoch) {
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const uint32_t seconds = epoch % kSecondsPerDay;
    uint32_t days = epoch / kSecondsPerDay;
    int year = 1970;
    while (days >= (leapYear(year) ? 366U : 365U)) days -= leapYear(year++) ? 366U : 365U;
    int month = 1;
    while (days >= static_cast<uint32_t>(daysInMonth(year, month))) {
        days -= daysInMonth(year, month++);
    }
    return Calendar{static_cast<unsigned>(days + 1U), kMonths[month - 1], year,
                    static_cast<unsigned>(seconds / 3600U),
                    static_cast<unsigned>(seconds / 60U % 60U),
                    static_cast<unsigned>(seconds % 60U),
                    static_cast<unsigned>(month)};
}

}  // namespace

std::string dateTime(uint32_t epoch) {
    if (epoch == 0U) return std::string();
    const Calendar c = split(epoch);
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%u %s %02u:%02u", c.day, c.month, c.hour, c.minute);
    return buffer;
}

std::string fullDateTime(uint32_t epoch) {
    if (epoch == 0U) return std::string();
    const Calendar c = split(epoch);
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%u %s %d %02u:%02u:%02u", c.day, c.month, c.year, c.hour,
             c.minute, c.second);
    return buffer;
}

std::string isoDateTime(uint32_t epoch) {
    if (epoch == 0U) return std::string();
    const Calendar c = split(epoch);
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02u:%02u:%02u", c.year, c.monthNumber,
             c.day, c.hour, c.minute, c.second);
    return buffer;
}

bool parseIso(const std::string& text, uint32_t& epoch) {
    static const char kShape[] = "20dd-dd-ddTdd:dd:dd";
    if (text.size() != sizeof(kShape) - 1U) return false;
    std::string digits;
    for (size_t i = 0; i < text.size(); ++i) {
        const bool digit = text[i] >= '0' && text[i] <= '9';
        if (kShape[i] == 'd' ? !digit : text[i] != kShape[i]) return false;
        if (kShape[i] == 'd') digits += text[i];
    }
    return parse("YYMMDDHHMMSS" + digits, epoch);
}

std::string clockText(uint32_t now) {
    if (now == 0U) return "--:--";
    const Calendar c = split(now);
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%02u:%02u", c.hour, c.minute);
    return buffer;
}

}  // namespace timepage
