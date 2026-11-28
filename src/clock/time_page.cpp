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

std::string format(uint32_t epoch, uint32_t now) {
    if (epoch == 0U) return std::string();
    const uint32_t seconds = epoch % kSecondsPerDay;
    char buffer[24];
    if (now != 0U && now / kSecondsPerDay == epoch / kSecondsPerDay) {
        snprintf(buffer, sizeof(buffer), "%02u:%02u", static_cast<unsigned>(seconds / 3600U),
                 static_cast<unsigned>(seconds / 60U % 60U));
        return buffer;
    }
    uint32_t days = epoch / kSecondsPerDay;
    int year = 1970;
    while (days >= (leapYear(year) ? 366U : 365U)) days -= leapYear(year++) ? 366U : 365U;
    int month = 1;
    while (days >= static_cast<uint32_t>(daysInMonth(year, month))) {
        days -= daysInMonth(year, month++);
    }
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    snprintf(buffer, sizeof(buffer), "%u %s %02u:%02u", static_cast<unsigned>(days + 1U),
             kMonths[month - 1], static_cast<unsigned>(seconds / 3600U),
             static_cast<unsigned>(seconds / 60U % 60U));
    return buffer;
}

std::string clockText(uint32_t now) { return now == 0U ? "--:--" : format(now, now); }

}  // namespace timepage
