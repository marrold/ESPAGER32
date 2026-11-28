#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>

namespace audio {

// Plays a short tone on the I2S speaker amplifier without blocking. The shared
// peripheral rail must be powered. Call update() from the main loop.
class Beeper {
public:
    bool begin();
    void beep();
    void update();

private:
    static constexpr size_t kChunkFrames = 128U;

    void fillChunk();

    i2s_chan_handle_t channel_ = nullptr;
    int16_t chunk_[kChunkFrames * 2U]{};  // Interleaved stereo.
    size_t chunkBytes_ = 0;
    size_t chunkSent_ = 0;
    uint32_t frame_ = 0;
    bool playing_ = false;
};

}  // namespace audio
