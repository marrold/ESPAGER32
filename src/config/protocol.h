#pragma once

#include <stddef.h>

#include <string>
#include <vector>

#include "message_transfer.h"
#include "pin_lock.h"
#include "settings.h"
#include "storage/event_log.h"

// The line-based serial protocol, described in PROTOCOL.md.
namespace config {

constexpr int kProtocolVersion = 1;
constexpr size_t kMaxLineLength = 8192U;

struct DeviceInfo {
    const char* firmware;
    const char* board;
    bool allRicsBuild;
    const Rubrics* rubrics;  // For names in rubric list; may be null (left out).
};

struct Reply {
    std::vector<std::string> lines;  // Ending with OK or ERR.
    bool changed = false;            // The configuration needs applying and saving.
    bool reboot = false;             // Restart once the reply has been sent.
    bool messagesReplaced = false;   // The stored messages were replaced.
    bool pinChanged = false;         // The PIN or its failure count needs saving.
};

// Run one command against the configuration. Blank lines get no reply. Without
// a transfer, the message commands are unavailable. Without a PIN lock, nothing
// is locked. Without an event log, the log commands are unavailable.
Reply handleCommand(const std::string& line, Config& config, const DeviceInfo& device,
                    MessageTransfer* messages = nullptr, PinLock* pin = nullptr,
                    uint32_t nowMs = 0, storage::EventLog* events = nullptr);

// Collects received characters into lines.
class LineReader {
public:
    enum class Result { Pending, Line, TooLong };
    Result add(char c);
    // The line just completed. Valid until the next add().
    const std::string& line() const { return line_; }

private:
    std::string buffer_;
    std::string line_;
    bool overflowed_ = false;
};

}  // namespace config
