#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace storage {

// Where the event log's text is kept: a file in LittleFS on the pager.
class EventFile {
public:
    virtual ~EventFile() = default;
    virtual std::string read() = 0;
    virtual bool append(const std::string& text) = 0;
    virtual bool write(const std::string& text) = 0;  // Replaces the whole file.
};

// A short log of rare events, one line each: "2026-11-29T22:30:00Z Booted".
// Times are UTC. Kept small to spare the flash: past kMaxBytes the older half
// is dropped in one rewrite.
class EventLog {
public:
    static constexpr size_t kMaxBytes = 16384U;

    explicit EventLog(EventFile& file) : file_(file) {}
    // Returns false if it could not be written.
    bool add(uint32_t utc, const std::string& text);
    std::vector<std::string> lines();
    bool clear();

private:
    EventFile& file_;
};

// Decides when the battery is worth a log line: at 100, 90 ... 10 and 5%,
// going down on battery and up on charge, and when a charger comes or goes.
// Each threshold is logged once per direction, so a reading wavering across
// one is not logged again until the battery has moved on to another.
class BatteryWatch {
public:
    // The first reading. Returns its log text.
    std::string start(uint8_t percent, bool onCharge);
    // A later reading. Returns the text to log, or an empty string.
    std::string update(uint8_t percent, bool onCharge);
    bool started() const { return started_; }

private:
    bool started_ = false;
    bool onCharge_ = false;
    // The last threshold passed, in the current direction.
    uint8_t mark_ = 0;
};

}  // namespace storage
