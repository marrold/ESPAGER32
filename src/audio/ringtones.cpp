#include "ringtones.h"

namespace audio {

namespace {

// "SMS" in Morse code.
const Note kNokiaSms[] = {
    {1760, 70}, {0, 50}, {1760, 70}, {0, 50}, {1760, 70}, {0, 150},
    {1760, 200}, {0, 50}, {1760, 200}, {0, 150},
    {1760, 70}, {0, 50}, {1760, 70}, {0, 50}, {1760, 70},
};

// The phrase from Francisco Tarrega's "Gran Vals", at 180 beats per minute.
const Note kNokiaTune[] = {
    {1319, 167}, {1175, 167}, {740, 333}, {831, 333},
    {1109, 167}, {988, 167},  {587, 333}, {659, 333},
    {988, 167},  {880, 167},  {554, 333}, {659, 333}, {880, 667},
};

// A Motorola radio's start-up sound, transcribed from a recording: C4 G4 E4 C5,
// two C6 beeps, then a quick C6 E6 G6 chirp.
const Note kMotorola[] = {
    {262, 200},  {392, 200}, {330, 200},  {523, 170}, {0, 90},
    {1047, 105}, {0, 75},    {1047, 160}, {0, 200},
    {1047, 60},  {1319, 60}, {1568, 60},
};

const Note kBeep[] = {{2000, 150}};

template <size_t N>
constexpr size_t length(const Note (&)[N]) {
    return N;
}

const Ringtone kRingtones[kRingtoneCount] = {
    {"Nokia SMS", kNokiaSms, length(kNokiaSms)},
    {"Nokia Tone", kNokiaTune, length(kNokiaTune)},
    {"Motorola", kMotorola, length(kMotorola)},
    {"Beep", kBeep, length(kBeep)},
};

const Note kStartup[] = {{784, 110}, {1047, 110}, {1319, 110}, {1568, 220}};

}  // namespace

const Ringtone& startupSound() {
    static const Ringtone kSound = {"Start-up", kStartup, length(kStartup)};
    return kSound;
}

float pitchGain(uint16_t hz) {
    constexpr float kFull = 900.0f;
    constexpr float kReduced = 2000.0f;
    constexpr float kMinimum = 0.6f;
    if (hz <= kFull) return 1.0f;
    if (hz >= kReduced) return kMinimum;
    return 1.0f - (1.0f - kMinimum) * (hz - kFull) / (kReduced - kFull);
}

const Ringtone& ringtone(uint8_t index) {
    return kRingtones[index < kRingtoneCount ? index : kDefaultRingtone];
}

}  // namespace audio
