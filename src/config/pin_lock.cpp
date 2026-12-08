#include "pin_lock.h"

#include <stdio.h>

namespace config {

namespace {

constexpr uint32_t kRound[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
    0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
    0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
    0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
    0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
    0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
    0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
    0xc67178f2};

uint32_t rotate(uint32_t value, int bits) { return (value >> bits) | (value << (32 - bits)); }

// Compare without stopping at the first difference.
bool sameText(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    uint8_t difference = 0;
    for (size_t i = 0; i < a.size(); ++i) difference |= static_cast<uint8_t>(a[i] ^ b[i]);
    return difference == 0;
}

}  // namespace

std::string sha256Hex(const std::string& data) {
    uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                         0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string message = data;
    const uint64_t bits = static_cast<uint64_t>(data.size()) * 8U;
    message += static_cast<char>(0x80);
    while (message.size() % 64U != 56U) message += '\0';
    for (int i = 7; i >= 0; --i) message += static_cast<char>((bits >> (8 * i)) & 0xFFU);

    for (size_t block = 0; block < message.size(); block += 64U) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = 0;
            for (int j = 0; j < 4; ++j) {
                w[i] = (w[i] << 8) | static_cast<uint8_t>(message[block + i * 4 + j]);
            }
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) +
                                ((e & f) ^ (~e & g)) + kRound[i] + w[i];
            const uint32_t t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) +
                                ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }
    char hex[65];
    for (int i = 0; i < 8; ++i) snprintf(hex + i * 8, 9, "%08x", static_cast<unsigned>(state[i]));
    return std::string(hex, 64);
}

bool PinLock::validPin(const std::string& pin) {
    if (pin.size() < 4U || pin.size() > 8U) return false;
    for (const char c : pin) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

void PinLock::load(const std::string& stored, uint8_t failures, uint32_t nowMs) {
    stored_ = stored;
    failures_ = failures;
    unlocked_ = false;
    // A restart must not skip the wait.
    nextAttemptMs_ = nowMs + waitAfter(failures_);
}

uint32_t PinLock::waitAfter(uint8_t failures) const {
    if (failures < kFreeAttempts) return 0;
    const uint8_t doublings = static_cast<uint8_t>(failures - kFreeAttempts);
    if (doublings >= 9U) return kMaxWaitMs;  // 1 s doubled 9 times passes the maximum.
    const uint32_t wait = 1000U << doublings;
    return wait > kMaxWaitMs ? kMaxWaitMs : wait;
}

bool PinLock::unlocked(uint32_t nowMs) const {
    return !isSet() || (unlocked_ && nowMs - lastActivityMs_ < kIdleLockMs);
}

void PinLock::touch(uint32_t nowMs) {
    if (unlocked_ && nowMs - lastActivityMs_ >= kIdleLockMs) unlocked_ = false;
    lastActivityMs_ = nowMs;
}

bool PinLock::matches(const std::string& pin) const {
    const size_t colon = stored_.find(':');
    if (colon == std::string::npos) return false;
    return sameText(sha256Hex(stored_.substr(0, colon) + pin), stored_.substr(colon + 1U));
}

PinLock::Result PinLock::unlock(const std::string& pin, uint32_t nowMs, uint32_t& waitMs) {
    waitMs = 0;
    if (!isSet()) return Result::Ok;
    if (static_cast<int32_t>(nextAttemptMs_ - nowMs) > 0) {
        waitMs = nextAttemptMs_ - nowMs;
        return Result::Wait;
    }
    if (matches(pin)) {
        if (failures_ != 0U) changed_ = true;
        failures_ = 0;
        unlocked_ = true;
        lastActivityMs_ = nowMs;
        return Result::Ok;
    }
    if (failures_ < 255U) ++failures_;
    changed_ = true;
    nextAttemptMs_ = nowMs + waitAfter(failures_);
    return Result::Wrong;
}

bool PinLock::set(const std::string& pin, uint32_t nowMs) {
    if (!validPin(pin)) return false;
    const std::string salt = salt_();
    stored_ = salt + ":" + sha256Hex(salt + pin);
    failures_ = 0;
    unlocked_ = true;
    lastActivityMs_ = nowMs;
    changed_ = true;
    return true;
}

void PinLock::clear() {
    stored_.clear();
    failures_ = 0;
    unlocked_ = false;
    changed_ = true;
}

bool PinLock::takeChanged() {
    const bool result = changed_;
    changed_ = false;
    return result;
}

}  // namespace config
