#include "ric_table.h"

namespace config {

bool validName(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameLength) return false;
    if (name.front() == ' ' || name.back() == ' ') return false;
    for (const char c : name) {
        if (c < ' ' || c > '~') return false;
    }
    return true;
}

Ric makeRic(uint32_t ric, bool group, const std::string& name) {
    Ric entry;
    entry.ric = ric;
    entry.group = group;
    entry.remind = !group;
    entry.name = name;
    return entry;
}

bool RicTable::put(const Ric& entry) {
    if (entry.ric < kMinRic || entry.ric > kMaxRic || !validName(entry.name)) return false;
    for (Ric& existing : entries_) {
        if (existing.ric == entry.ric) {
            existing = entry;
            return true;
        }
    }
    if (entries_.size() >= kMaxRics) return false;
    entries_.push_back(entry);
    return true;
}

bool RicTable::remove(uint32_t ric) {
    for (size_t index = 0; index < entries_.size(); ++index) {
        if (entries_[index].ric == ric) {
            entries_.erase(entries_.begin() + index);
            return true;
        }
    }
    return false;
}

void RicTable::setMuted(uint32_t ric, bool muted) {
    for (Ric& entry : entries_) {
        if (entry.ric == ric) entry.muted = muted;
    }
}

const Ric* RicTable::find(uint32_t ric) const {
    for (const Ric& entry : entries_) {
        if (entry.ric == ric) return &entry;
    }
    return nullptr;
}

std::vector<Ric> RicTable::groups() const {
    std::vector<Ric> result;
    for (const Ric& entry : entries_) {
        if (entry.group) result.push_back(entry);
    }
    if (rubrics_ == nullptr || !rubrics_->enabled()) return result;
    for (uint8_t rubric = 1; rubric <= kMaxRubric; ++rubric) {
        if (!rubrics_->known(rubric) || !rubrics_->shown(rubric)) continue;
        Ric entry = makeRic(rubricRic(rubric), true, rubrics_->label(rubric));
        entry.notify = false;
        result.push_back(entry);
    }
    return result;
}

std::string RicTable::label(uint32_t ric) const {
    if (isRubricRic(ric)) {
        return rubrics_ != nullptr ? rubrics_->label(rubricOf(ric))
                                   : "Rubric " + std::to_string(rubricOf(ric));
    }
    const Ric* entry = find(ric);
    return entry != nullptr ? entry->name : "RIC " + std::to_string(ric);
}

bool RicTable::alerts(uint32_t ric) const {
    if (isRubricRic(ric)) return false;
    const Ric* entry = find(ric);
    return entry == nullptr || entry->notify || entry->priority;
}

storage::Kind RicTable::kind(uint32_t ric) const {
    if (isRubricRic(ric)) return storage::Kind::Group;
    const Ric* entry = find(ric);
    if (entry == nullptr) return storage::Kind::Unlisted;
    return entry->group ? storage::Kind::Group : storage::Kind::Personal;
}

bool RicTable::reminds(uint32_t ric) const {
    const Ric* entry = find(ric);
    return entry != nullptr && (entry->notify || entry->priority) && entry->remind;
}

}  // namespace config
