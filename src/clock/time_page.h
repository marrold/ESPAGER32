#pragma once

#include <stdint.h>

#include <string>

namespace timepage {

// Clock values are wall-clock seconds since 1970 with no timezone applied.

// The time pages DAPNET sends, for different pager makes:
//   AlphaPoc:   function 3, RIC 216 (UTC) or 224 (local). A literal template
//               such as "YYYYMMDDHHMMSS" followed by yymmddhhmmss.
//   Skyper:     function 0 (numeric), RIC 2504, UTC. "hhmmss   ddmmyy".
//   Swissphone: function 3, RIC 200 (UTC) or 208 (local). "XTIME=hhmmddmmyy",
//               usually sent twice.
enum class Source { None, Utc, Local };
enum class Format { AlphaPoc, Skyper, Swissphone };
Source source(uint32_t ric, uint8_t function);
// Which layout a time page from this RIC uses. Only meaningful if source() is
// not None.
Format format(uint32_t ric);

// Read the time from a page. Returns false if it is malformed.
bool parse(const std::string& text, Format format, uint32_t& epoch);
// The AlphaPoc layout.
bool parse(const std::string& text, uint32_t& epoch);

// "28 Nov 14:05". Empty if the time is unknown.
std::string dateTime(uint32_t epoch);

// "28 Nov 2026 14:05:12". Empty if the time is unknown.
std::string fullDateTime(uint32_t epoch);

// "2026-11-28T14:05:12", and the reverse. Empty if the time is unknown.
std::string isoDateTime(uint32_t epoch);
bool parseIso(const std::string& text, uint32_t& epoch);

// "14:05", or "--:--" if the time is unknown.
std::string clockText(uint32_t now);

}  // namespace timepage
