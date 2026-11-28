#pragma once

#include <stddef.h>
#include <stdint.h>

namespace audio {

struct Note {
    uint16_t hz;  // Zero is a rest.
    uint16_t ms;
};

struct Ringtone {
    const char* name;
    const Note* notes;
    size_t count;
};

constexpr uint8_t kRingtoneCount = 4U;
constexpr uint8_t kDefaultRingtone = 3U;  // Beep.

// Played once at start-up.
const Ringtone& startupSound();

// Loudness trim for a pitch, from 0 to 1. Higher notes carry further on the
// small speaker and to the ear, so they are played more quietly.
float pitchGain(uint16_t hz);

// Out-of-range indexes give the default.
const Ringtone& ringtone(uint8_t index);

}  // namespace audio
