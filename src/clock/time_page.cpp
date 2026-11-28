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
    if (function != 3U) return Source::None;
    if (ric == 216U) return Source::Utc;
    if (ric == 224U) return Source::Local;
    return Source::None;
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
    const int year = 2000 + field[0];
    const int month = field[1];
    const int day = field[2];
    if (year < 2024 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month) ||
        field[3] > 23 || field[4] > 59 || field[5] > 59) {
        return false;
    }

    uint32_t days = 0;
    for (int y = 1970; y < year; ++y) days += leapYear(y) ? 366U : 365U;
    for (int m = 1; m < month; ++m) days += daysInMonth(year, m);
    days += day - 1;
    epoch = days * kSecondsPerDay + field[3] * 3600U + field[4] * 60U + field[5];
    return true;
}

namespace {

struct Calendar {
    unsigned day;
    const char* month;
    int year;
    unsigned hour;
    unsigned minute;
    unsigned second;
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
                    static_cast<unsigned>(seconds % 60U)};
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

std::string clockText(uint32_t now) {
    if (now == 0U) return "--:--";
    const Calendar c = split(now);
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%02u:%02u", c.hour, c.minute);
    return buffer;
}

}  // namespace timepage
