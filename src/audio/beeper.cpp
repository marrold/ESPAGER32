#include "beeper.h"

#include <math.h>

#include "board/pins.h"

namespace audio {

namespace {

constexpr uint32_t kSampleRate = 16000U;
constexpr uint32_t kFadeFrames = kSampleRate * 6U / 1000U;
// Silence queued after a tune. It is longer than the DMA buffers, so the whole
// tune has played by the time the last of it has been accepted.
constexpr uint32_t kTailFrames = kSampleRate * 150U / 1000U;
// A sine wave pushed into soft clipping: nearly as loud as a square wave
// without its harsh upper harmonics.
constexpr float kDrive = 2.0f;
constexpr float kMaxAmplitude = 32767.0f;
constexpr uint8_t kMaxLevel = 10U;

}  // namespace

void Beeper::setVolume(uint8_t level) {
    if (level > kMaxLevel) level = kMaxLevel;
    amplitude_ = level == 0U ? 0
                             : static_cast<int16_t>(
                                   kMaxAmplitude *
                                   powf(10.0f, -3.0f * (kMaxLevel - level) / 20.0f));
}

bool Beeper::begin() {
    for (size_t i = 0; i < kWaveSize; ++i) {
        const float sine = sinf(2.0f * static_cast<float>(M_PI) * i / kWaveSize);
        wave_[i] = static_cast<int16_t>(kMaxAmplitude * tanhf(kDrive * sine) / tanhf(kDrive));
    }
    setVolume(kMaxLevel);
    i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channelConfig.auto_clear = true;  // Send silence rather than repeating old audio.
    if (i2s_new_channel(&channelConfig, &channel_, nullptr) != ESP_OK) return false;

    i2s_std_config_t config = {};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    config.slot_cfg =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk = board::kSpeakerBitClock;
    config.gpio_cfg.ws = board::kSpeakerWordSelect;
    config.gpio_cfg.dout = board::kSpeakerData;
    config.gpio_cfg.din = I2S_GPIO_UNUSED;

    if (i2s_channel_init_std_mode(channel_, &config) != ESP_OK) {
        i2s_del_channel(channel_);
        channel_ = nullptr;
        return false;
    }
    return true;
}

void Beeper::play(const Ringtone& tune) {
    if (channel_ == nullptr || amplitude_ == 0) return;
    tune_ = &tune;
    note_ = 0;
    frame_ = 0;
    chunkBytes_ = 0;
    chunkSent_ = 0;
    if (!playing_) playing_ = i2s_channel_enable(channel_) == ESP_OK;
    update();
}

int16_t Beeper::nextSample(bool& finished) {
    const Ringtone& tune = *tune_;
    while (note_ < tune.count) {
        const Note& note = tune.notes[note_];
        const uint32_t frames = kSampleRate * note.ms / 1000U;
        if (frame_ >= frames) {
            ++note_;
            frame_ = 0;
            continue;
        }
        const uint32_t position = frame_++;
        if (note.hz == 0U) return 0;
        // Fade both ends briefly to soften clicks.
        const uint32_t edge = min(position, frames - position);
        const int32_t level = edge < kFadeFrames
                                  ? amplitude_ * static_cast<int32_t>(edge) /
                                        static_cast<int32_t>(kFadeFrames)
                                  : amplitude_;
        const uint32_t phase = (position * note.hz) % kSampleRate;
        const int32_t shape = wave_[phase * kWaveSize / kSampleRate];
        const int32_t gain = static_cast<int32_t>(level * pitchGain(note.hz));
        return static_cast<int16_t>(shape * gain / 32767);
    }
    finished = frame_ >= kTailFrames;
    if (!finished) ++frame_;
    return 0;
}

void Beeper::fillChunk() {
    size_t count = 0;
    bool finished = false;
    while (count < kChunkFrames) {
        const int16_t sample = nextSample(finished);
        if (finished) break;
        chunk_[count * 2U] = sample;
        chunk_[count * 2U + 1U] = sample;
        ++count;
    }
    chunkBytes_ = count * 2U * sizeof(int16_t);
    chunkSent_ = 0;
}

void Beeper::update() {
    while (playing_) {
        if (chunkSent_ == chunkBytes_) {
            fillChunk();
            if (chunkBytes_ == 0U) {
                // Stopping the clocks lets the amplifier shut down.
                i2s_channel_disable(channel_);
                playing_ = false;
                return;
            }
        }

        // A zero timeout returns as soon as the DMA buffers are full.
        size_t written = 0;
        i2s_channel_write(channel_, reinterpret_cast<const uint8_t*>(chunk_) + chunkSent_,
                          chunkBytes_ - chunkSent_, &written, 0);
        chunkSent_ += written;
        if (chunkSent_ != chunkBytes_) return;
    }
}

}  // namespace audio
