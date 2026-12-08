#pragma once

#include <string>
#include <vector>

#include "storage/message_log.h"

namespace config {

// Stored messages as JSON, one object each, as used by the serial protocol. An
// import is collected first and replaces the log only when committed.
class MessageTransfer {
public:
    explicit MessageTransfer(storage::MessageLog& log) : log_(log) {}

    // Every stored message, oldest first.
    std::vector<std::string> exportAll() const;
    void begin();
    // Collect one exported message. Needs begin() first.
    bool add(const std::string& json, std::string& error);
    // Replace the stored messages with those collected.
    bool commit(std::string& error);

private:
    void discard();

    storage::MessageLog& log_;
    std::vector<storage::Message> staged_;
    bool importing_ = false;
};

std::string encodeMessage(const storage::Message& message);
bool decodeMessage(const std::string& json, storage::Message& message, std::string& error);

}  // namespace config
