#pragma once

#include <stdint.h>

#include <string>
#include <vector>

namespace config {

// DAPNET rubrics: news channels for Skyper pagers, broadcast to every pager on
// two shared RICs and coded as in DAPNET Core's SkyperProtocol.java. Both are
// alphanumeric (function 3) and add one to every character of their text.
//   Names, RIC 4512:   "1", rubric + 0x1F, '*', name
//   News, RIC 4520:    rubric + 0x1F, news number + 0x20, text
constexpr uint32_t kRubricNameRic = 4512U;
constexpr uint32_t kRubricNewsRic = 4520U;
constexpr uint8_t kRubricFunction = 3U;
constexpr uint8_t kMaxRubric = 95U;     // Rubric numbers are 1 to 95.
constexpr uint8_t kMaxNewsSlot = 95U;   // DAPNET uses 1 to 10.

// News is stored under one made-up RIC per rubric, above every real RIC, so
// each rubric works like a group.
constexpr uint32_t kRubricRicBase = 0x200000U;
inline bool isRubricRic(uint32_t ric) {
    return ric > kRubricRicBase && ric <= kRubricRicBase + kMaxRubric;
}
inline uint32_t rubricRic(uint8_t rubric) { return kRubricRicBase + rubric; }
inline uint8_t rubricOf(uint32_t ric) { return static_cast<uint8_t>(ric - kRubricRicBase); }

// Which rubrics are shown. Rubrics are hidden until chosen. While open, the
// owner chooses on the pager; while locked, only over serial with the PIN.
enum class RubricChoice : uint8_t { Default, Shown, Hidden };
struct RubricSelection {
    bool locked = false;  // Only the serial protocol, with the PIN, may change it.
    RubricChoice choice[kMaxRubric + 1] = {};

    bool shown(uint8_t rubric) const;
    bool operator==(const RubricSelection& other) const;
    bool operator!=(const RubricSelection& other) const { return !(*this == other); }
    // One byte per rubric, for saving.
    std::string encode() const;
    void decode(const std::string& saved);
};

// DAPNET's Skyper activation call: function 2 to the pager's own RIC, 8
// characters derived from the RIC. ESPAGER32 shows every rubric anyway, so it is
// only recognised, to keep it out of the inbox.
constexpr uint8_t kActivationFunction = 2U;
bool isActivationCall(uint32_t ric, uint8_t function, const std::string& text);

// DAPNET transmitters page their own name (callsign), such as "db0abc", to RIC
// 8 every 10 minutes as plain alphanumeric text. Returns false if this page is
// not one: anything but a short line of plain text. Names are cut to 16.
constexpr uint32_t kIdentRic = 8U;
bool parseTransmitterIdent(uint32_t ric, uint8_t function, const std::string& text,
                           std::string& name);

// Each returns false if the text is not in that form.
bool parseRubricName(const std::string& text, uint8_t& rubric, std::string& name);
bool parseRubricNews(const std::string& text, uint8_t& rubric, uint8_t& slot,
                     std::string& news);

// The rubrics known, heard or added by hand, and their names.
struct RubricNames {
    bool known[kMaxRubric + 1] = {};
    // Empty if not yet named. On the heap: configs are copied on the stack.
    std::vector<std::string> name = std::vector<std::string>(kMaxRubric + 1);

    bool operator==(const RubricNames& other) const;
    bool operator!=(const RubricNames& other) const { return !(*this == other); }
    // Returns true if the name changed. Names are cut to 16 plain characters,
    // and marks the rubric known.
    bool set(uint8_t rubric, const std::string& name);
    // For saving: "<number>=<name>" lines, one per known rubric.
    std::string encode() const;
    void decode(const std::string& saved);
};

class Rubrics {
public:
    bool enabled() const { return enabled_; }
    void setEnabled(bool enabled) { enabled_ = enabled; }
    // The RICs news and names arrive on: 4520 and 4512 unless changed.
    uint32_t newsRic() const { return newsRic_; }
    void setNewsRic(uint32_t ric) { newsRic_ = ric; }
    uint32_t nameRic() const { return nameRic_; }
    void setNameRic(uint32_t ric) { nameRic_ = ric; }
    const RubricNames& names() const { return names_; }
    void setNames(const RubricNames& names) { names_ = names; }
    const RubricSelection& selection() const { return selection_; }
    void setSelection(const RubricSelection& selection) { selection_ = selection; }
    bool shown(uint8_t rubric) const { return selection_.shown(rubric); }
    // Show or hide one from the pager. Returns false while the choice is locked.
    bool toggle(uint8_t rubric);
    // Returns true if the name changed. Names are cut to 16 plain characters.
    bool setName(uint8_t rubric, const std::string& name) { return names_.set(rubric, name); }
    // Returns true if the rubric was not known before.
    bool know(uint8_t rubric);
    bool known(uint8_t rubric) const;
    // The name, or "Rubric 7".
    std::string label(uint8_t rubric) const;
    std::string encodeNames() const { return names_.encode(); }
    void decodeNames(const std::string& saved) { names_.decode(saved); }

private:
    bool enabled_ = false;
    uint32_t newsRic_ = kRubricNewsRic;
    uint32_t nameRic_ = kRubricNameRic;
    RubricSelection selection_;
    RubricNames names_;
};

}  // namespace config
