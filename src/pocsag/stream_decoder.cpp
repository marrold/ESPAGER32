#include "stream_decoder.h"

#include "codeword.h"

namespace pocsag {

namespace {

// At least 56 of the last 64 bit boundaries must be transitions.
constexpr int kMinimumPreambleTransitions = 56;
// How long after the preamble a first sync word is still accepted.
constexpr uint16_t kPreambleValidBits = 640U;
constexpr int kMaximumSyncErrors = 2;
constexpr uint32_t kMaximumGapUs = 100000U;

bool matchesSync(uint32_t window, uint32_t sync) {
    return __builtin_popcount(window ^ sync) <= kMaximumSyncErrors;
}

}  // namespace

void StreamDecoder::reset() {
    assembler_.reset();
    transitions_ = 0;
    syncWindow_ = 0;
    codeword_ = 0;
    preambleCountdown_ = 0;
    continuationBits_ = 0;
    codewordBits_ = 0;
    codewordIndex_ = 0;
    syncCount_ = 0;
    batchCount_ = 0;
    previousRawBit_ = false;
    havePreviousRawBit_ = false;
    expectContinuationSync_ = false;
    receivingBatch_ = false;
    inverted_ = false;
}

void StreamDecoder::beginAfterHalfSync(bool inverted) {
    reset();
    inverted_ = inverted;
    expectContinuationSync_ = true;
    continuationBits_ = 16U;
    syncWindow_ = (inverted ? ~kSyncCodeword : kSyncCodeword) >> 16U;
}

void StreamDecoder::startBatch(bool inverted) {
    inverted_ = inverted;
    receivingBatch_ = true;
    expectContinuationSync_ = false;
    preambleCountdown_ = 0;
    transitions_ = 0;
    codeword_ = 0;
    codewordBits_ = 0;
    codewordIndex_ = 0;
    ++syncCount_;
}

bool StreamDecoder::feedBit(bool rawBit, Page& completed) {
    if (!receivingBatch_) {
        const bool transition = havePreviousRawBit_ && rawBit != previousRawBit_;
        transitions_ = (transitions_ << 1U) | (transition ? 1U : 0U);
        previousRawBit_ = rawBit;
        havePreviousRawBit_ = true;
        if (__builtin_popcountll(transitions_) >= kMinimumPreambleTransitions) {
            preambleCountdown_ = kPreambleValidBits;
        } else if (preambleCountdown_ != 0U) {
            --preambleCountdown_;
        }

        syncWindow_ = (syncWindow_ << 1U) | (rawBit ? 1U : 0U);

        if (expectContinuationSync_) {
            // The next batch's sync word must occupy exactly the next 32 bits.
            if (++continuationBits_ < 32U) return false;
            const uint32_t sync = inverted_ ? ~kSyncCodeword : kSyncCodeword;
            if (matchesSync(syncWindow_, sync)) {
                startBatch(inverted_);
                return false;
            }
            expectContinuationSync_ = false;
            return assembler_.finish(completed);
        }

        if (preambleCountdown_ != 0U) {
            if (matchesSync(syncWindow_, kSyncCodeword)) {
                startBatch(false);
            } else if (matchesSync(syncWindow_, ~kSyncCodeword)) {
                startBatch(true);
            }
        }
        return false;
    }

    const bool bit = inverted_ ? !rawBit : rawBit;
    codeword_ = (codeword_ << 1U) | (bit ? 1U : 0U);
    if (++codewordBits_ != 32U) return false;

    const bool pageReady = assembler_.feed(codeword_, codewordIndex_, completed);
    codeword_ = 0;
    codewordBits_ = 0;
    if (++codewordIndex_ == 16U) {
        receivingBatch_ = false;
        expectContinuationSync_ = true;
        continuationBits_ = 0;
        syncWindow_ = 0;
        havePreviousRawBit_ = false;
        ++batchCount_;
    }
    return pageReady;
}

void EdgeBitDecoder::reset() {
    lastTimeUs_ = 0;
    windowQ8_ = 0;
    highQ8_ = 0;
    level_ = false;
    haveEdge_ = false;
}

bool EdgeBitDecoder::advance(uint32_t timestampUs, StreamDecoder& stream, Page& completed) {
    if (!haveEdge_) return false;

    const uint32_t durationUs = timestampUs - lastTimeUs_;
    lastTimeUs_ = timestampUs;
    if (durationUs > kMaximumGapUs) {
        windowQ8_ = 0;
        highQ8_ = 0;
        return false;
    }

    int32_t remaining = static_cast<int32_t>(durationUs << 8U);
    bool pageReady = false;
    while (remaining > 0) {
        int32_t step = periodQ8_ - windowQ8_;
        if (step > remaining) step = remaining;
        windowQ8_ += step;
        if (level_) highQ8_ += step;
        remaining -= step;

        if (windowQ8_ >= periodQ8_) {
            if (stream.feedBit(highQ8_ > windowQ8_ / 2, completed)) pageReady = true;
            windowQ8_ = 0;
            highQ8_ = 0;
        }
    }
    return pageReady;
}

bool EdgeBitDecoder::feedEdge(
    uint32_t timestampUs, bool levelAfterEdge, StreamDecoder& stream, Page& completed
) {
    if (!haveEdge_) {
        lastTimeUs_ = timestampUs;
        level_ = levelAfterEdge;
        haveEdge_ = true;
        return false;
    }

    const bool pageReady = advance(timestampUs, stream, completed);

    // A rising edge should fall on a window boundary. Move the boundary part of
    // the way towards it. A positive error means this window started too early.
    // Falling edges are ignored: if high and low pulses differ in length,
    // following both can settle half a bit out of phase.
    if (levelAfterEdge && !level_) {
        const int32_t error = windowQ8_ < periodQ8_ / 2 ? windowQ8_ : windowQ8_ - periodQ8_;
        int32_t correction = error / 8;
        // Never move back past the start of the current window.
        if (correction > windowQ8_) correction = windowQ8_;
        windowQ8_ -= correction;
        if (highQ8_ > windowQ8_) highQ8_ = windowQ8_;
    }
    level_ = levelAfterEdge;
    return pageReady;
}

}  // namespace pocsag
