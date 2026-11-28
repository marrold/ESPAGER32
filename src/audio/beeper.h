#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>

#include "ringtones.h"

namespace audio {

// Plays ringtones on the I2S speaker amplifier without blocking. The shared
// peripheral rail must be powered. Call update() from the main loop.
class Beeper {
public:
    bool begin();
    // Start the selected ringtone, restarting it if already playing.
    void play() { play(ringtone(ringtone_)); }
    // The ringtone must outlive playback.
    void play(const Ringtone& tune);
    bool playing() const { return playing_; }
    void setVolume(uint8_t level);  // 0 (silent) to 10, in 3 dB steps.
    void setRingtone(uint8_t index) { ringtone_ = index; }
    void update();

private:
    static constexpr size_t kChunkFrames = 128U;
    static constexpr size_t kWaveSize = 256U;

    int16_t nextSample(bool& finished);
    void fillChunk();

    i2s_chan_handle_t channel_ = nullptr;
    int16_t chunk_[kChunkFrames * 2U]{};  // Interleaved stereo.
    size_t chunkBytes_ = 0;
    size_t chunkSent_ = 0;
    size_t note_ = 0;
    uint32_t frame_ = 0;  // Position within the current note or the tail.
    uint8_t ringtone_ = kDefaultRingtone;
    const Ringtone* tune_ = nullptr;
    int16_t wave_[kWaveSize]{};  // One softened cycle at full scale.
    int16_t amplitude_ = 0;
    bool playing_ = false;
};

}  // namespace audio
