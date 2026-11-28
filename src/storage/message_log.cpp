#include "message_log.h"

#include <algorithm>

namespace storage {

namespace {

// Version 2 added the reception time before the text length. Version 3 added the
// acknowledged flag; older records count as acknowledged. Version 4 added the
// reception quality.
constexpr size_t kHeaderSizeV1 = 15U;
constexpr size_t kHeaderSizeV2 = 19U;
constexpr size_t kHeaderSize = 23U;
constexpr size_t kChecksumSize = 4U;
constexpr uint8_t kFormatVersion = 4U;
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
    while (messages_.size() > kCapacity) evictOne();
}

bool MessageLog::isDuplicate(uint32_t ric, uint8_t function, const std::string& text,
                             uint32_t nowMs) {
    for (size_t index = 0; index < recent_.size();) {
        if (nowMs - recent_[index].atMs >= kDuplicateWindowMs) {
            recent_.erase(recent_.begin() + index);
        } else {
            ++index;
        }
    }
    for (Seen& seen : recent_) {
        if (seen.ric == ric && seen.function == function && seen.text == text) {
            seen.atMs = nowMs;
            return true;
        }
    }
    if (recent_.size() >= kCapacity) recent_.erase(recent_.begin());
    recent_.push_back(Seen{ric, function, text, nowMs});
    return false;
}

uint32_t MessageLog::add(uint32_t ric, uint8_t function, const std::string& text, uint32_t nowMs,
                         uint32_t receivedAt, uint16_t correctedBits,
                         uint16_t lostCodewords) {
    const std::string stored = text.substr(0, kMaxTextLength);
    if (isDuplicate(ric, function, stored, nowMs)) return 0;
    while (messages_.size() >= kCapacity) evictOne();

    Message message;
    message.id = nextId_++;
    message.ric = ric;
    message.function = function;
    message.receivedAt = receivedAt;
    message.correctedBits = correctedBits;
    message.lostCodewords = lostCodewords;
    message.text = stored;
    messages_.push_back(message);
    persist(message);
    return message.id;
}

void MessageLog::evictOne() {
    if (messages_.empty()) return;
    size_t victim = 0;
    for (size_t index = 0; index < messages_.size(); ++index) {
        if (messages_[index].read) {
            victim = index;
            break;
        }
    }
    store_.remove(messages_[victim].id);
    messages_.erase(messages_.begin() + victim);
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

bool MessageLog::anyUnacknowledged() const {
    for (const Message& message : messages_) {
        if (!message.acknowledged) return true;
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

void MessageLog::markAllRead(uint32_t upToId) {
    for (const uint32_t id : ids(false)) {
        if (id <= upToId) setRead(id, true);
    }
}

void MessageLog::removeAll(bool read, uint32_t upToId) {
    for (const uint32_t id : ids(read)) {
        if (id <= upToId) remove(id);
    }
}

const Message* MessageLog::find(uint32_t id) const {
    for (const Message& message : messages_) {
        if (message.id == id) return &message;
    }
    return nullptr;
}

std::vector<uint32_t> MessageLog::ids(bool read) const {
    std::vector<uint32_t> result;
    for (size_t index = messages_.size(); index > 0; --index) {
        if (messages_[index - 1U].read == read) result.push_back(messages_[index - 1U].id);
    }
    return result;
}

size_t MessageLog::count(bool read) const { return ids(read).size(); }

uint32_t MessageLog::newestId() const { return messages_.empty() ? 0U : messages_.back().id; }

}  // namespace storage
