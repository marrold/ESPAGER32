#include "settings.h"

#include "radio/frequency.h"

#include <ArduinoJson.h>

#include <stdio.h>

#include <algorithm>

namespace config {

const char* const kSettingKeys[] = {"volume",  "ringtone", "led",   "reminder", "brightness",
                                    "timeout", "keylock",  "saver", "showall",  "frequency",
                                    "dedupe",  "mute",
                                    "chargelights", "theme", "owner",
                                    "german",  "baud", "rubrics", "rubricric", "rubricnameric",
                                    "rubricselect", "timezone", "dst", "eventlog"};
const size_t kSettingKeyCount = sizeof(kSettingKeys) / sizeof(kSettingKeys[0]);

namespace {

const char* const kFrequencyError = "frequency is 300-348, 387-464 or 779-928 MHz";
const char* const kSaverNames[ui::kSaverCount] = {"off", "low", "high"};

bool parseNumber(const std::string& text, uint32_t maximum, uint32_t& value) {
    if (text.empty() || text.size() > 9U) return false;
    value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10U + static_cast<uint32_t>(c - '0');
    }
    return value <= maximum;
}

bool parseSwitch(const std::string& text, bool& value) {
    if (equalsIgnoreCase(text, "on")) {
        value = true;
    } else if (equalsIgnoreCase(text, "off")) {
        value = false;
    } else {
        return false;
    }
    return true;
}

// Find a name among count choices.
template <typename Name>
bool choose(const std::string& text, uint8_t count, Name name, uint8_t& index) {
    for (uint8_t i = 0; i < count; ++i) {
        if (equalsIgnoreCase(text, name(i))) {
            index = i;
            return true;
        }
    }
    return false;
}

// Rubric names as {"28": "Ham news", "5": ""}: every known rubric.
void writeRubricNames(const RubricNames& names, JsonObject object) {
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (names.known[rubric]) object[std::to_string(rubric)] = names.name[rubric];
    }
}

// Replaces every name.
bool readRubricNames(JsonVariantConst value, RubricNames& names, std::string& error) {
    error = "rubric_names is {\"<1 to 95>\": \"<up to 16 plain characters>\"}";
    if (!value.is<JsonObjectConst>()) return false;
    RubricNames result;
    for (JsonPairConst pair : value.as<JsonObjectConst>()) {
        const std::string key = pair.key().c_str();
        uint32_t rubric = 0;
        if (!parseNumber(key, kMaxRubric, rubric) || rubric < 1U || key.size() > 2U ||
            !pair.value().is<const char*>()) {
            return false;
        }
        const std::string name = pair.value().as<const char*>();
        if (name.size() > kMaxNameLength) return false;
        for (const char c : name) {
            if (c < ' ' || c > '~') return false;
        }
        result.set(static_cast<uint8_t>(rubric), name);
    }
    names = result;
    error.clear();
    return true;
}

// Rubric choices as {"shown": [3, 31], "hidden": [7]}. Others follow the mode.
void writeRubricChoices(const RubricSelection& selection, JsonObject object) {
    JsonArray shown = object["shown"].to<JsonArray>();
    JsonArray hidden = object["hidden"].to<JsonArray>();
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (selection.choice[rubric] == RubricChoice::Shown) shown.add(rubric);
        if (selection.choice[rubric] == RubricChoice::Hidden) hidden.add(rubric);
    }
}

// Replaces every choice; the mode is a setting.
bool readRubricChoices(JsonVariantConst value, RubricSelection& selection, std::string& error) {
    RubricSelection result;
    result.locked = selection.locked;
    error = "rubric_choices is {\"shown\": [...], \"hidden\": [...]} of rubrics 1 to 95";
    if (!value.is<JsonObjectConst>()) return false;
    for (JsonPairConst pair : value.as<JsonObjectConst>()) {
        const std::string key = pair.key().c_str();
        if ((key != "shown" && key != "hidden") || !pair.value().is<JsonArrayConst>()) {
            return false;
        }
        for (JsonVariantConst item : pair.value().as<JsonArrayConst>()) {
            if (!item.is<uint8_t>() || item.as<uint8_t>() < 1U || item.as<uint8_t>() > kMaxRubric) {
                return false;
            }
            result.choice[item.as<uint8_t>()] =
                key == "shown" ? RubricChoice::Shown : RubricChoice::Hidden;
        }
    }
    selection = result;
    error.clear();
    return true;
}

