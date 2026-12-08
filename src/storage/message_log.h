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
    int16_t rssiDbm = 0;  // Signal strength, or zero if not measured.
    // A numbered place that a newer message replaces, such as a rubric's news
    // number, or zero.
    uint8_t slot = 0;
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

// How a RIC is configured, which decides where its messages appear and how many
// are kept.
enum class Kind : uint8_t { Personal, Group, Unlisted };

class Policy {
public:
    virtual ~Policy() {}
    virtual Kind kind(uint32_t ric) const = 0;
    // Whether an unacknowledged message to this RIC repeats the alert.
    virtual bool reminds(uint32_t ric) const = 0;
};

// The messages shown together: one group's, or the inbox of everything else.
struct Scope {
    bool group = false;
    uint32_t ric = 0;  // The group's RIC.
    bool unreadOnly = false;
};

class MessageLog {
public:
    // Personal and unlisted messages each have this limit.
    static constexpr size_t kCapacity = 50U;
    static constexpr size_t kGroupCapacity = 20U;
    // A limit across all of them. Only groups are trimmed to meet it.
    static constexpr size_t kTotalCapacity = 250U;
    static constexpr uint32_t kDefaultDuplicateWindowMs = 1800000U;
    static constexpr size_t kRecentCapacity = 100U;
    static constexpr size_t kMaxTextLength = 1024U;

    explicit MessageLog(Store& store) : store_(store) {}

    // Without a policy every message is personal and repeats. The policy must
    // outlive the log.
    void setPolicy(const Policy* policy) { policy_ = policy; }

    // How long a repeat of a page is ignored. Zero keeps every page.
    void setDuplicateWindow(uint32_t ms) { duplicateWindowMs_ = ms; }

    // Replace the contents with previously saved messages.
    void restore(const std::vector<Message>& saved);

    // Store a new unread message. When its category is full, the oldest read
    // message in it is evicted (or, if none are read, the oldest unread one).
    // Returns its id, or zero if it repeats a stored message received within the
    // duplicate window, or a page heard that recently since starting up.
    // With a slot, the message replaces the one in the same RIC and slot instead,
    // and is a duplicate only if that one has the same text.
    uint32_t add(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs,
                 uint32_t receivedAt = 0, uint16_t correctedBits = 0,
                 uint16_t lostCodewords = 0, int16_t rssiDbm = 0, uint8_t slot = 0);

    // Replace every stored message with these, given oldest first, and save
    // them under new ids. Returns false if any could not be saved.
    bool replaceAll(const std::vector<Message>& messages);

    void setRead(uint32_t id, bool read);  // Marking read also acknowledges.
    void acknowledge(uint32_t id);
    // Whether this message is still repeating its alert.
    bool repeating(const Message& message) const;
    bool anyUnacknowledged() const;
    void remove(uint32_t id);
    // The bulk operations ignore messages newer than upToId.
    // They cover the whole scope, whether or not it shows only unread messages.
    void markAllRead(const Scope& scope, uint32_t upToId);
    void removeAll(const Scope& scope, bool readOnly, uint32_t upToId);

    const std::vector<Message>& all() const { return messages_; }  // Oldest first.
    const Message* find(uint32_t id) const;
    std::vector<uint32_t> ids(const Scope& scope) const;  // Newest first.
    size_t unread(const Scope& scope) const;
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

    bool isDuplicate(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs,
                     uint32_t receivedAt);
    void remember(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs);
    bool storedRecently(uint32_t ric, uint8_t function, const std::string& text,
                        uint32_t receivedAt) const;
    void persist(const Message& message);
    Kind kindOf(uint32_t ric) const;
    bool belongs(const Message& message, const Scope& scope) const;
    // Whether two RICs share one storage limit.
    bool sameCategory(uint32_t left, uint32_t right) const;
    // Make room for one more message to this RIC.
    void makeRoom(uint32_t ric);
    // Evict one of the messages for which match is true.
    template <typename Match>
    bool evict(Match match);
    // Evict from whichever group holds the most messages.
    void trimTotal(size_t limit);

    Store& store_;
    const Policy* policy_ = nullptr;
    std::vector<Message> messages_;  // Oldest first.
    std::vector<Seen> recent_;
    uint32_t nextId_ = 1;
    uint32_t failedWrites_ = 0;
    uint32_t duplicateWindowMs_ = kDefaultDuplicateWindowMs;
};

}  // namespace storage
