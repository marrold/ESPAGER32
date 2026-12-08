#include "message_log.h"

#include <algorithm>

namespace storage {

namespace {

// Version 2 added the reception time before the text length. Version 3 added the
// acknowledged flag; older records count as acknowledged. Version 4 added the
// reception quality. Version 5 added the signal
// strength and two reserved bytes, the first of which now holds the slot (zero in
// older version 5 records).
constexpr size_t kHeaderSizeV1 = 15U;
constexpr size_t kHeaderSizeV2 = 19U;
constexpr size_t kHeaderSizeV4 = 23U;
constexpr size_t kHeaderSize = 27U;
constexpr size_t kChecksumSize = 4U;
constexpr uint8_t kFormatVersion = 5U;
constexpr uint8_t kReadFlag = 1U;
constexpr uint8_t kAcknowledgedFlag = 2U;

uint32_t crc32(const std::string& data, size_t length) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t index = 0; index < length; ++index) {
        crc ^= static_cast<uint8_t>(data[index]);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB88320U : 0U);
        }
    }
    return ~crc;
}

void put(std::string& out, uint32_t value, size_t bytes) {
    for (size_t index = 0; index < bytes; ++index) {
        out += static_cast<char>((value >> (8U * index)) & 0xFFU);
    }
}

uint32_t get(const std::string& in, size_t offset, size_t bytes) {
    uint32_t value = 0;
    for (size_t index = 0; index < bytes; ++index) {
        value |= static_cast<uint32_t>(static_cast<uint8_t>(in[offset + index])) << (8U * index);
    }
    return value;
}

std::string trimmed(const std::string& text) {
    const size_t end = text.find_last_not_of(" \n");
    return end == std::string::npos ? std::string() : text.substr(0, end + 1U);
}

bool byId(const Message& left, const Message& right) { return left.id < right.id; }

}  // namespace

std::string encodeRecord(const Message& message) {
    std::string out = "PM";
    put(out, kFormatVersion, 1);
    put(out, message.function, 1);
    put(out, (message.read ? kReadFlag : 0U) |
                 (message.acknowledged ? kAcknowledgedFlag : 0U),
        1);
    put(out, message.id, 4);
    put(out, message.ric, 4);
    put(out, message.receivedAt, 4);
    put(out, message.correctedBits, 2);
    put(out, message.lostCodewords, 2);
    put(out, static_cast<uint16_t>(message.rssiDbm), 2);
    put(out, message.slot, 1);
    put(out, 0U, 1);  // Reserved.
    put(out, static_cast<uint32_t>(message.text.size()), 2);
    out += message.text;
    put(out, crc32(out, out.size()), 4);
    return out;
}

bool decodeRecord(const std::string& record, Message& message) {
    if (record.size() < kHeaderSizeV1 + kChecksumSize || record.compare(0, 2, "PM") != 0) {
        return false;
    }
    const uint8_t version = static_cast<uint8_t>(record[2]);
    if (version < 1U || version > kFormatVersion) return false;
    const size_t header = version == 1U  ? kHeaderSizeV1
                          : version < 4U ? kHeaderSizeV2
                          : version < 5U ? kHeaderSizeV4
                                         : kHeaderSize;
    if (record.size() < header + kChecksumSize) return false;
    const size_t textLength = get(record, header - 2U, 2);
    if (record.size() != header + textLength + kChecksumSize) return false;
    if (get(record, header + textLength, 4) != crc32(record, header + textLength)) return false;
    message.function = static_cast<uint8_t>(get(record, 3, 1));
    const uint32_t flags = get(record, 4, 1);
    message.read = (flags & kReadFlag) != 0U;
    message.acknowledged = version < 3U || (flags & kAcknowledgedFlag) != 0U;
    message.id = get(record, 5, 4);
    message.ric = get(record, 9, 4);
    message.receivedAt = version == 1U ? 0U : get(record, 13, 4);
    message.correctedBits =
        version < 4U ? kUnknownQuality : static_cast<uint16_t>(get(record, 17, 2));
    message.lostCodewords =
        version < 4U ? kUnknownQuality : static_cast<uint16_t>(get(record, 19, 2));
    message.rssiDbm = version < 5U ? 0 : static_cast<int16_t>(get(record, 21, 2));
    message.slot = version < 5U ? 0U : static_cast<uint8_t>(get(record, 23, 1));
    message.text = record.substr(header, textLength);
    return message.id != 0U;
}

