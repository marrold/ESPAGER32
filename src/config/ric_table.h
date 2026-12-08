#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "rubrics.h"
#include "storage/message_log.h"

namespace config {

constexpr size_t kMaxRics = 32U;
constexpr size_t kMaxNameLength = 16U;
constexpr uint32_t kMinRic = 1U;
constexpr uint32_t kMaxRic = 2097151U;  // 21 bits.

struct Ric {
    uint32_t ric = 0;
    bool group = false;
    bool notify = true;  // Sound, LEDs and screen. Off stores the page silently.
    bool remind = true;  // Repeat the alert until acknowledged.
    bool muted = false;  // No sound. The screen and LEDs still alert.
    // Always alerts with sound, whatever else is muted or silenced.
    bool priority = false;
    std::string name;
};

bool validName(const std::string& name);
// A new entry with the defaults for its type.
Ric makeRic(uint32_t ric, bool group, const std::string& name);

// The configured RICs, in the order they were added.
class RicTable : public storage::Policy {
public:
    RicTable() = default;
    // Copies hold the entries only; each table keeps its own rubrics.
    RicTable(const RicTable& other) : entries_(other.entries_) {}
    RicTable& operator=(const RicTable& other) {
        entries_ = other.entries_;
        return *this;
    }

    // While these are enabled, each known rubric that is shown is listed as a
    // silent group.
    // They must outlive the table.
    void setRubrics(Rubrics* rubrics) { rubrics_ = rubrics; }
    Rubrics* rubrics() const { return rubrics_; }
    // Add an entry, or replace the one with the same RIC. Returns false if the
    // entry is invalid or the table is full.
    bool put(const Ric& entry);
    bool remove(uint32_t ric);
    void setMuted(uint32_t ric, bool muted);
    void clear() { entries_.clear(); }
    const Ric* find(uint32_t ric) const;
    const std::vector<Ric>& entries() const { return entries_; }
    // The configured groups, then any rubrics.
    std::vector<Ric> groups() const;
    // The configured name, a rubric's name, or "RIC 1234".
    std::string label(uint32_t ric) const;
    // False for RICs configured as silent, without priority, and for rubrics.
    bool alerts(uint32_t ric) const;

    storage::Kind kind(uint32_t ric) const override;
    // Unlisted and silent RICs never repeat.
    bool reminds(uint32_t ric) const override;

private:
    std::vector<Ric> entries_;
    Rubrics* rubrics_ = nullptr;
};

}  // namespace config
