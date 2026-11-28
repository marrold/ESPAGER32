#pragma once

#include <stdint.h>

#include <string>

namespace timepage {

// Clock values are wall-clock seconds since 1970 with no timezone applied.

// AlphaPoc time pages, as sent by DAPNET: function 3, RIC 216 for UTC and RIC
// 224 for local time.
enum class Source { None, Utc, Local };
Source source(uint32_t ric, uint8_t function);

// The payload is a literal template such as "YYYYMMDDHHMMSS" followed by the
// time as yymmddhhmmss. Returns false if it is malformed.
bool parse(const std::string& text, uint32_t& epoch);

// "28 Nov 14:05". Empty if the time is unknown.
std::string dateTime(uint32_t epoch);

// "28 Nov 2026 14:05:12". Empty if the time is unknown.
std::string fullDateTime(uint32_t epoch);

// "14:05", or "--:--" if the time is unknown.
std::string clockText(uint32_t now);

}  // namespace timepage