std::string messageText(const pocsag::Page& page) {
    // Function 0 conventionally carries numeric pages; others carry text.
    const std::string numeric = trimmed(page.numeric);
    const std::string alpha = trimmed(page.alphanumeric);
    if (page.function == 0U || alpha.empty()) return numeric;
    return alpha;
}

void MessageLog::restore(const std::vector<Message>& saved) {
    messages_ = saved;
    std::sort(messages_.begin(), messages_.end(), byId);
    nextId_ = messages_.empty() ? 1U : messages_.back().id + 1U;
    trimTotal(kTotalCapacity);
}

bool MessageLog::replaceAll(const std::vector<Message>& messages) {
    const uint32_t failed = failedWrites_;
    for (const Message& message : messages_) store_.remove(message.id);
    messages_ = messages;
    // New ids, so that nothing still showing an old message picks up another.
    for (Message& message : messages_) message.id = nextId_++;
    recent_.clear();
    trimTotal(kTotalCapacity);
    for (const Message& message : messages_) persist(message);
    return failedWrites_ == failed;
}

bool MessageLog::isDuplicate(uint32_t ric, uint8_t function, const std::string& text,
                             uint32_t nowMs, uint32_t receivedAt) {
    for (size_t index = 0; index < recent_.size();) {
        if (nowMs - recent_[index].atMs >= duplicateWindowMs_) {
            recent_.erase(recent_.begin() + index);
        } else {
            ++index;
        }
    }
    if (duplicateWindowMs_ == 0U) return false;
    for (Seen& seen : recent_) {
        if (seen.ric == ric && seen.function == function && seen.text == text) {
            seen.atMs = nowMs;  // Each repeat restarts the window.
            return true;
        }
    }
    if (storedRecently(ric, function, text, receivedAt)) {
        remember(ric, function, text, nowMs);
        return true;
    }
    remember(ric, function, text, nowMs);
    return false;
}

void MessageLog::remember(uint32_t ric, uint8_t function, const std::string& text,
                          uint32_t nowMs) {
    if (recent_.size() >= kRecentCapacity) {
        // Forget whichever has gone longest without being heard.
        size_t oldest = 0;
        for (size_t index = 1; index < recent_.size(); ++index) {
            if (nowMs - recent_[index].atMs > nowMs - recent_[oldest].atMs) oldest = index;
        }
        recent_.erase(recent_.begin() + oldest);
    }
    recent_.push_back(Seen{ric, function, text, nowMs});
}

bool MessageLog::storedRecently(uint32_t ric, uint8_t function, const std::string& text,
                                uint32_t receivedAt) const {
    // Ages are unknown without the clock, so then nothing counts as recent.
    if (receivedAt == 0U) return false;
    for (const Message& message : messages_) {
        if (message.receivedAt == 0U || message.ric != ric || message.function != function ||
            message.text != text) {
            continue;
        }
        // Either way round, as a time page can move the clock backwards.
        const uint32_t age = receivedAt >= message.receivedAt ? receivedAt - message.receivedAt
                                                              : message.receivedAt - receivedAt;
        if (age < duplicateWindowMs_ / 1000U) return true;
    }
    return false;
}

uint32_t MessageLog::add(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs,
                         uint32_t receivedAt, uint16_t correctedBits, uint16_t lostCodewords,
                         int16_t rssiDbm, uint8_t slot) {
    const std::string stored = text.substr(0, kMaxTextLength);
    if (slot != 0U) {
        for (const Message& existing : messages_) {
            if (existing.ric != ric || existing.slot != slot) continue;
            if (existing.text == stored) return 0;
            remove(existing.id);
            break;
        }
    } else if (isDuplicate(ric, function, stored, nowMs, receivedAt)) {
        return 0;
    }
    makeRoom(ric);

    Message message;
    message.id = nextId_++;
    message.ric = ric;
    message.function = function;
    message.receivedAt = receivedAt;
    message.correctedBits = correctedBits;
    message.lostCodewords = lostCodewords;
    message.rssiDbm = rssiDbm;
    message.slot = slot;
    message.text = stored;
    // Nothing to stop later if it never repeats.
    message.acknowledged = policy_ != nullptr && !policy_->reminds(ric);
    messages_.push_back(message);
    persist(message);
    return message.id;
}

Kind MessageLog::kindOf(uint32_t ric) const {
    return policy_ == nullptr ? Kind::Personal : policy_->kind(ric);
}

bool MessageLog::sameCategory(uint32_t left, uint32_t right) const {
    const Kind kind = kindOf(left);
    return kind == kindOf(right) && (kind != Kind::Group || left == right);
}

