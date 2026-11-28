#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "pocsag/page_assembler.h"

namespace storage {

constexpr uint16_t kUnknownQuality = 0xFFFFU;

struct Message {
    uint32_t id = 0;  // Increases with reception order. Zero is never used.
    uint32_t ric = 0;
    uint8_t function = 0;
    bool read = false;
    bool acknowledged = false;  // Stops the repeating alert.
    uint32_t receivedAt = 0;  // Wall-clock seconds, or zero if the clock was unset.
    // Reception quality, or kUnknownQuality for messages stored without it.
    uint16_t correctedBits = 0;
    uint16_t lostCodewords = 0;
    std::string text;
};

// Persistence backend. Implementations must replace records atomically.
class Store {
public:
    virtual ~Store() {}
    virtual bool save(const Message& message) = 0;
    virtual void remove(uint32_t id) = 0;
};

// Checksummed on-flash representation of one message.
std::string encodeRecord(const Message& message);
bool decodeRecord(const std::string& record, Message& message);

// Choose the readable form of a decoded page and strip padding.
std::string messageText(const pocsag::Page& page);

class MessageLog {
public:
    static constexpr size_t kCapacity = 50U;
    static constexpr uint32_t kDuplicateWindowMs = 60000U;
    static constexpr size_t kMaxTextLength = 1024U;

    explicit MessageLog(Store& store) : store_(store) {}

    // Replace the contents with previously saved messages.
    void restore(const std::vector<Message>& saved);

    // Store a new unread message, evicting the oldest read message (or, if none
    // are read, the oldest unread one) when full. Returns its id, or zero if it
    // repeats a recently received message.
    uint32_t add(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs,
                 uint32_t receivedAt = 0, uint16_t correctedBits = 0,
                 uint16_t lostCodewords = 0);

    void setRead(uint32_t id, bool read);  // Marking read also acknowledges.
    void acknowledge(uint32_t id);
    bool anyUnacknowledged() const;
    void remove(uint32_t id);
    // The bulk operations ignore messages newer than upToId.
    void markAllRead(uint32_t upToId);
    void removeAll(bool read, uint32_t upToId);

    const Message* find(uint32_t id) const;
    std::vector<uint32_t> ids(bool read) const;  // Newest first.
    size_t count(bool read) const;
    uint32_t newestId() const;
    uint32_t failedWrites() const { return failedWrites_; }

private:
    struct Seen {
        uint32_t ric;
        uint8_t function;
        std::string text;
        uint32_t atMs;
    };

    bool isDuplicate(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs);
    void persist(const Message& message);
    void evictOne();

    Store& store_;
    std::vector<Message> messages_;  // Oldest first.
    std::vector<Seen> recent_;
    uint32_t nextId_ = 1;
    uint32_t failedWrites_ = 0;
};

}  // namespace storage
