#include "protocol.h"

#include <ArduinoJson.h>

namespace config {

namespace {

// Remove and return the next space-separated word.
std::string takeWord(std::string& rest) {
    const size_t start = rest.find_first_not_of(' ');
    if (start == std::string::npos) {
        rest.clear();
        return std::string();
    }
    const size_t end = rest.find(' ', start);
    const std::string word = rest.substr(start, end == std::string::npos ? end : end - start);
    rest = end == std::string::npos ? std::string() : rest.substr(end);
    return word;
}

std::string trimmed(const std::string& text) {
    const size_t start = text.find_first_not_of(' ');
    if (start == std::string::npos) return std::string();
    return text.substr(start, text.find_last_not_of(' ') - start + 1U);
}

void data(Reply& reply, const std::string& line) { reply.lines.push_back("= " + line); }
void ok(Reply& reply) { reply.lines.push_back("OK"); }
void fail(Reply& reply, const std::string& reason) { reply.lines.push_back("ERR " + reason); }
void changed(Reply& reply) {
    reply.changed = true;
    ok(reply);
}

bool parseRic(const std::string& text, uint32_t& ric) {
    if (text.empty() || text.size() > 7U) return false;
    ric = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        ric = ric * 10U + static_cast<uint32_t>(c - '0');
    }
    return ric >= kMinRic && ric <= kMaxRic;
}

bool validNonce(const std::string& nonce) {
    if (nonce.size() > 32U) return false;
    for (const char c : nonce) {
        const bool allowed = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                             (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        if (!allowed) return false;
    }
    return true;
}

void hello(Reply& reply, std::string rest, const DeviceInfo& device, bool messages,
           const PinLock* pin, bool events) {
    const std::string nonce = takeWord(rest);
    if (!validNonce(nonce) || !trimmed(rest).empty()) {
        fail(reply, "nonce is up to 32 letters, digits, - or _");
        return;
    }
    JsonDocument document;
    document["device"] = "ESPAGER32";
    document["protocol"] = kProtocolVersion;
    document["nonce"] = nonce;
    document["firmware"] = device.firmware;
    document["board"] = device.board;
    JsonArray features = document["features"].to<JsonArray>();
    if (device.allRicsBuild) features.add("all-rics");
    if (messages) features.add("messages");
    if (events) features.add("eventlog");
    if (pin != nullptr) {
        features.add("pin");
        document["pin"] = pin->isSet();
    }
    std::string json;
    serializeJson(document, json);
    data(reply, json);
    ok(reply);
}

void help(Reply& reply) {
    static const char* const kHelp[] = {
        "hello [nonce]",
        "ric list",
        "ric add <ric> personal|group <name>",
        "ric notify <ric> on|off",
        "ric remind <ric> on|off",
        "ric mute <ric> on|off",
        "ric priority <ric> on|off",
        "ric remove <ric>",
        "freq <MHz>",
        "get [setting]",
        "set <setting> <value>",
        "config export",
        "config import <json>",
        "messages export",
        "messages begin",
        "messages add <json>",
        "messages commit",
        "unlock <pin>",
        "lock",
        "pin set <pin>",
        "pin clear",
        "log export",
        "log clear",
        "rubric list",
        "rubric show|hide|default <number>",
        "rubric name <number> [name]",
        "rubric forget <number>",
        "timezones",
        "reboot",
    };
    for (const char* line : kHelp) data(reply, line);
    ok(reply);
}

void ricCommand(Reply& reply, std::string rest, Config& config) {
    const std::string verb = takeWord(rest);
    if (equalsIgnoreCase(verb, "list")) {
        for (const Ric& entry : config.rics.entries()) {
            data(reply, std::to_string(entry.ric) + (entry.group ? " group" : " personal") +
                            " notify=" + (entry.notify ? "on" : "off") +
                            " remind=" + (entry.remind ? "on" : "off") +
                            " muted=" + (entry.muted ? "on" : "off") +
                            " priority=" + (entry.priority ? "on" : "off") + " " + entry.name);
        }
        ok(reply);
        return;
    }
    const bool add = equalsIgnoreCase(verb, "add");
    const bool notify = equalsIgnoreCase(verb, "notify");
    const bool remind = equalsIgnoreCase(verb, "remind");
    const bool mute = equalsIgnoreCase(verb, "mute");
    const bool priority = equalsIgnoreCase(verb, "priority");
    const bool remove = equalsIgnoreCase(verb, "remove");
    if (!add && !notify && !remind && !mute && !priority && !remove) {
        fail(reply, "use ric list, add, notify, remind, mute, priority or remove");
        return;
    }
    uint32_t ric = 0;
    if (!parseRic(takeWord(rest), ric)) {
        fail(reply, "ric is 1 to 2097151");
        return;
    }
    const Ric* existing = config.rics.find(ric);
    if (add) {
        const std::string type = takeWord(rest);
        const bool group = equalsIgnoreCase(type, "group");
        if (!group && !equalsIgnoreCase(type, "personal")) {
            fail(reply, "type is personal or group");
            return;
        }
        const std::string name = trimmed(rest);
        if (!validName(name)) {
            fail(reply, "name is 1 to 16 plain characters");
            return;
        }
        Ric entry = makeRic(ric, group, name);
        // Keep the alert choices unless the type changes.
        if (existing != nullptr && existing->group == group) {
            entry.notify = existing->notify;
            entry.remind = existing->remind;
            entry.muted = existing->muted;
            entry.priority = existing->priority;
        }
        if (config.rics.put(entry)) {
            changed(reply);
        } else {
            fail(reply, "too many rics");
        }
        return;
    }
    if (existing == nullptr) {
        fail(reply, "ric not configured");
        return;
    }
    if (remove) {
        if (!trimmed(rest).empty()) {
            fail(reply, "unexpected text after ric");
            return;
        }
        config.rics.remove(ric);
        changed(reply);
        return;
    }
    const std::string state = trimmed(rest);
    if (!equalsIgnoreCase(state, "on") && !equalsIgnoreCase(state, "off")) {
        fail(reply, "use on or off");
        return;
    }
    Ric entry = *existing;
    bool& flag = notify   ? entry.notify
                 : remind ? entry.remind
                 : mute   ? entry.muted
                          : entry.priority;
    flag = equalsIgnoreCase(state, "on");
    config.rics.put(entry);
    if (entry.remind && !entry.notify && !entry.priority) {
        data(reply, "note: silent rics do not repeat");
    }
    changed(reply);
}

void rubricCommand(Reply& reply, std::string rest, Config& config, const Rubrics* rubrics) {
    const std::string verb = takeWord(rest);
    RubricSelection& selection = config.rubricSelection;
    if (equalsIgnoreCase(verb, "list") && trimmed(rest).empty()) {
        // Those known, and those with a choice made.
        (void)rubrics;
        const RubricNames& names = config.rubricNames;
        for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
            const bool heard = names.known[rubric];
            if (!heard && selection.choice[rubric] == RubricChoice::Default) continue;
            const char* const choice = selection.choice[rubric] == RubricChoice::Shown ? "show"
                                       : selection.choice[rubric] == RubricChoice::Hidden
                                           ? "hide"
                                           : "default";
            std::string line = std::to_string(rubric) +
                               (selection.shown(rubric) ? " shown " : " hidden ") + choice;
            if (heard && !names.name[rubric].empty()) line += " " + names.name[rubric];
            data(reply, line);
        }
        ok(reply);
        return;
    }
    const bool show = equalsIgnoreCase(verb, "show");
    const bool hide = equalsIgnoreCase(verb, "hide");
    const bool name = equalsIgnoreCase(verb, "name");
    const bool forget = equalsIgnoreCase(verb, "forget");
    if (!show && !hide && !name && !forget && !equalsIgnoreCase(verb, "default")) {
        fail(reply, "use rubric list, show, hide, default, name or forget");
        return;
    }
    uint32_t rubric = 0;
    if (!parseRic(takeWord(rest), rubric) || rubric > kMaxRubric ||
        (!name && !trimmed(rest).empty())) {
        fail(reply, "rubric is 1 to 95");
        return;
    }
    if (name) {
        const std::string text = trimmed(rest);
        if (text.size() > kMaxNameLength) {
            fail(reply, "a rubric name is up to 16 characters");
            return;
        }
        config.rubricNames.set(static_cast<uint8_t>(rubric), text);
        changed(reply);
        return;
    }
    if (forget) {
        config.rubricNames.known[rubric] = false;
        config.rubricNames.name[rubric].clear();
        selection.choice[rubric] = RubricChoice::Default;
        changed(reply);
        return;
    }
    selection.choice[rubric] = show   ? RubricChoice::Shown
                               : hide ? RubricChoice::Hidden
                                      : RubricChoice::Default;
    changed(reply);
}

const char* const kLocked = "locked: unlock <pin> first";

void pinCommand(Reply& reply, std::string rest, PinLock& pin, uint32_t nowMs) {
    const std::string verb = takeWord(rest);
    const std::string argument = trimmed(rest);
    if (!pin.unlocked(nowMs)) {
        fail(reply, kLocked);
    } else if (equalsIgnoreCase(verb, "set")) {
        if (pin.set(argument, nowMs)) {
            ok(reply);
        } else {
            fail(reply, "pin is 4 to 8 digits");
        }
    } else if (equalsIgnoreCase(verb, "clear") && argument.empty()) {
        pin.clear();
        ok(reply);
    } else {
        fail(reply, "use pin set <pin> or pin clear");
    }
}

void unlockCommand(Reply& reply, const std::string& argument, PinLock& pin, uint32_t nowMs) {
    uint32_t waitMs = 0;
    switch (pin.unlock(argument, nowMs, waitMs)) {
        case PinLock::Result::Ok:
            ok(reply);
            break;
        case PinLock::Result::Wrong:
            fail(reply, "wrong pin");
            break;
        case PinLock::Result::Wait:
            fail(reply, "wait " + std::to_string((waitMs + 999U) / 1000U) + " s");
            break;
    }
}

void messageCommand(Reply& reply, std::string rest, MessageTransfer& messages) {
    const std::string verb = takeWord(rest);
    const std::string argument = trimmed(rest);
    std::string error;
    if (equalsIgnoreCase(verb, "add")) {
        if (messages.add(argument, error)) {
            ok(reply);
        } else {
            fail(reply, error);
        }
    } else if (equalsIgnoreCase(verb, "export") && argument.empty()) {
        for (const std::string& line : messages.exportAll()) data(reply, line);
        ok(reply);
    } else if (equalsIgnoreCase(verb, "begin") && argument.empty()) {
        messages.begin();
        ok(reply);
    } else if (equalsIgnoreCase(verb, "commit") && argument.empty()) {
        // Even a failed save has replaced the messages in memory.
        const bool saved = messages.commit(error);
        reply.messagesReplaced = saved || error != "use messages begin first";
        if (saved) {
            ok(reply);
        } else {
            fail(reply, error);
        }
    } else {
        fail(reply, "use messages export, begin, add <json> or commit");
    }
}

}  // namespace

