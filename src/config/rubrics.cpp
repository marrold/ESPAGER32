#include "rubrics.h"

#include "ric_table.h"

namespace config {

namespace {

// Undo the +1 on every character. Characters that would decode outside plain
// ASCII become spaces, as the display cannot show them.
std::string unshift(const std::string& text, size_t from) {
    std::string out;
    for (size_t index = from; index < text.size(); ++index) {
        const int c = static_cast<uint8_t>(text[index]) - 1;
        out += (c == '\n' || (c >= ' ' && c <= '~')) ? static_cast<char>(c) : ' ';
    }
    return out;
}

bool rubricNumber(char c, uint8_t& rubric) {
    const int value = static_cast<uint8_t>(c) - 0x1F;
    if (value < 1 || value > kMaxRubric) return false;
    rubric = static_cast<uint8_t>(value);
    return true;
}

std::string plainName(const std::string& name) {
    std::string out;
    for (const char c : name) {
        if (out.size() >= kMaxNameLength) break;
        if (out.empty() && (c < '!' || c > '~')) continue;  // Leading spaces.
        out += (c >= ' ' && c <= '~') ? c : ' ';
    }
    const size_t end = out.find_last_not_of(' ');
    return end == std::string::npos ? std::string() : out.substr(0, end + 1U);
}

}  // namespace

bool RubricSelection::shown(uint8_t rubric) const {
    if (rubric < 1U || rubric > kMaxRubric) return false;
    switch (choice[rubric]) {
        case RubricChoice::Shown:
            return true;
        case RubricChoice::Hidden:
            return false;
        default:
            return false;  // Newly heard rubrics stay hidden until chosen.
    }
}

bool RubricSelection::operator==(const RubricSelection& other) const {
    if (locked != other.locked) return false;
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (choice[rubric] != other.choice[rubric]) return false;
    }
    return true;
}

std::string RubricSelection::encode() const {
    std::string out(1, locked ? 'L' : 'O');
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        out += static_cast<char>('0' + static_cast<uint8_t>(choice[rubric]));
    }
    return out;
}

void RubricSelection::decode(const std::string& saved) {
    *this = RubricSelection();
    if (saved.empty()) return;
    locked = saved[0] == 'L';
    for (size_t index = 1; index < saved.size() && index <= kMaxRubric; ++index) {
        const int value = saved[index] - '0';
        if (value >= 0 && value <= 2) choice[index] = static_cast<RubricChoice>(value);
    }
}

bool isActivationCall(uint32_t ric, uint8_t function, const std::string& text) {
    // DAPNET Core's activation code: each character is an offset plus the RIC's
    // low three bits. The last offset has changed over the years (it seems to
    // carry the expiry), so it is not checked.
    static const uint8_t kOffsets[] = {50, 34, 53, 51, 51, 52, 52};
    if (function != kActivationFunction || text.size() != 8U) return false;
    for (size_t index = 0; index < sizeof(kOffsets); ++index) {
        if (static_cast<uint8_t>(text[index]) != kOffsets[index] + (ric & 7U)) return false;
    }
    return true;
}

bool parseTransmitterIdent(uint32_t ric, uint8_t function, const std::string& text,
                           std::string& name) {
    if (ric != kIdentRic || function != kRubricFunction || text.size() > 32U) return false;
    for (const char c : text) {
        if (c < ' ' || c > '~') return false;
    }
    name = plainName(text);
    return !name.empty();
}

bool Rubrics::toggle(uint8_t rubric) {
    if (selection_.locked || rubric < 1U || rubric > kMaxRubric) return false;
    selection_.choice[rubric] = shown(rubric) ? RubricChoice::Hidden : RubricChoice::Shown;
    return true;
}

bool parseRubricName(const std::string& text, uint8_t& rubric, std::string& name) {
    if (text.size() < 3U || text[0] != '1' || !rubricNumber(text[1], rubric)) return false;
    name = unshift(text, 3U);
    return true;
}

bool parseRubricNews(const std::string& text, uint8_t& rubric, uint8_t& slot,
                     std::string& news) {
    if (text.size() < 2U || !rubricNumber(text[0], rubric)) return false;
    const int number = static_cast<uint8_t>(text[1]) - 0x20;
    if (number < 1 || number > kMaxNewsSlot) return false;
    slot = static_cast<uint8_t>(number);
    news = unshift(text, 2U);
    return true;
}

bool RubricNames::operator==(const RubricNames& other) const {
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (known[rubric] != other.known[rubric] || name[rubric] != other.name[rubric]) {
            return false;
        }
    }
    return true;
}

bool RubricNames::set(uint8_t rubric, const std::string& text) {
    if (rubric < 1U || rubric > kMaxRubric) return false;
    known[rubric] = true;
    const std::string plain = plainName(text);
    if (name[rubric] == plain) return false;
    name[rubric] = plain;
    return true;
}

std::string RubricNames::encode() const {
    std::string out;
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (!known[rubric]) continue;
        out += std::to_string(rubric) + "=" + name[rubric] + "\n";
    }
    return out;
}

void RubricNames::decode(const std::string& saved) {
    *this = RubricNames();
    size_t start = 0;
    while (start < saved.size()) {
        size_t end = saved.find('\n', start);
        if (end == std::string::npos) end = saved.size();
        const std::string line = saved.substr(start, end - start);
        start = end + 1U;
        const size_t equals = line.find('=');
        if (equals == std::string::npos || equals == 0U || equals > 2U) continue;
        int rubric = 0;
        for (size_t index = 0; index < equals; ++index) {
            if (line[index] < '0' || line[index] > '9') rubric = -1000;
            rubric = rubric * 10 + (line[index] - '0');
        }
        if (rubric >= 1 && rubric <= kMaxRubric) {
            set(static_cast<uint8_t>(rubric), line.substr(equals + 1U));
        }
    }
}

bool Rubrics::know(uint8_t rubric) {
    if (rubric < 1U || rubric > kMaxRubric || names_.known[rubric]) return false;
    names_.known[rubric] = true;
    return true;
}

bool Rubrics::known(uint8_t rubric) const {
    return rubric >= 1U && rubric <= kMaxRubric && names_.known[rubric];
}

std::string Rubrics::label(uint8_t rubric) const {
    if (rubric >= 1U && rubric <= kMaxRubric && !names_.name[rubric].empty()) {
        return names_.name[rubric];
    }
    return "Rubric " + std::to_string(rubric);
}

}  // namespace config
