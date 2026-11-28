#include "beeper.h"

#include <math.h>

#include "board/pins.h"

namespace audio {

namespace {

constexpr uint32_t kSampleRate = 16000U;
constexpr uint32_t kToneHz = 2000U;
constexpr uint32_t kToneFrames = kSampleRate * 150U / 1000U;
constexpr uint32_t kFadeFrames = kSampleRate * 5U / 1000U;
// Silence queued after the tone. It is longer than the DMA buffers, so the whole
// tone has played by the time the last of it has been accepted.
constexpr uint32_t kTailFrames = kSampleRate * 150U / 1000U;
constexpr float kAmplitude = 29000.0f;  // About 90% of full scale.

}  // namespace

bool Beeper::begin() {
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

void Beeper::beep() {
    if (channel_ == nullptr) return;
    frame_ = 0;
    chunkBytes_ = 0;
    chunkSent_ = 0;
    if (!playing_) playing_ = i2s_channel_enable(channel_) == ESP_OK;
    update();
}

void Beeper::fillChunk() {
    size_t count = 0;
    for (; count < kChunkFrames && frame_ < kToneFrames + kTailFrames; ++count, ++frame_) {
        int16_t sample = 0;
        if (frame_ < kToneFrames) {
            // Fade both ends to avoid clicks.
            const uint32_t edge = min(frame_, kToneFrames - frame_);
            const float gain = edge < kFadeFrames ? static_cast<float>(edge) / kFadeFrames : 1.0f;
            const uint32_t phase = (frame_ * kToneHz) % kSampleRate;
            sample = static_cast<int16_t>(
                kAmplitude * gain * sinf(2.0f * static_cast<float>(M_PI) * phase / kSampleRate));
        }
        chunk_[count * 2U] = sample;
        chunk_[count * 2U + 1U] = sample;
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