template <typename Match>
bool MessageLog::evict(Match match) {
    size_t victim = messages_.size();
    for (size_t index = 0; index < messages_.size(); ++index) {
        if (!match(messages_[index])) continue;
        if (messages_[index].read) {
            victim = index;
            break;
        }
        if (victim == messages_.size()) victim = index;
    }
    if (victim == messages_.size()) return false;
    store_.remove(messages_[victim].id);
    messages_.erase(messages_.begin() + victim);
    return true;
}

void MessageLog::makeRoom(uint32_t ric) {
    const size_t limit = kindOf(ric) == Kind::Group ? kGroupCapacity : kCapacity;
    const auto matches = [this, ric](const Message& message) {
        return sameCategory(message.ric, ric);
    };
    while (static_cast<size_t>(std::count_if(messages_.begin(), messages_.end(), matches)) >=
           limit) {
        evict(matches);
    }
    trimTotal(kTotalCapacity - 1U);
}

void MessageLog::trimTotal(size_t limit) {
    while (messages_.size() > limit) {
        uint32_t largest = 0;
        size_t most = 0;
        for (const Message& candidate : messages_) {
            if (kindOf(candidate.ric) != Kind::Group) continue;
            const uint32_t ric = candidate.ric;
            const size_t held = static_cast<size_t>(
                std::count_if(messages_.begin(), messages_.end(),
                              [ric](const Message& message) { return message.ric == ric; }));
            if (held > most) {
                most = held;
                largest = ric;
            }
        }
        if (most > 0U) {
            evict([largest](const Message& message) { return message.ric == largest; });
        } else {
            evict([](const Message&) { return true; });
        }
    }
}

void MessageLog::persist(const Message& message) {
    if (!store_.save(message)) ++failedWrites_;
}

void MessageLog::setRead(uint32_t id, bool read) {
    for (Message& message : messages_) {
        if (message.id == id && message.read != read) {
            message.read = read;
            message.acknowledged = message.acknowledged || read;
            persist(message);
        }
    }
}

void MessageLog::acknowledge(uint32_t id) {
    for (Message& message : messages_) {
        if (message.id == id && !message.acknowledged) {
            message.acknowledged = true;
            persist(message);
        }
    }
}

bool MessageLog::repeating(const Message& message) const {
    return !message.acknowledged && (policy_ == nullptr || policy_->reminds(message.ric));
}

bool MessageLog::anyUnacknowledged() const {
    for (const Message& message : messages_) {
        if (repeating(message)) return true;
    }
    return false;
}

void MessageLog::remove(uint32_t id) {
    for (size_t index = 0; index < messages_.size(); ++index) {
        if (messages_[index].id == id) {
            store_.remove(id);
            messages_.erase(messages_.begin() + index);
            return;
        }
    }
}

bool MessageLog::belongs(const Message& message, const Scope& scope) const {
    if (scope.group) return message.ric == scope.ric && kindOf(message.ric) == Kind::Group;
    return kindOf(message.ric) != Kind::Group;
}

void MessageLog::markAllRead(const Scope& scope, uint32_t upToId) {
    Scope all = scope;
    all.unreadOnly = true;
    for (const uint32_t id : ids(all)) {
        if (id <= upToId) setRead(id, true);
    }
}

void MessageLog::removeAll(const Scope& scope, bool readOnly, uint32_t upToId) {
    Scope all = scope;
    all.unreadOnly = false;
    for (const uint32_t id : ids(all)) {
        if (id <= upToId && (!readOnly || find(id)->read)) remove(id);
    }
}

const Message* MessageLog::find(uint32_t id) const {
    for (const Message& message : messages_) {
        if (message.id == id) return &message;
    }
    return nullptr;
}

std::vector<uint32_t> MessageLog::ids(const Scope& scope) const {
    std::vector<uint32_t> result;
    for (size_t index = messages_.size(); index > 0; --index) {
        const Message& message = messages_[index - 1U];
        if (belongs(message, scope) && !(scope.unreadOnly && message.read)) {
            result.push_back(message.id);
        }
    }
    return result;
}

size_t MessageLog::unread(const Scope& scope) const {
    Scope unreadScope = scope;
    unreadScope.unreadOnly = true;
    return ids(unreadScope).size();
}

size_t MessageLog::count(bool read) const {
    return static_cast<size_t>(
        std::count_if(messages_.begin(), messages_.end(),
                      [read](const Message& message) { return message.read == read; }));
}

uint32_t MessageLog::newestId() const { return messages_.empty() ? 0U : messages_.back().id; }

}  // namespace storage
