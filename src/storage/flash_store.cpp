#include "flash_store.h"

#include <Arduino.h>
#include <LittleFS.h>

namespace storage {

namespace {

constexpr const char* kDirectory = "/msg";

String pathFor(uint32_t id, const char* extension) {
    char path[32];
    snprintf(path, sizeof(path), "%s/%08lx.%s", kDirectory, static_cast<unsigned long>(id),
             extension);
    return String(path);
}

}  // namespace

bool FlashStore::begin() {
    // A blank partition is formatted on first use.
    ready_ = LittleFS.begin(true);
    if (ready_ && !LittleFS.exists(kDirectory)) ready_ = LittleFS.mkdir(kDirectory);
    return ready_;
}

std::vector<Message> FlashStore::load() {
    std::vector<Message> messages;
    if (!ready_) return messages;

    // Collect names first: files must not be removed while listing.
    std::vector<String> names;
    File directory = LittleFS.open(kDirectory);
    for (File file = directory.openNextFile(); file; file = directory.openNextFile()) {
        names.push_back(String(kDirectory) + "/" + file.name());
    }
    directory.close();

    for (const String& name : names) {
        if (name.endsWith(".tmp")) {  // An interrupted write.
            LittleFS.remove(name);
            continue;
        }
        File file = LittleFS.open(name, "r");
        if (!file) continue;
        std::string record(file.size(), '\0');
        const size_t read = record.empty()
                                ? 0
                                : file.read(reinterpret_cast<uint8_t*>(&record[0]), record.size());
        file.close();
        Message message;
        if (read == record.size() && decodeRecord(record, message)) {
            messages.push_back(message);
        } else {
            Serial.printf("Ignoring damaged message record %s\n", name.c_str());
        }
    }
    return messages;
}

bool FlashStore::save(const Message& message) {
    if (!ready_) return false;
    const std::string record = encodeRecord(message);
    const String temporary = pathFor(message.id, "tmp");
    File file = LittleFS.open(temporary, "w");
    if (!file) return false;
    const size_t written =
        file.write(reinterpret_cast<const uint8_t*>(record.data()), record.size());
    file.close();
    if (written != record.size() || !LittleFS.rename(temporary, pathFor(message.id, "rec"))) {
        LittleFS.remove(temporary);
        return false;
    }
    return true;
}

void FlashStore::remove(uint32_t id) {
    if (ready_) LittleFS.remove(pathFor(id, "rec"));
}

namespace {
constexpr const char* kEventPath = "/events.log";
constexpr const char* kEventTemporary = "/events.tmp";

bool writeFile(const char* path, const char* mode, const std::string& text) {
    File file = LittleFS.open(path, mode);
    if (!file) return false;
    const size_t written = text.empty()
                               ? 0
                               : file.write(reinterpret_cast<const uint8_t*>(text.data()),
                                            text.size());
    file.close();
    return written == text.size();
}
}  // namespace

std::string FlashEventFile::read() {
    if (!LittleFS.exists(kEventPath)) return std::string();
    File file = LittleFS.open(kEventPath, "r");
    if (!file) return std::string();
    std::string text(file.size(), '\0');
    const size_t read =
        text.empty() ? 0 : file.read(reinterpret_cast<uint8_t*>(&text[0]), text.size());
    file.close();
    text.resize(read);
    return text;
}

bool FlashEventFile::append(const std::string& text) { return writeFile(kEventPath, "a", text); }

bool FlashEventFile::write(const std::string& text) {
    if (!writeFile(kEventTemporary, "w", text)) {
        LittleFS.remove(kEventTemporary);
        return false;
    }
    return LittleFS.rename(kEventTemporary, kEventPath);
}

}  // namespace storage
