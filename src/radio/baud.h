#pragma once

#include <stdint.h>

namespace radio {

// The POCSAG speeds the receiver supports. Only one is received at a time.
constexpr uint32_t kBauds[] = {512U, 1200U, 2400U};
constexpr uint8_t kBaudCount = sizeof(kBauds) / sizeof(kBauds[0]);
constexpr uint32_t kDefaultBaud = 1200U;  // As sent by MMDVM and DAPNET.

inline bool validBaud(uint32_t baud) {
    for (const uint32_t candidate : kBauds) {
        if (candidate == baud) return true;
    }
    return false;
}

// CC1101 settings for a speed, with a 26 MHz crystal.
struct BaudProfile {
    uint8_t mdmcfg4;     // Receive bandwidth (58 kHz) and data rate exponent.
    uint8_t mdmcfg3;     // Data rate mantissa.
    uint16_t worEvent0;  // Wake-on-radio period, in units of 750 / 26 MHz.
    uint32_t syncWaitMs; // How long a detected preamble may last before sync.
};

// The preamble is 576 bits: 1125 ms at 512 baud, 480 ms at 1200 and 240 ms at
// 2400. Each wake-on-radio period is about half of it, so a preamble is always
// caught; the receive window is 12.5% of the period.
inline BaudProfile baudProfile(uint32_t baud) {
    if (baud == 512U) return {0xF4, 0x4A, 20800U, 1300U};  // 511.4 baud, 600 ms.
    if (baud == 2400U) return {0xF6, 0x83, 5200U, 400U};   // 2399.1 baud, 150 ms.
    return {0xF5, 0x83, 10400U, 700U};                     // 1199.5 baud, 300 ms.
}

}  // namespace radio