void writeRics(const RicTable& rics, JsonArray array) {
    for (const Ric& entry : rics.entries()) {
        JsonObject object = array.add<JsonObject>();
        object["ric"] = entry.ric;
        object["type"] = entry.group ? "group" : "personal";
        object["name"] = entry.name;
        object["notify"] = entry.notify;
        object["remind"] = entry.remind;
        object["muted"] = entry.muted;
        object["priority"] = entry.priority;
    }
}

bool readRics(JsonVariantConst value, RicTable& rics, std::string& error) {
    if (!value.is<JsonArrayConst>()) {
        error = "rics must be a list";
        return false;
    }
    RicTable result;
    for (JsonVariantConst item : value.as<JsonArrayConst>()) {
        if (!item["ric"].is<uint32_t>() || !item["type"].is<const char*>() ||
            !item["name"].is<const char*>()) {
            error = "each ric needs ric, type and name";
            return false;
        }
        const std::string type = item["type"].as<const char*>();
        if (type != "personal" && type != "group") {
            error = "type must be personal or group";
            return false;
        }
        Ric entry = makeRic(item["ric"].as<uint32_t>(), type == "group",
                            item["name"].as<const char*>());
        for (const char* key : {"notify", "alert", "remind", "muted", "priority"}) {
            if (!item[key].isNull() && !item[key].is<bool>()) {
                error = "notify, remind, muted and priority must be true or false";
                return false;
            }
        }
        // "alert" is the name used before version 0.5.7, including in saved settings.
        if (!item["alert"].isNull()) entry.notify = item["alert"].as<bool>();
        if (!item["notify"].isNull()) entry.notify = item["notify"].as<bool>();
        if (!item["remind"].isNull()) entry.remind = item["remind"].as<bool>();
        if (!item["muted"].isNull()) entry.muted = item["muted"].as<bool>();
        if (!item["priority"].isNull()) entry.priority = item["priority"].as<bool>();
        if (result.find(entry.ric) != nullptr) {
            error = "duplicate ric";
            return false;
        }
        if (!result.put(entry)) {
            error = result.entries().size() >= kMaxRics ? "too many rics" : "invalid ric or name";
            return false;
        }
    }
    rics = result;
    return true;
}

}  // namespace

bool equalsIgnoreCase(const std::string& left, const std::string& right) {
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) {
        const char a = left[i] >= 'A' && left[i] <= 'Z' ? left[i] + 32 : left[i];
        const char b = right[i] >= 'A' && right[i] <= 'Z' ? right[i] + 32 : right[i];
        if (a != b) return false;
    }
    return true;
}

bool validOwner(const std::string& owner) {
    if (owner.empty()) return true;
    if (owner.size() > kMaxOwnerLength || owner.front() == ' ' || owner.back() == ' ') return false;
    for (const char c : owner) {
        if (c < ' ' || c > '~') return false;
    }
    return true;
}

bool validFrequency(uint32_t hz) { return radio::bandFor(hz) != radio::Band::Invalid; }

bool parseFrequency(const std::string& text, uint32_t& hz) {
    const size_t point = text.find('.');
    const std::string whole = text.substr(0, point);
    std::string fraction = point == std::string::npos ? std::string() : text.substr(point + 1U);
    if (point != std::string::npos && fraction.empty()) return false;
    if (fraction.size() > 6U) return false;
    fraction.resize(6U, '0');
    uint32_t megahertz = 0;
    uint32_t remainder = 0;
    if (!parseNumber(whole, 1000U, megahertz) || !parseNumber(fraction, 999999U, remainder)) {
        return false;
    }
    hz = megahertz * 1000000U + remainder;
    return true;
}

std::string formatFrequency(uint32_t hz) {
    char text[24];
    snprintf(text, sizeof(text), "%lu.%06lu", static_cast<unsigned long>(hz / 1000000U),
             static_cast<unsigned long>(hz % 1000000U));
    std::string result = text;
    const size_t shortest = result.find('.') + 4U;
    while (result.size() > shortest && result.back() == '0') result.pop_back();
    return result;
}

std::string encodeRics(const RicTable& rics) {
    JsonDocument document;
    writeRics(rics, document.to<JsonArray>());
    std::string out;
    serializeJson(document, out);
    return out;
}

