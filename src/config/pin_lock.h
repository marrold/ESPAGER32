#pragma once

#include <stdint.h>

#include <functional>
#include <string>

namespace config {

// An optional PIN that must be given over serial before the RICs, rubric news
// RIC and choice mode, frequency, baud rate or owner can be changed. Only a salted SHA-256 hash is kept. Wrong guesses make the
// next attempt wait longer, and the count survives a restart.
class PinLock {
public:
    static constexpr uint32_t kIdleLockMs = 5U * 60U * 1000U;
    static constexpr uint32_t kMaxWaitMs = 5U * 60U * 1000U;
    static constexpr uint8_t kFreeAttempts = 3U;

    // Supplies a fresh random salt as hex, for setting a PIN.
    explicit PinLock(std::function<std::string()> salt) : salt_(salt) {}

    // Restore what stored() and failures() returned. An unreadable hash is
    // kept, so that the lock cannot be removed by damaging it.
    void load(const std::string& stored, uint8_t failures, uint32_t nowMs);
    std::string stored() const { return stored_; }
    uint8_t failures() const { return failures_; }

    bool isSet() const { return !stored_.empty(); }
    // True if there is no PIN, or it was given recently.
    bool unlocked(uint32_t nowMs) const;
    // Note activity, which keeps an unlocked session open.
    void touch(uint32_t nowMs);
    void lock() { unlocked_ = false; }

    enum class Result { Ok, Wrong, Wait };
    // On Wait, waitMs says how long until the next attempt is allowed.
    Result unlock(const std::string& pin, uint32_t nowMs, uint32_t& waitMs);
    // Both need unlocked() first. Setting leaves the session unlocked.
    bool set(const std::string& pin, uint32_t nowMs);
    void clear();
    // True once after anything that needs saving has changed.
    bool takeChanged();

    static bool validPin(const std::string& pin);

private:
    uint32_t waitAfter(uint8_t failures) const;
    bool matches(const std::string& pin) const;

    std::function<std::string()> salt_;
    std::string stored_;  // "<salt hex>:<hash hex>", or empty for no PIN.
    uint8_t failures_ = 0;
    uint32_t nextAttemptMs_ = 0;
    uint32_t lastActivityMs_ = 0;
    bool unlocked_ = false;
    bool changed_ = false;
};

// The SHA-256 digest of the data, as lowercase hex.
std::string sha256Hex(const std::string& data);

}  // namespace config
