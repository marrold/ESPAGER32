#include "message_transfer.h"

#include <ArduinoJson.h>

#include <stdio.h>

#include "clock/time_page.h"
#include "ric_table.h"

namespace config {

namespace {

// Read an optional whole number within a range.
bool readNumber(JsonVariantConst value, long minimum, long maximum, long& number) {
    if (value.isNull()) return true;
    if (!value.is<long>()) return false;
    number = value.as<long>();
    return number >= minimum && number <= maximum;
}

bool readFlag(JsonVariantConst value, bool& flag) {
    if (value.isNull()) return true;
    if (!value.is<bool>()) return false;
    flag = value.as<bool>();
    return true;
}

// The serialiser leaves some control characters as they are, which JSON does not
// allow. Compact output has none outside strings.
std::string escapeControls(const std::string& json) {
    std::string out;
    out.reserve(json.size());
    for (const char c : json) {
        if (static_cast<uint8_t>(c) < ' ') {
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(c));
            out += escaped;
        } else {
            out += c;
        }
    }
    return out;
}

}  // namespace

std::string encodeMessage(const storage::Message& message) {
    JsonDocument document;
    document["ric"] = message.ric;
    document["function"] = message.function;
    if (message.receivedAt == 0U) {
        document["received"] = nullptr;
    } else {
        document["received"] = timepage::isoDateTime(message.receivedAt);
    }
    document["read"] = message.read;
    document["acknowledged"] = message.acknowledged;
    // Measurements that were not recorded are left out.
    if (message.rssiDbm != 0) document["rssi"] = message.rssiDbm;
    if (message.slot != 0U) document["slot"] = message.slot;
    if (message.correctedBits != storage::kUnknownQuality) {
        document["corrected_bits"] = message.correctedBits;
    }
    if (message.lostCodewords != storage::kUnknownQuality) {
        document["lost_codewords"] = message.lostCodewords;
    }
    document["text"] = message.text;
    std::string out;
    serializeJson(document, out);
    return escapeControls(out);
}

bool decodeMessage(const std::string& json, storage::Message& message, std::string& error) {
    JsonDocument document;
    if (deserializeJson(document, json) || !document.is<JsonObject>()) {
        error = "invalid JSON";
        return false;
    }
    storage::Message result;
    result.acknowledged = true;  // Unless stated, do not start alerting.
    long ric = -1;
    long function = -1;
    long rssi = 0;
    long corrected = storage::kUnknownQuality;
    long lost = storage::kUnknownQuality;
    long slot = 0;
    // Rubric news is kept under made-up RICs above the real ones.
    if (!readNumber(document["ric"], 0, kRubricRicBase + kMaxRubric, ric) || ric < 0 ||
        (static_cast<uint32_t>(ric) > kMaxRic && !isRubricRic(static_cast<uint32_t>(ric))) ||
        !readNumber(document["function"], 0, 3, function) || function < 0 ||
        !document["text"].is<const char*>()) {
        error = "each message needs ric, function and text";
        return false;
    }
    if (!readNumber(document["rssi"], -200, 100, rssi) ||
        !readNumber(document["slot"], 0, 255, slot) ||
        !readNumber(document["corrected_bits"], 0, storage::kUnknownQuality, corrected) ||
        !readNumber(document["lost_codewords"], 0, storage::kUnknownQuality, lost) ||
        !readFlag(document["read"], result.read) ||
        !readFlag(document["acknowledged"], result.acknowledged)) {
        error = "invalid message value";
        return false;
    }
    const JsonVariantConst received = document["received"];
    if (!received.isNull() &&
        (!received.is<const char*>() ||
         !timepage::parseIso(received.as<const char*>(), result.receivedAt))) {
        error = "received is YYYY-MM-DDTHH:MM:SS or null";
        return false;
    }
    const JsonString text = document["text"].as<JsonString>();
    if (text.size() > storage::MessageLog::kMaxTextLength) {
        error = "text is too long";
        return false;
    }
    result.text.assign(text.c_str(), text.size());
    result.ric = static_cast<uint32_t>(ric);
    result.function = static_cast<uint8_t>(function);
    result.rssiDbm = static_cast<int16_t>(rssi);
    result.slot = static_cast<uint8_t>(slot);
    result.correctedBits = static_cast<uint16_t>(corrected);
    result.lostCodewords = static_cast<uint16_t>(lost);
    message = result;
    error.clear();
    return true;
}

std::vector<std::string> MessageTransfer::exportAll() const {
    std::vector<std::string> lines;
    for (const storage::Message& message : log_.all()) lines.push_back(encodeMessage(message));
    return lines;
}

void MessageTransfer::discard() {
    std::vector<storage::Message>().swap(staged_);  // Release the memory too.
    importing_ = false;
}

void MessageTransfer::begin() {
    discard();
    importing_ = true;
}

bool MessageTransfer::add(const std::string& json, std::string& error) {
    if (!importing_) {
        error = "use messages begin first";
        return false;
    }
    storage::Message message;
    if (!decodeMessage(json, message, error)) return false;
    if (staged_.size() >= storage::MessageLog::kTotalCapacity) {
        error = "too many messages";
        return false;
    }
    staged_.push_back(message);
    return true;
}

bool MessageTransfer::commit(std::string& error) {
    if (!importing_) {
        error = "use messages begin first";
        return false;
    }
    const bool saved = log_.replaceAll(staged_);
    discard();
    error = saved ? "" : "could not save every message";
    return saved;
}

}  // namespace config