Reply handleCommand(const std::string& line, Config& config, const DeviceInfo& device,
                    MessageTransfer* messages, PinLock* pin, uint32_t nowMs,
                    storage::EventLog* events) {
    Reply reply;
    std::string rest = line;
    const std::string command = takeWord(rest);
    if (command.empty()) return reply;
    if (pin != nullptr) pin->touch(nowMs);
    const bool locked = pin != nullptr && !pin->unlocked(nowMs);
    // What the PIN protects: the RIC list, the rubric RICs, names, choices and
    // selection mode, the frequency, the baud rate and the owner.
    const std::string ricsBefore = encodeRics(config.rics);
    const uint32_t frequencyBefore = config.frequencyHz;
    const uint32_t baudBefore = config.baud;
    const uint32_t rubricRicBefore = config.rubricRic;
    const uint32_t rubricNameRicBefore = config.rubricNameRic;
    const RubricSelection selectionBefore = config.rubricSelection;
    const RubricNames namesBefore = config.rubricNames;
    const std::string ownerBefore = config.owner;

    if (equalsIgnoreCase(command, "hello")) {
        hello(reply, rest, device, messages != nullptr, pin, events != nullptr);
    } else if (equalsIgnoreCase(command, "help")) {
        help(reply);
    } else if (equalsIgnoreCase(command, "ric")) {
        ricCommand(reply, rest, config);
    } else if (equalsIgnoreCase(command, "rubric")) {
        rubricCommand(reply, rest, config, device.rubrics);
    } else if (equalsIgnoreCase(command, "freq")) {
        std::string error;
        if (setSetting(config, "frequency", trimmed(rest), device.allRicsBuild, error)) {
            changed(reply);
        } else {
            fail(reply, error);
        }
    } else if (equalsIgnoreCase(command, "timezones") && trimmed(rest).empty()) {
        for (uint8_t i = 0; i < timezone_rules::kZoneCount; ++i) {
            data(reply, std::string(timezone_rules::zoneName(i)) + " " +
                            timezone_rules::offsetLabel(i));
        }
        ok(reply);
    } else if (equalsIgnoreCase(command, "get")) {
        const std::string key = trimmed(rest);
        std::string value;
        if (key.empty()) {
            for (size_t i = 0; i < kSettingKeyCount; ++i) {
                if (getSetting(config, kSettingKeys[i], device.allRicsBuild, value)) {
                    data(reply, std::string(kSettingKeys[i]) + " " + value);
                }
            }
            ok(reply);
        } else if (getSetting(config, key, device.allRicsBuild, value)) {
            data(reply, key + " " + value);
            ok(reply);
        } else {
            fail(reply, "unknown setting");
        }
    } else if (equalsIgnoreCase(command, "set")) {
        const std::string key = takeWord(rest);
        std::string error;
        if (setSetting(config, key, trimmed(rest), device.allRicsBuild, error)) {
            changed(reply);
        } else {
            fail(reply, error);
        }
    } else if (equalsIgnoreCase(command, "config")) {
        const std::string verb = takeWord(rest);
        std::string error;
        if (equalsIgnoreCase(verb, "export") && trimmed(rest).empty()) {
            data(reply, exportConfig(config, device.allRicsBuild));
            ok(reply);
        } else if (equalsIgnoreCase(verb, "import")) {
            if (importConfig(trimmed(rest), config, device.allRicsBuild, error)) {
                changed(reply);
            } else {
                fail(reply, error);
            }
        } else {
            fail(reply, "use config export or config import <json>");
        }
    } else if (equalsIgnoreCase(command, "unlock") && pin != nullptr) {
        unlockCommand(reply, trimmed(rest), *pin, nowMs);
    } else if (equalsIgnoreCase(command, "lock") && pin != nullptr && trimmed(rest).empty()) {
        pin->lock();
        ok(reply);
    } else if (equalsIgnoreCase(command, "pin") && pin != nullptr) {
        pinCommand(reply, rest, *pin, nowMs);
    } else if (equalsIgnoreCase(command, "messages") && messages != nullptr) {
        messageCommand(reply, rest, *messages);
    } else if (equalsIgnoreCase(command, "log") && events != nullptr) {
        const std::string verb = trimmed(rest);
        if (equalsIgnoreCase(verb, "export")) {
            for (const std::string& entry : events->lines()) data(reply, entry);
            ok(reply);
        } else if (equalsIgnoreCase(verb, "clear")) {
            if (events->clear()) {
                ok(reply);
            } else {
                fail(reply, "could not clear the log");
            }
        } else {
            fail(reply, "use log export or clear");
        }
    } else if (equalsIgnoreCase(command, "reboot") && trimmed(rest).empty()) {
        reply.reboot = true;
        ok(reply);
    } else {
        fail(reply, "unknown command, try help");
    }
    if (locked && reply.changed &&
        (config.frequencyHz != frequencyBefore || config.baud != baudBefore ||
         config.rubricRic != rubricRicBefore || config.rubricNameRic != rubricNameRicBefore ||
         config.rubricSelection != selectionBefore || config.rubricNames != namesBefore ||
         config.owner != ownerBefore || encodeRics(config.rics) != ricsBefore)) {
        // Undo it. Nothing has been applied or saved yet.
        config.frequencyHz = frequencyBefore;
        config.baud = baudBefore;
        config.rubricRic = rubricRicBefore;
        config.rubricNameRic = rubricNameRicBefore;
        config.rubricSelection = selectionBefore;
        config.rubricNames = namesBefore;
        config.owner = ownerBefore;
        decodeRics(ricsBefore, config.rics);
        reply.changed = false;
        reply.lines.assign(1, std::string("ERR ") + kLocked);
    }
    if (pin != nullptr && pin->takeChanged()) reply.pinChanged = true;
    return reply;
}

LineReader::Result LineReader::add(char c) {
    if (c == '\r') return Result::Pending;
    if (c == '\n') {
        const bool tooLong = overflowed_;
        line_.swap(buffer_);
        buffer_.clear();
        overflowed_ = false;
        if (tooLong) line_.clear();
        return tooLong ? Result::TooLong : Result::Line;
    }
    if (buffer_.size() >= kMaxLineLength) {
        overflowed_ = true;
    } else {
        buffer_ += c;
    }
    return Result::Pending;
}

}  // namespace config
