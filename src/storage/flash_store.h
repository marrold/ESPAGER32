#pragma once

#include <vector>

#include "event_log.h"
#include "message_log.h"

namespace storage {

// One file per message in LittleFS. Each write goes to a temporary file that is
// then renamed over the record, so power loss leaves the old or new version.
class FlashStore : public Store {
public:
    bool begin();
    std::vector<Message> load();
    bool save(const Message& message) override;
    void remove(uint32_t id) override;
    bool ready() const { return ready_; }

private:
    bool ready_ = false;
};

// The event log's file, /events.log. A rewrite goes through a temporary file.
class FlashEventFile : public EventFile {
public:
    std::string read() override;
    bool append(const std::string& text) override;
    bool write(const std::string& text) override;
};

}  // namespace storage
