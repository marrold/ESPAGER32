#include "event_log.h"

#include "clock/time_page.h"

namespace storage {

namespace {

constexpr uint8_t kThresholds[] = {5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};

// The lowest threshold at or above this level: how far down it has come.
uint8_t atOrAbove(uint8_t percent) {
    for (const uint8_t threshold : kThresholds) {
        if (threshold >= percent) return threshold;
    }
    return 100U;
}

// The highest threshold at or below this level: how far up it has come.
uint8_t atOrBelow(uint8_t percent) {
    uint8_t result = 0;
    for (const uint8_t threshold : kThresholds) {
        if (threshold <= percent) result = threshold;
    }
    return result;
}

std::string battery(uint8_t percent) { return "Battery " + std::to_string(percent) + "%"; }

}  // namespace

bool EventLog::add(uint32_t utc, const std::string& text) {
    const std::string line = timepage::isoDateTime(utc) + "Z " + text + "\n";
    std::string current = file_.read();
    if (current.size() + line.size() <= kMaxBytes) return file_.append(line);
    // Keep the newer half, from a line start.
    size_t from = current.size() / 2U;
    from = current.find('\n', from);
    current = from == std::string::npos ? std::string() : current.substr(from + 1U);
    return file_.write(current + line);
}

std::vector<std::string> EventLog::lines() {
    std::vector<std::string> result;
    const std::string text = file_.read();
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        if (end > start) result.push_back(text.substr(start, end - start));
        start = end + 1U;
    }
    return result;
}

bool EventLog::clear() { return file_.write(std::string()); }

std::string BatteryWatch::start(uint8_t percent, bool onCharge) {
    started_ = true;
    onCharge_ = onCharge;
    mark_ = onCharge ? atOrBelow(percent) : atOrAbove(percent);
    return battery(percent) + (onCharge ? ", on charge" : "");
}

std::string BatteryWatch::update(uint8_t percent, bool onCharge) {
    if (!started_) return start(percent, onCharge);
    if (onCharge != onCharge_) {
        onCharge_ = onCharge;
        mark_ = onCharge ? atOrBelow(percent) : atOrAbove(percent);
        return std::string(onCharge ? "On charge, battery " : "Off charge, battery ") +
               std::to_string(percent) + "%";
    }
    if (onCharge) {
        const uint8_t mark = atOrBelow(percent);
        if (mark <= mark_) return std::string();
        mark_ = mark;
        return battery(percent) + " (charging)";
    }
    const uint8_t mark = atOrAbove(percent);
    if (mark >= mark_) return std::string();
    mark_ = mark;
    return battery(percent);
}

}  // namespace storage
