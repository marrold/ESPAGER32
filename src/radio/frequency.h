#pragma once

#include <stdint.h>

namespace radio {

// The CC1101's three tuning ranges. The board switches its antenna to a matching
// circuit for each.
enum class Band : uint8_t { Invalid, Mhz315, Mhz434, Mhz868 };

inline Band bandFor(uint32_t hz) {
    if (hz >= 300000000U && hz <= 348000000U) return Band::Mhz315;
    if (hz >= 387000000U && hz <= 464000000U) return Band::Mhz434;
    if (hz >= 779000000U && hz <= 928000000U) return Band::Mhz868;
    return Band::Invalid;
}

// The levels for the antenna switch pins, from LilyGo's schematic.
struct AntennaSwitch {
    bool sw1;
    bool sw0;
};

inline AntennaSwitch antennaSwitch(Band band) {
    if (band == Band::Mhz315) return {true, false};
    if (band == Band::Mhz868) return {false, true};
    return {true, true};
}

// Whether the upper part of a range, which needs different calibration settings.
// The boundaries are those used by Bruce.
inline bool upperVco(uint32_t hz) {
    switch (bandFor(hz)) {
        case Band::Mhz315: return hz >= 322880000U;
        case Band::Mhz434: return hz >= 430500000U;
        case Band::Mhz868: return hz >= 861000000U;
        default: return false;
    }
}

// The CC1101 frequency register value for a 26 MHz crystal, rounded.
inline uint32_t frequencyWord(uint32_t hz) {
    return static_cast<uint32_t>(
        ((static_cast<uint64_t>(hz) << 16U) + 13000000U) / 26000000U);
}

}  // namespace radio