bool decodeRics(const std::string& json, RicTable& rics) {
    JsonDocument document;
    std::string error;
    return !deserializeJson(document, json) && readRics(document.as<JsonVariantConst>(), rics, error);
}

bool getSetting(const Config& config, const std::string& key, bool allRicsBuild,
                std::string& value) {
    if (equalsIgnoreCase(key, "volume")) {
        value = std::to_string(config.volume);
    } else if (equalsIgnoreCase(key, "ringtone")) {
        value = audio::ringtone(config.ringtone).name;
    } else if (equalsIgnoreCase(key, "led")) {
        value = ui::kLedColours[config.ledColour].name;
    } else if (equalsIgnoreCase(key, "reminder")) {
        value = ui::kReminders[config.reminder].value;
    } else if (equalsIgnoreCase(key, "brightness")) {
        value = std::to_string(config.brightness);
    } else if (equalsIgnoreCase(key, "timeout")) {
        value = ui::kTimeouts[config.timeout].value;
    } else if (equalsIgnoreCase(key, "keylock")) {
        value = config.keyLock ? "on" : "off";
    } else if (equalsIgnoreCase(key, "saver")) {
        value = kSaverNames[config.saver];
    } else if (equalsIgnoreCase(key, "showall") && allRicsBuild) {
        value = config.showAll ? "on" : "off";
    } else if (equalsIgnoreCase(key, "frequency")) {
        value = formatFrequency(config.frequencyHz);
    } else if (equalsIgnoreCase(key, "dedupe")) {
        value = kDedupe[config.dedupe].value;
    } else if (equalsIgnoreCase(key, "mute")) {
        value = config.mute ? "on" : "off";
    } else if (equalsIgnoreCase(key, "chargelights")) {
        value = config.chargeLights ? "on" : "off";
    } else if (equalsIgnoreCase(key, "german")) {
        value = config.german ? "on" : "off";
    } else if (equalsIgnoreCase(key, "eventlog")) {
        value = config.eventLog ? "on" : "off";
    } else if (equalsIgnoreCase(key, "rubrics")) {
        value = config.rubrics ? "on" : "off";
    } else if (equalsIgnoreCase(key, "rubricric")) {
        value = std::to_string(config.rubricRic);
    } else if (equalsIgnoreCase(key, "rubricnameric")) {
        value = std::to_string(config.rubricNameRic);
    } else if (equalsIgnoreCase(key, "rubricselect")) {
        value = config.rubricSelection.locked ? "locked" : "open";
    } else if (equalsIgnoreCase(key, "timezone")) {
        value = timezone_rules::zoneName(config.timeZone);
    } else if (equalsIgnoreCase(key, "dst")) {
        value = timezone_rules::kDstChoices[config.dst].value;
    } else if (equalsIgnoreCase(key, "baud")) {
        value = std::to_string(config.baud);
    } else if (equalsIgnoreCase(key, "theme")) {
        value = ui::kThemes[config.theme].name;
    } else if (equalsIgnoreCase(key, "owner")) {
        value = config.owner;
    } else {
        return false;
    }
    return true;
}

bool setSetting(Config& config, const std::string& key, const std::string& value,
                bool allRicsBuild, std::string& error) {
    uint32_t number = 0;
    uint8_t index = 0;
    bool enabled = false;
    bool ok = false;
    if (equalsIgnoreCase(key, "volume")) {
        ok = parseNumber(value, ui::kMaxVolume, number);
        if (ok) config.volume = static_cast<uint8_t>(number);
        error = "volume is 0 to 10";
    } else if (equalsIgnoreCase(key, "ringtone")) {
        ok = choose(value, audio::kRingtoneCount,
                    [](uint8_t i) { return audio::ringtone(i).name; }, index);
        if (ok) config.ringtone = index;
        error = "unknown ringtone";
    } else if (equalsIgnoreCase(key, "led")) {
        ok = choose(value, ui::kLedColourCount,
                    [](uint8_t i) { return ui::kLedColours[i].name; }, index);
        if (ok) config.ledColour = index;
        error = "unknown colour";
    } else if (equalsIgnoreCase(key, "reminder")) {
        ok = choose(value, ui::kReminderCount,
                    [](uint8_t i) { return ui::kReminders[i].value; }, index);
        if (ok) config.reminder = index;
        error = "reminder is off, 1m, 5m, 15m, 30m or 1h";
    } else if (equalsIgnoreCase(key, "brightness")) {
        ok = parseNumber(value, ui::kMaxBrightness, number) && number >= 1U;
        if (ok) config.brightness = static_cast<uint8_t>(number);
        error = "brightness is 1 to 8";
    } else if (equalsIgnoreCase(key, "timeout")) {
        ok = choose(value, ui::kTimeoutCount,
                    [](uint8_t i) { return ui::kTimeouts[i].value; }, index);
        if (ok) config.timeout = index;
        error = "timeout is off, 15s, 30s, 1m or 5m";
    } else if (equalsIgnoreCase(key, "keylock")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.keyLock = enabled;
        error = "keylock is on or off";
    } else if (equalsIgnoreCase(key, "saver")) {
        ok = choose(value, ui::kSaverCount, [](uint8_t i) { return kSaverNames[i]; }, index);
        if (ok) config.saver = index;
        error = "saver is off, low or high";
    } else if (equalsIgnoreCase(key, "showall")) {
        if (!allRicsBuild) {
            error = "showall is not supported by this build";
            return false;
        }
        ok = parseSwitch(value, enabled);
        if (ok) config.showAll = enabled;
        error = "showall is on or off";
    } else if (equalsIgnoreCase(key, "frequency")) {
        ok = parseFrequency(value, number) && validFrequency(number);
        if (ok) config.frequencyHz = number;
        error = kFrequencyError;
    } else if (equalsIgnoreCase(key, "dedupe")) {
        ok = choose(value, kDedupeCount, [](uint8_t i) { return kDedupe[i].value; }, index);
        if (ok) config.dedupe = index;
        error = "dedupe is off, 1m, 5m, 15m, 30m or 1h";
    } else if (equalsIgnoreCase(key, "mute")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.mute = enabled;
        error = "mute is on or off";
    } else if (equalsIgnoreCase(key, "chargelights")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.chargeLights = enabled;
        error = "chargelights is on or off";
    } else if (equalsIgnoreCase(key, "baud")) {
        ok = parseNumber(value, 9999U, number) && radio::validBaud(number);
        if (ok) config.baud = number;
        error = "baud is 512, 1200 or 2400";
    } else if (equalsIgnoreCase(key, "german")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.german = enabled;
        error = "german is on or off";
    } else if (equalsIgnoreCase(key, "eventlog")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.eventLog = enabled;
        error = "eventlog is on or off";
    } else if (equalsIgnoreCase(key, "rubrics")) {
        ok = parseSwitch(value, enabled);
        if (ok) config.rubrics = enabled;
        error = "rubrics is on or off";
    } else if (equalsIgnoreCase(key, "rubricric")) {
        ok = parseNumber(value, kMaxRic, number) && number >= kMinRic &&
             number != config.rubricNameRic;
        if (ok) config.rubricRic = number;
        error = "rubricric is a RIC from 1 to 2097151, other than rubricnameric";
    } else if (equalsIgnoreCase(key, "rubricnameric")) {
        ok = parseNumber(value, kMaxRic, number) && number >= kMinRic &&
             number != config.rubricRic;
        if (ok) config.rubricNameRic = number;
        error = "rubricnameric is a RIC from 1 to 2097151, other than rubricric";
    } else if (equalsIgnoreCase(key, "rubricselect")) {
        ok = equalsIgnoreCase(value, "open") || equalsIgnoreCase(value, "locked");
        if (ok) config.rubricSelection.locked = equalsIgnoreCase(value, "locked");
        error = "rubricselect is open or locked";
    } else if (equalsIgnoreCase(key, "timezone")) {
        ok = timezone_rules::findZone(value, index);
        if (ok) config.timeZone = index;
        error = "unknown time zone: the timezones command lists them";
    } else if (equalsIgnoreCase(key, "dst")) {
        ok = timezone_rules::findDst(value, index);
        if (ok) config.dst = index;
        error = "dst is auto, off, +0:30, +1 or +2";
    } else if (equalsIgnoreCase(key, "theme")) {
        ok = choose(value, ui::kThemeCount, [](uint8_t i) { return ui::kThemes[i].name; }, index);
        if (ok) config.theme = index;
        error = "unknown theme";
    } else if (equalsIgnoreCase(key, "owner")) {
        ok = validOwner(value);
        if (ok) config.owner = value;
        error = "owner is up to 24 plain characters";
    } else {
        error = "unknown setting";
    }
    if (ok) error.clear();
    return ok;
}

std::string exportConfig(const Config& config, bool allRicsBuild) {
    JsonDocument document;
    document["version"] = 1;
    JsonObject settings = document["settings"].to<JsonObject>();
    settings["volume"] = config.volume;
    settings["ringtone"] = audio::ringtone(config.ringtone).name;
    settings["led"] = ui::kLedColours[config.ledColour].name;
    settings["reminder"] = ui::kReminders[config.reminder].value;
    settings["brightness"] = config.brightness;
    settings["timeout"] = ui::kTimeouts[config.timeout].value;
    settings["keylock"] = config.keyLock;
    settings["saver"] = kSaverNames[config.saver];
    if (allRicsBuild) settings["showall"] = config.showAll;
    settings["frequency_hz"] = config.frequencyHz;
    settings["dedupe"] = kDedupe[config.dedupe].value;
    settings["mute"] = config.mute;
    settings["chargelights"] = config.chargeLights;
    settings["theme"] = ui::kThemes[config.theme].name;
    settings["german"] = config.german;
    settings["eventlog"] = config.eventLog;
    settings["baud"] = config.baud;
    settings["rubrics"] = config.rubrics;
    settings["rubric_ric"] = config.rubricRic;
    settings["rubric_name_ric"] = config.rubricNameRic;
    settings["rubric_select"] = config.rubricSelection.locked ? "locked" : "open";
    settings["timezone"] = timezone_rules::zoneName(config.timeZone);
    settings["dst"] = timezone_rules::kDstChoices[config.dst].value;
    settings["owner"] = config.owner;
    writeRics(config.rics, document["rics"].to<JsonArray>());
    writeRubricChoices(config.rubricSelection, document["rubric_choices"].to<JsonObject>());
    writeRubricNames(config.rubricNames, document["rubric_names"].to<JsonObject>());
    std::string out;
    serializeJson(document, out);
    return out;
}

bool importConfig(const std::string& json, Config& config, bool allRicsBuild,
                  std::string& error) {
    JsonDocument document;
    if (deserializeJson(document, json) || !document.is<JsonObject>()) {
        error = "invalid JSON";
        return false;
    }
    if (!document["version"].is<int>() || document["version"].as<int>() != 1) {
        error = "unsupported config version";
        return false;
    }
    Config result = config;
    const JsonVariantConst settings = document["settings"];
    if (!settings.isNull()) {
        if (!settings.is<JsonObjectConst>()) {
            error = "settings must be an object";
            return false;
        }
        for (JsonPairConst pair : settings.as<JsonObjectConst>()) {
            // The JSON spells some names with an underscore.
            std::string key = pair.key().c_str();
            if (key.compare(0, 7, "rubric_") == 0) {
                key.erase(std::remove(key.begin(), key.end(), '_'), key.end());
            }
            const JsonVariantConst value = pair.value();
            if (key == "frequency_hz") {
                if (!value.is<uint32_t>() || !validFrequency(value.as<uint32_t>())) {
                    error = kFrequencyError;
                    return false;
                }
                result.frequencyHz = value.as<uint32_t>();
                continue;
            }
            if (key == "owner" && !value.is<const char*>()) {
                error = "owner must be text";
                return false;
            }
            // The other settings take the same values as the set command.
            std::string text;
            if (value.is<bool>()) {
                text = value.as<bool>() ? "on" : "off";
            } else if (value.is<uint32_t>()) {
                text = std::to_string(value.as<uint32_t>());
            } else if (value.is<const char*>()) {
                text = value.as<const char*>();
            }
            // Turning an unsupported feature off asks for nothing.
            if (key == "showall" && !allRicsBuild && text == "off") continue;
            if (!setSetting(result, key, text, allRicsBuild, error)) return false;
        }
    }
    if (!document["rics"].isNull() &&
        !readRics(document["rics"].as<JsonVariantConst>(), result.rics, error)) {
        return false;
    }
    if (!document["rubric_names"].isNull() &&
        !readRubricNames(document["rubric_names"], result.rubricNames, error)) {
        return false;
    }
    if (!document["rubric_choices"].isNull() &&
        !readRubricChoices(document["rubric_choices"], result.rubricSelection, error)) {
        return false;
    }
    config = result;
    error.clear();
    return true;
}

}  // namespace config
