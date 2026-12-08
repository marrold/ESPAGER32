#include "version.h"
#include "renderer.h"

#include <math.h>

#include <algorithm>
#include <utility>

#include "clock/time_page.h"
#include "config/settings.h"
#include "icons.h"
#include "text_layout.h"

namespace ui {

namespace {

constexpr uint16_t kBackground = TFT_BLACK;
constexpr uint16_t kForeground = TFT_WHITE;
constexpr uint16_t kMuted = 0x8410;
// Secondary text, lighter than kMuted so that small type stays readable.
constexpr uint16_t kSubtle = 0xC618;
constexpr uint16_t kBarBackground = 0x10A2;

constexpr int kBarHeight = 30;
constexpr int kMargin = 8;
// Message view positions, relative to the area below the menu bar.
constexpr int kBodyTop = 24;
constexpr int kBodyLineHeight = 26;
constexpr size_t kBodyLines = 4U;
constexpr uint8_t kBodyFont = 4U;
constexpr int kIconSpacing = 112;

const char* actionName(Action action) {
    switch (action) {
        case Action::MarkRead:
            return "Mark read";
        case Action::MarkUnread:
            return "Mark unread";
        case Action::Delete:
            return "Delete";
        case Action::Info:
            return "Info";
        case Action::ShowUnread:
            return "Unread only";
        case Action::ShowAll:
            return "Show all";
        case Action::MuteGroup:
            return "Mute group";
        case Action::UnmuteGroup:
            return "Unmute group";
        case Action::MarkAllRead:
            return "Mark all read";
        case Action::AskDeleteRead:
            return "Delete all read";
        case Action::AskDeleteAll:
            return "Delete all";
        case Action::DeleteRead:
            return "Delete all read";
        case Action::DeleteAll:
            return "Delete all";
        case Action::PowerOff:
            return "Power off";
        case Action::Reboot:
            return "Reboot";
        case Action::StorageMode:
            return "Hibernate";
        case Action::Cancel:
            return "Cancel";
    }
    return "";
}

const char* const kSaverLabels[kSaverCount] = {"Battery saver: Off", "Battery saver: Low",
                                               "Battery saver: High"};

}  // namespace

void Renderer::begin() {
    frame_.setColorDepth(16);
    buffered_ = frame_.createSprite(display_.width(), display_.height()) != nullptr;
    if (!buffered_) Serial.println("Warning: frame buffer allocation failed");
    canvas().setTextWrap(false);
    panes_ = buffered_;
    for (TFT_eSprite* pane : {&paneA_, &paneB_}) {
        pane->setColorDepth(16);
        panes_ = panes_ && pane->createSprite(display_.width(), display_.height() - kBarHeight);
        pane->setTextWrap(false);
    }
}

TFT_eSPI& Renderer::canvas() {
    return buffered_ ? static_cast<TFT_eSPI&>(frame_) : display_;
}

void Renderer::text(const std::string& value, int x, int y, uint8_t font, uint16_t color,
                    uint8_t datum) {
    canvas().setTextDatum(datum);
    canvas().setTextColor(color);
    canvas().drawString(value.c_str(), x, y, font);
}

std::vector<std::string> Renderer::bodyLines(const storage::Message& message) {
    std::string body = message.text.empty() ? std::string("(tone only)")
                       : german_            ? germanText(message.text)
                                            : message.text;
    TFT_eSPI& target = canvas();
    // Leave room for the scroll bar.
    return wrapText(body, display_.width() - 2 * kMargin - 8, [&target](const std::string& line) {
        return static_cast<int>(target.textWidth(line.c_str(), kBodyFont));
    });
}

size_t Renderer::pageCount(const storage::Message& message) {
    const size_t lines = bodyLines(message).size();
    return lines <= kBodyLines ? 1U : lines - kBodyLines + 1U;
}

bool Renderer::animating(const Controller& controller) const {
    if (controller.unlockPrompt()) return false;
    if (controller.screen() == Screen::Home) {
        return fabsf(homePosition_ - controller.homeIndex()) > 0.001f;
    }
    if (controller.screen() == Screen::SettingsHome) {
        return fabsf(settingsPosition_ - controller.settingsGroup()) > 0.001f;
    }
    const bool viewing =
        controller.screen() == Screen::List || controller.screen() == Screen::NewPage;
    const float target = static_cast<float>(controller.textPage()) * kBodyLineHeight;
    const bool scrolling = shownId_ != 0U && fabsf(scroll_ - target) > 0.5f;
    return viewing && (slide_ < 1.0f || scrolling);
}

void Renderer::barText(const std::string& value, int x, uint16_t color, uint16_t background,
                       uint8_t datum) {
    // Every item in the menu bar uses this one font.
    TFT_eSPI& target = canvas();
    target.setFreeFont(&FreeSans9pt7b);
    target.setTextDatum(datum);
    target.setTextColor(color, background);
    target.drawString(value.c_str(), x, kBarHeight / 2, 1);
    target.setTextFont(1);  // Release the free font.
}

void Renderer::drawMuted(int right, uint16_t color) {
    // A speaker with a cross, 18 by 14 pixels, ending at right.
    const int x = right - 18;
    const int y = (kBarHeight - 14) / 2;
    canvas().fillRect(x, y + 4, 4, 6, color);
    canvas().fillTriangle(x + 3, y + 7, x + 9, y, x + 9, y + 14, color);
    for (int offset = 0; offset < 2; ++offset) {
        canvas().drawLine(x + 12 + offset, y + 4, x + 17 + offset, y + 10, color);
        canvas().drawLine(x + 12 + offset, y + 10, x + 17 + offset, y + 4, color);
    }
}

int Renderer::drawBattery(const board::BatteryStatus& battery, uint16_t background) {
    TFT_eSPI& target = canvas();
    const int width = 26;
    const int x = display_.width() - width - 8;
    const int y = (kBarHeight - 12) / 2;
    uint16_t color = kForeground;
    if (battery.valid && battery.charging) {
        color = TFT_GREEN;
    } else if (battery.valid && battery.percent <= 15U) {
        color = TFT_RED;
    }
    target.drawRect(x, y, width, 12, color);
    target.fillRect(x + width, y + 3, 2, 6, color);
    if (battery.valid) {
        target.fillRect(x + 2, y + 2, (width - 4) * battery.percent / 100, 8, color);
    }

    std::string label = battery.valid ? std::to_string(battery.percent) + "%" : "--%";
    if (battery.valid && battery.charging) label = "+" + label;
    barText(label, x - 5, color, background, MR_DATUM);
    // Measure in the bar's font.
    canvas().setFreeFont(&FreeSans9pt7b);
    const int labelWidth = canvas().textWidth(label.c_str(), 1);
    canvas().setTextFont(1);
    return x - 5 - labelWidth;
}

void Renderer::drawBar(const std::string& title, const Controller& controller,
                       const board::BatteryStatus& battery, uint32_t clockNow) {
    const storage::Message* banner = log_.find(controller.bannerId());
    const uint16_t background = banner != nullptr ? accent_ : kBarBackground;
    canvas().fillRect(0, 0, display_.width(), kBarHeight, background);
    if (banner != nullptr) {
        barText("New page - " + rics_.label(banner->ric), kMargin, TFT_BLACK, background,
                ML_DATUM);
        return;
    }
    barText(title, kMargin, kForeground, background, ML_DATUM);
    barText(timepage::clockText(clockNow), display_.width() / 2, kForeground, background,
            MC_DATUM);
    const int left = drawBattery(battery, background);
    if (controller.muted()) drawMuted(left - 8, kForeground);
}

void Renderer::drawIcon(const uint8_t* alpha, int x, int y, uint16_t color) {
    TFT_eSPI& target = canvas();
    for (int row = 0; row < icons::kHeight; ++row) {
        for (int column = 0; column < icons::kWidth; ++column) {
            const uint8_t value = pgm_read_byte(&alpha[row * icons::kWidth + column]);
            const int px = x + column;
            if (value < 8U || px < 0 || px >= display_.width()) continue;
            target.drawPixel(px, y + row, target.alphaBlend(value, color, kBackground));
        }
    }
}

void Renderer::drawCarousel(const uint8_t* const* icons, const char* const* labels, int count,
                            int selected, float position, const std::vector<size_t>& badges,
                            bool showDots) {
    const int centre = display_.width() / 2;
    for (int i = 0; i < count; ++i) {
        const int x = centre + static_cast<int>((i - position) * kIconSpacing) -
                      icons::kWidth / 2;
        if (x <= -icons::kWidth || x >= display_.width()) continue;
        drawIcon(icons[i], x, 48, i == selected ? accent_ : kSelectedBackground + 0x3186);
        const size_t unread = static_cast<size_t>(i) < badges.size() ? badges[i] : 0U;
        if (unread > 0U) {
            const int badge = x + icons::kWidth - 6;
            // Red for personal pages, grey for groups.
            canvas().fillRoundRect(badge - 13, 39, 27, 22, 11, i == 0 ? TFT_RED : kMuted);
            text(std::to_string(unread), badge, 51, 2, kForeground, MC_DATUM);
        }
    }
    text(labels[selected], centre, 132, 4, kForeground, MC_DATUM);
    if (selected > 0) text("<", kMargin, 132, 4, kMuted, ML_DATUM);
    if (selected < count - 1) text(">", display_.width() - kMargin, 132, 4, kMuted, MR_DATUM);
    if (!showDots) return;
    const int first = centre - (count - 1) * 8;
    for (int i = 0; i < count; ++i) {
        canvas().fillCircle(first + i * 16, 158, 3, i == selected ? accent_ : kMuted);
    }
}

void Renderer::drawHome(const Controller& controller) {
    static const uint8_t* const kIcons[kHomeItemCount] = {
        icons::kMail, icons::kGroups, icons::kSettings, icons::kSleep, icons::kPower};
    static const char* const kLabels[kHomeItemCount] = {"Inbox", "Groups", "Settings",
                                                        "Screen off", "Power off"};
    size_t groups = 0;
    for (const config::Ric& group : rics_.groups()) {
        storage::Scope scope;
        scope.group = true;
        scope.ric = group.ric;
        groups += log_.unread(scope);
    }
    const std::vector<size_t> badges = {log_.unread(storage::Scope()), groups};
    // Without RICs nothing can be received yet, which replaces the dots.
    const bool unconfigured = rics_.entries().empty() && !controller.showAll();
    drawCarousel(kIcons, kLabels, kHomeItemCount, controller.homeIndex(), homePosition_, badges,
                 !unconfigured);
    if (unconfigured) {
        text("No RICs configured", display_.width() / 2, 158, 2, TFT_YELLOW, MC_DATUM);
    }
}

namespace {
// A zone name as shown: "America/Los Angeles".
std::string zoneLabel(const char* name) {
    std::string label = name;
    for (char& c : label) {
        if (c == '_') c = ' ';
    }
    return label;
}
}  // namespace

// In SettingsGroup order.
const char* const kSettingsGroupNames[kSettingsGroupCount] = {
    "General", "Sound", "Display", "Rubrics", "Alerts", "Power", "Info"};

void Renderer::drawSettingsHome(const Controller& controller) {
    static const uint8_t* const kIcons[kSettingsGroupCount] = {
        icons::kGeneral, icons::kSound,   icons::kDisplay, icons::kRubrics,
        icons::kAlerts,  icons::kBattery, icons::kAbout};
    // Only those shown.
    std::vector<const uint8_t*> shownIcons;
    std::vector<const char*> shownNames;
    for (const SettingsGroup group : controller.settingsGroups()) {
        shownIcons.push_back(kIcons[static_cast<uint8_t>(group)]);
        shownNames.push_back(kSettingsGroupNames[static_cast<uint8_t>(group)]);
    }
    drawCarousel(shownIcons.data(), shownNames.data(), static_cast<int>(shownIcons.size()),
                 controller.settingsGroup(),
                 settingsPosition_, {}, true);
}

std::string Renderer::fitted(TFT_eSPI& target, std::string value, int width, uint8_t font) {
    if (target.textWidth(value.c_str(), font) <= width) return value;
    while (!value.empty() && target.textWidth((value + "..").c_str(), font) > width) {
        value.pop_back();
    }
    return value + "..";
}

void Renderer::drawMessage(TFT_eSPI& target, const storage::Message& message, int scroll,
                           int top) {
    const std::vector<std::string> lines = bodyLines(message);
    const int bodyTop = top + kBodyTop;
    const int bodyHeight = static_cast<int>(kBodyLines) * kBodyLineHeight;

    target.setTextDatum(TL_DATUM);
    target.setTextColor(kForeground);
    for (size_t i = 0; i < lines.size(); ++i) {
        const int y = static_cast<int>(i) * kBodyLineHeight - scroll;
        if (y <= -kBodyLineHeight || y >= bodyHeight) continue;
        target.drawString(lines[i].c_str(), kMargin, bodyTop + y, kBodyFont);
    }
    // Clip partly scrolled lines to the body area.
    target.fillRect(0, top, display_.width(), kBodyTop, kBackground);
    target.fillRect(0, bodyTop + bodyHeight, display_.width(),
                    display_.height() - kBarHeight - kBodyTop - bodyHeight, kBackground);

    // Header: an unread dot and the name, the position in the list, and the date.
    const std::string date = timepage::dateTime(message.receivedAt);
    std::string position;
    const std::vector<uint32_t> ids = log_.ids(scope_);
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] != message.id) continue;
        position = std::to_string(i + 1U) + "/" + std::to_string(ids.size());
    }
    const int dateStart = display_.width() - kMargin - target.textWidth(date.c_str(), 2);
    const int positionWidth = target.textWidth(position.c_str(), 2);
    int nameStart = kMargin;
    if (!message.read) {
        target.fillCircle(kMargin + 4, top + 11, 4, accent_);
        nameStart += 14;
    }
    const std::string name =
        fitted(target, rics_.label(message.ric), dateStart - positionWidth - 16 - nameStart, 2);

    target.setTextDatum(TL_DATUM);
    target.setTextColor(accent_);
    target.drawString(name.c_str(), nameStart, top + 4, 2);
    target.drawString(date.c_str(), dateStart, top + 4, 2);
    // Centred unless a long name pushes it along.
    const int nameEnd = nameStart + target.textWidth(name.c_str(), 2);
    const int positionStart =
        std::max(display_.width() / 2 - positionWidth / 2, nameEnd + 8);
    target.drawString(position.c_str(), positionStart, top + 4, 2);

    if (lines.size() > kBodyLines) {
        const int x = display_.width() - 5;
        const int count = static_cast<int>(lines.size());
        const int thumb = std::max(12, bodyHeight * static_cast<int>(kBodyLines) / count);
        const int range = (count - static_cast<int>(kBodyLines)) * kBodyLineHeight;
        target.fillRect(x, bodyTop, 3, bodyHeight, kSelectedBackground);
        target.fillRect(x, bodyTop + (bodyHeight - thumb) * std::min(scroll, range) / range, 3,
                        thumb, accent_);
    }
}

void Renderer::drawList(const Controller& controller, uint32_t elapsedMs) {
    scope_ = controller.scope();
    const storage::Message* message = log_.find(controller.currentId());
    if (message == nullptr) {
        shownId_ = 0;
        slide_ = 1.0f;
        text(scope_.unreadOnly ? "No unread messages" : "No messages", display_.width() / 2, 88,
             4, kMuted, MC_DATUM);
        text("Hold for options", display_.width() / 2, 124, 2, kMuted, MC_DATUM);
        return;
    }
    const size_t line = controller.textPage();
    const float target = static_cast<float>(line) * kBodyLineHeight;
    const float ease = 1.0f - expf(-static_cast<float>(elapsedMs) / 45.0f);
    if (shownId_ != message->id) {
        // A different message slides in sideways, already at its scroll position.
        if (shownId_ != 0U && panes_) {
            slideDirection_ = message->id < shownId_ ? 1 : -1;
            // The outgoing pane keeps the picture of the previous message.
            std::swap(incoming_, outgoing_);
            slide_ = 0.0f;
        }
        scroll_ = target;
    } else {
        // Within a message the text scrolls vertically.
        scroll_ += (target - scroll_) * ease;
        if (fabsf(target - scroll_) < 1.0f) scroll_ = target;
        if (slide_ < 1.0f) {
            slide_ += (1.0f - slide_) * ease;
            if (slide_ > 0.98f) slide_ = 1.0f;
        }
    }
    shownId_ = message->id;
    shownPage_ = line;
    const int offset = static_cast<int>(scroll_ + 0.5f);
    if (!panes_) {
        drawMessage(canvas(), *message, offset, kBarHeight);
        return;
    }

    incoming_->fillSprite(kBackground);
    drawMessage(*incoming_, *message, offset, 0);
    const int width = display_.width();
    const int travelled = static_cast<int>(slide_ * width);
    if (slide_ < 1.0f) {
        outgoing_->pushToSprite(&frame_, -slideDirection_ * travelled, kBarHeight);
    }
    incoming_->pushToSprite(&frame_, slideDirection_ * (width - travelled), kBarHeight);
}

void Renderer::drawInfo(const storage::Message& message) {
    std::vector<std::string> lines;
    char line[64];
    const std::string received = timepage::fullDateTime(message.receivedAt);
    lines.push_back("Received: " + (received.empty() ? std::string("time unknown") : received));
    const config::Ric* entry = rics_.find(message.ric);
    if (config::isRubricRic(message.ric)) {
        lines.push_back("Rubric: " + rics_.label(message.ric));
        lines.push_back("Rubric number: " + std::to_string(config::rubricOf(message.ric)) +
                        "  News: " + std::to_string(message.slot));
    } else {
        lines.push_back("Name: " +
                        (entry == nullptr ? std::string("not configured") : entry->name));
        lines.push_back("RIC: " + std::to_string(message.ric));
    }
    static const char* const kTypes[] = {"numeric", "tone", "activation", "text"};
    snprintf(line, sizeof(line), "Function: %u (%s)", message.function,
             kTypes[message.function & 3U]);
    lines.push_back(line);
    snprintf(line, sizeof(line), "Number: %lu  Length: %u",
             static_cast<unsigned long>(message.id),
             static_cast<unsigned>(message.text.size()));
    lines.push_back(line);
    snprintf(line, sizeof(line), "Status: %s%s", message.read ? "read" : "unread",
             log_.repeating(message) ? ", alert repeating" : "");
    lines.push_back(line);
    if (message.correctedBits == storage::kUnknownQuality) {
        snprintf(line, sizeof(line), "Reception: not recorded");
    } else if (message.correctedBits == 0U && message.lostCodewords == 0U) {
        snprintf(line, sizeof(line), "Reception: no errors");
    } else {
        snprintf(line, sizeof(line), "Reception: %u bits fixed, %u words lost",
                 message.correctedBits, message.lostCodewords);
    }
    lines.push_back(line);
    if (message.rssiDbm == 0) {
        snprintf(line, sizeof(line), "Signal: not recorded");
    } else {
        snprintf(line, sizeof(line), "Signal: %d dBm", message.rssiDbm);
    }
    lines.push_back(line);
    for (size_t i = 0; i < lines.size(); ++i) {
        text(lines[i], kMargin, kBarHeight + 5 + static_cast<int>(i) * 16, 2, kForeground);
    }
}

void Renderer::drawRubrics(const Controller& controller) {
    const std::vector<uint8_t> list = controller.rubricList();
    const config::Rubrics* rubrics = rics_.rubrics();
    if (list.empty() || rubrics == nullptr) {
        text("No rubrics heard yet", display_.width() / 2, 90, 4, kSubtle, MC_DATUM);
        text("DAPNET sends their names now and then", display_.width() / 2, 124, 2, kSubtle,
             MC_DATUM);
        return;
    }
    std::vector<std::string> names;
    std::vector<std::string> notes;
    for (const uint8_t rubric : list) {
        names.push_back(fitted(canvas(), rubrics->label(rubric), 200, 4));
        notes.push_back(rubrics->shown(rubric) ? "Shown" : "Hidden");
    }
    std::vector<const char*> pointers;
    for (const std::string& name : names) pointers.push_back(name.c_str());
    drawMenu(pointers, controller.rubricIndex(), notes);
}

void Renderer::drawGroups(const Controller& controller) {
    std::vector<config::Ric> groups = rics_.groups();
    if (groups.empty()) {
        text("No groups configured", display_.width() / 2, 96, 4, kMuted, MC_DATUM);
        return;
    }
    std::vector<const char*> names;
    std::vector<std::string> notes;
    for (config::Ric& group : groups) {
        // Leave room for the unread count.
        group.name = fitted(canvas(), group.name, 210, 4);
        names.push_back(group.name.c_str());
        storage::Scope scope;
        scope.group = true;
        scope.ric = group.ric;
        const size_t unread = log_.unread(scope);
        std::string note = unread == 0U ? std::string() : std::to_string(unread) + " new";
        if (group.muted && !group.priority) note = note.empty() ? "muted" : note + ", muted";
        notes.push_back(note);
    }
    drawMenu(names, controller.groupIndex(), notes);
}

void Renderer::drawReceptions(const Controller& controller, const Diagnostics& diagnostics,
                              uint32_t nowMs) {
    const std::vector<Reception>& list = diagnostics.receptions;
    if (list.empty()) {
        text("Nothing received yet", display_.width() / 2, 90, 4, kSubtle, MC_DATUM);
        text("Since the last restart", display_.width() / 2, 124, 2, kSubtle, MC_DATUM);
        return;
    }
    constexpr int kRowHeight = 33;
    const int top = kBarHeight + 8;
    const int right = display_.width() - 3 * kMargin;  // Room for the scroll bar.
    for (size_t row = 0; row < kReceptionRows && controller.receptionsTop() + row < list.size();
         ++row) {
        const Reception& entry = list[controller.receptionsTop() + row];
        const int y = top + static_cast<int>(row) * kRowHeight;
        // When: the time of day if known, or how long ago.
        std::string when;
        if (entry.clock != 0U) {
            const std::string full = timepage::fullDateTime(entry.clock);
            when = full.substr(full.size() - 8U);  // "14:05:12"
        } else {
            const uint32_t seconds = (nowMs - entry.atMs) / 1000U;
            when = seconds < 60U     ? std::to_string(seconds) + "s ago"
                   : seconds < 3600U ? std::to_string(seconds / 60U) + "m ago"
                                     : std::to_string(seconds / 3600U) + "h ago";
        }
        text(when, kMargin, y, 4, kForeground);
        std::string level = entry.rssiDbm == 0 ? std::string("--") : std::to_string(entry.rssiDbm);
        const auto room = [&](const std::string& shown) {
            return right - canvas().textWidth(shown.c_str(), 4) - 12 -
                   (kMargin + canvas().textWidth(when.c_str(), 4) + 12);
        };
        // A transmitter's ident goes between the two in the large font, without
        // the unit if that makes room for it.
        uint8_t font = 4;
        if (entry.transmitter.empty() ||
            canvas().textWidth(entry.transmitter.c_str(), 4) <= room(level + " dBm")) {
            level += " dBm";
        } else if (canvas().textWidth(entry.transmitter.c_str(), 4) > room(level)) {
            font = 2;
        }
        text(level, right, y, 4, accent_, TR_DATUM);
        if (!entry.transmitter.empty()) {
            const int start = kMargin + canvas().textWidth(when.c_str(), 4) + 12;
            const int width = room(level);
            text(fitted(canvas(), entry.transmitter, width, font), start + width / 2,
                 y + (font == 4 ? 0 : 6), font, kSubtle, TC_DATUM);
        }
    }
    if (list.size() > kReceptionRows) {
        const int track = static_cast<int>(kReceptionRows) * kRowHeight - 6;
        const int count = static_cast<int>(list.size());
        const int x = display_.width() - 8;
        canvas().fillRect(x, top, 3, track, kSelectedBackground);
        canvas().fillRect(x, top + track * controller.receptionsTop() / count, 3,
                          track * static_cast<int>(kReceptionRows) / count, kMuted);
    }
}

void Renderer::drawRics(const Controller& controller, uint32_t frequencyHz) {
    (void)frequencyHz;
    const std::vector<config::Ric>& entries = rics_.entries();
    if (entries.empty()) {
        text("No RICs configured", display_.width() / 2, 90, 4, kSubtle, MC_DATUM);
        text("Add them over USB", display_.width() / 2, 124, 2, kSubtle, MC_DATUM);
        return;
    }
    const size_t index = controller.ricsTop() < entries.size() ? controller.ricsTop() : 0U;
    const config::Ric& entry = entries[index];
    // Two full-size icons on the left: the RIC's type, then how it notifies.
    const int top = kBarHeight + 4;
    const int bottom = top + icons::kHeight + 4;
    drawIcon(entry.group ? icons::kGroups : icons::kPerson, 4, top, accent_);

    const uint8_t* icon = icons::kAlerts;
    const char* mode = "On";
    if (entry.priority) {
        icon = icons::kPriority;
        mode = "Priority";
    } else if (!entry.notify) {
        icon = icons::kNotifyOff;
        mode = "Off";
    } else if (entry.muted) {
        icon = icons::kNotifyOff;
        mode = "Mute";
    } else if (entry.remind) {
        icon = icons::kRepeat;
        mode = "Repeat";
    }
    drawIcon(icon, 4, bottom, accent_);

    // The text fills the rest, using the large font where it fits.
    const int textLeft = 4 + icons::kWidth + 10;
    const int textWidth = display_.width() - textLeft - kMargin;
    const auto fit = [&](const std::string& value) -> uint8_t {
        return canvas().textWidth(value.c_str(), 4) <= textWidth ? 4 : 2;
    };
    const uint8_t nameFont = fit(entry.name);
    text(fitted(canvas(), entry.name, textWidth, nameFont), textLeft, top + icons::kHeight / 4,
         nameFont, kForeground, ML_DATUM);
    const std::string number = "RIC " + std::to_string(entry.ric);
    text(number, textLeft, top + icons::kHeight * 3 / 4, fit(number), kSubtle, ML_DATUM);
    text(mode, textLeft, bottom + icons::kHeight / 2, 4, kForeground, ML_DATUM);

    if (entries.size() > 1U) {
        std::string position = std::to_string(index + 1U) + "/" + std::to_string(entries.size());
        if (index > 0U) position = "< " + position;
        if (index + 1U < entries.size()) position += " >";
        text(position, display_.width() - kMargin, display_.height() - 4, 2, kSubtle, BR_DATUM);
    }
}

void Renderer::drawConfirm(const Controller& controller) {
    std::string question = "Power off?";
    const bool group = controller.scope().group;
    if (controller.confirmAction() == Action::DeleteAll) {
        question = group ? "Delete whole group?" : "Delete whole inbox?";
    } else if (controller.confirmAction() == Action::DeleteRead) {
        question = "Delete all read?";
    } else if (controller.confirmAction() == Action::Reboot) {
        question = "Reboot?";
    } else if (controller.confirmAction() == Action::StorageMode) {
        question = "Hibernate now?";
    }
    text(question, display_.width() / 2, 68, 4, kForeground, MC_DATUM);

    const char* const answers[] = {"Yes", "No"};
    for (int i = 0; i < 2; ++i) {
        const int x = 40 + i * 130;
        const bool active = controller.confirmYes() == (i == 0);
        if (active) {
            canvas().fillRoundRect(x, 100, 110, 42, 6, accent_);
        } else {
            canvas().drawRoundRect(x, 100, 110, 42, 6, kMuted);
        }
        text(answers[i], x + 55, 122, 4, active ? TFT_BLACK : kForeground, MC_DATUM);
    }
}

void Renderer::drawLevel(uint8_t level, uint8_t maximum, const std::string& label) {
    text(label, display_.width() / 2, 60, 4, kForeground, MC_DATUM);
    const int pitch = 280 / maximum;
    for (int i = 0; i < maximum; ++i) {
        const int height = 14 + i * 45 / (maximum - 1);
        canvas().fillRoundRect((display_.width() - pitch * maximum) / 2 + i * pitch + 4,
                               136 - height, pitch - 8, height, 3,
                               i < level ? accent_ : kSelectedBackground);
    }
    text("Turn to adjust, press to save", display_.width() / 2, 156, 2, kMuted, MC_DATUM);
}

void Renderer::drawMenu(const std::vector<const char*>& items, size_t selected,
                        const std::vector<std::string>& notes) {
    // Show up to four rows, scrolling to keep the selection visible.
    constexpr size_t kRows = 4U;
    const size_t first = selected >= kRows ? selected - kRows + 1U : 0U;
    for (size_t row = 0; row < kRows && first + row < items.size(); ++row) {
        const size_t i = first + row;
        const int y = kBarHeight + 5 + static_cast<int>(row) * 33;
        const bool active = i == selected;
        if (active) {
            canvas().fillRoundRect(kMargin, y, display_.width() - 3 * kMargin, 30, 5,
                                   kSelectedBackground);
        }
        text(items[i], 20, y + 16, 4, active ? accent_ : kForeground, ML_DATUM);
        if (i < notes.size()) {
            text(notes[i], display_.width() - 3 * kMargin, y + 16, 2, accent_, MR_DATUM);
        }
    }
    if (items.size() > kRows) {
        const int track = static_cast<int>(kRows) * 33 - 3;
        const int count = static_cast<int>(items.size());
        const int x = display_.width() - 8;
        canvas().fillRect(x, kBarHeight + 5, 3, track, kSelectedBackground);
        canvas().fillRect(x, kBarHeight + 5 + track * static_cast<int>(first) / count, 3,
                          track * static_cast<int>(kRows) / count, kMuted);
    }
}

void Renderer::drawUnlock(const Controller& controller) {
    const int centre = display_.width() / 2;
    drawIcon(icons::kLock, centre - icons::kWidth / 2, kBarHeight + 6, accent_);
    const bool sliding = controller.unlockSliding();
    const int reached = controller.unlockEndReached();
    const char* prompt = "Press to unlock";
    if (sliding) prompt = reached < 0 ? "Scroll to both ends" : "Now the other end";
    text(prompt, centre, 120, 4, kForeground, MC_DATUM);
    if (!sliding) return;
    for (int i = 0; i < kUnlockDots; ++i) {
        const int x = centre + (i - kUnlockDots / 2) * 36;
        if (i == controller.unlockDot()) {
            canvas().fillCircle(x, 150, 10, accent_);
        } else if (i == reached) {
            canvas().fillCircle(x, 150, 7, TFT_GREEN);
        } else {
            const bool end = i == 0 || i == kUnlockDots - 1;
            canvas().drawCircle(x, 150, end ? 7 : 4, end ? kForeground : kMuted);
        }
    }
}

void Renderer::drawDiagnostics(const Diagnostics& d, const board::BatteryStatus& battery,
                               size_t top, uint32_t nowMs) {
    // A duration as "2d 03:04:05", "03:04:05" or "04:05".
    const auto duration = [](uint32_t seconds) {
        char value[24];
        const unsigned long days = seconds / 86400U, hours = seconds / 3600U % 24U,
                            minutes = seconds / 60U % 60U, rest = seconds % 60U;
        if (days > 0U) {
            snprintf(value, sizeof value, "%lud %02lu:%02lu:%02lu", days, hours, minutes, rest);
        } else if (hours > 0U) {
            snprintf(value, sizeof value, "%02lu:%02lu:%02lu", hours, minutes, rest);
        } else {
            snprintf(value, sizeof value, "%02lu:%02lu", minutes, rest);
        }
        return std::string(value);
    };
    // How long ago, to two units: "18s ago", "4m 12s ago", "2h 30m ago", "1d 2h ago".
    const auto ago = [](int32_t seconds) {
        if (seconds < 0) return std::string("Never");
        const uint32_t s = static_cast<uint32_t>(seconds);
        const uint32_t units[] = {s / 86400U, s / 3600U % 24U, s / 60U % 60U, s % 60U};
        const char* names[] = {"d", "h", "m", "s"};
        size_t first = 0;
        while (first < 3U && units[first] == 0U) ++first;
        std::string value = std::to_string(units[first]) + names[first];
        if (first < 3U) value += " " + std::to_string(units[first + 1]) + names[first + 1];
        return value + " ago";
    };
    const auto count = [](uint32_t value) { return std::to_string(value); };
    const auto tenths = [](int32_t value) {
        const uint32_t size = static_cast<uint32_t>(value < 0 ? -value : value);
        return std::string(value < 0 ? "-" : "") + std::to_string(size / 10U) + "." +
               std::to_string(size % 10U);
    };
    const auto hex = [](uint8_t value) {
        char text[4];
        snprintf(text, sizeof text, "%02X", value);
        return std::string(text);
    };
    // MHz without trailing zeros: "438.8", "439".
    std::string megahertz = config::formatFrequency(d.frequencyHz);
    if (megahertz.find('.') != std::string::npos) {
        while (megahertz.back() == '0') megahertz.pop_back();
        if (megahertz.back() == '.') megahertz.pop_back();
    }
    const bool gauge = battery.valid;
    const std::pair<const char*, std::string> rows[kDiagnosticsLines] = {
        {"Uptime", duration(nowMs / 1000U)},
        {"Last page", ago(d.pageHeardAge)},
        {"Clock set", ago(d.clockSetAge)},
        {"Frequency", megahertz},
        {"Baud rate", count(d.baud)},
        {"RSSI", std::to_string(d.rssiDbm) + " dBm"},
        {"Pages", count(d.pages)},
        {"Filtered pages", count(d.filteredPages)},
        {"Dropped pages", count(d.droppedPages)},
        {"Syncs", count(d.syncs)},
        {"Edges/s", count(d.edgesPerSecond)},
        {"Edge overflows", count(d.overflows)},
        {"Battery", gauge ? std::to_string(battery.percent) + "%" : std::string("No gauge")},
        {"Voltage", gauge ? std::to_string(battery.millivolts) + " mV" : std::string("--")},
        {"Current", gauge ? std::to_string(battery.milliamps) + " mA" : std::string("--")},
        {"USB power", d.pluggedIn ? "Yes" : "No"},
        {"Woken by", d.wakeCause},
        {"Sleeps", count(d.sleeps)},
        {"Asleep", std::to_string(d.asleepPercent) + "%"},
        {"Radio wakes", count(d.radioWakes)},
        {"False wakes", count(d.falseWakes)},
        {"Preamble wakes", count(d.preambleWakes)},
        {"Pages asleep", count(d.pagesAsleep)},
        {"Sleep current", d.sleepTenthsMa == 0U
                              ? std::string("--")
                              : tenths(static_cast<int32_t>(d.sleepTenthsMa)) + " mA"},
#if defined(ESPAGER32_RAIL_TEST) && ESPAGER32_RAIL_TEST
        {"Radio on rail", d.railRadio},
        {"Rail current", d.railMeasured ? tenths(d.railTenthsMa) + " mA" : std::string("--")},
#endif
        {"Radio", d.radioReady ? "OK" : "Not found"},
        {"CC1101 part", hex(d.partNumber) + " v" + hex(d.version)},
        {"Radio state", hex(d.marcState)},
        {"Storage", d.storageReady ? "OK" : "Failed"},
        {"Failed writes", count(d.failedWrites)},
    };
    constexpr int kRowHeight = 27;
    const int first = kBarHeight + 2 + kRowHeight / 2;
    const int right = display_.width() - 3 * kMargin;  // Room for the scroll bar.
    for (size_t row = 0; row < kDiagnosticsVisible && top + row < kDiagnosticsLines; ++row) {
        const int y = first + static_cast<int>(row) * kRowHeight;
        text(rows[top + row].first, kMargin, y, 4, kSubtle, ML_DATUM);
        text(rows[top + row].second, right, y, 4, kForeground, MR_DATUM);
    }
    const int track = static_cast<int>(kDiagnosticsVisible) * kRowHeight - 4;
    const int x = display_.width() - 8;
    canvas().fillRect(x, kBarHeight + 4, 3, track, kSelectedBackground);
    canvas().fillRect(x, kBarHeight + 4 + track * static_cast<int>(top) / kDiagnosticsLines, 3,
                      track * static_cast<int>(kDiagnosticsVisible) / kDiagnosticsLines, kMuted);
}

void Renderer::draw(const Controller& controller, const board::BatteryStatus& battery,
                    const Diagnostics& diagnostics, uint32_t nowMs) {
    setTheme(controller.theme());
    german_ = controller.germanText();
    // Ease the carousels towards the selected item.
    const uint32_t elapsed = nowMs - lastFrameMs_;
    lastFrameMs_ = nowMs;
    const float step = 1.0f - expf(-static_cast<float>(elapsed < 40U ? elapsed : 40U) / 45.0f);
    const auto ease = [&](float& position, float target, bool shown) {
        if (!shown || !buffered_) {
            position = target;
            return;
        }
        position += (target - position) * step;
        if (fabsf(target - position) < 0.02f) position = target;
    };
    ease(homePosition_, controller.homeIndex(), controller.screen() == Screen::Home);
    ease(settingsPosition_, controller.settingsGroup(),
         controller.screen() == Screen::SettingsHome);

    // Forget the shown message when leaving, so returning does not slide.
    if (controller.screen() != Screen::List && controller.screen() != Screen::NewPage) {
        shownId_ = 0;
        slide_ = 1.0f;
    }

    if (!buffered_) canvas().startWrite();
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);

    const storage::Scope& scope = controller.scope();
    const std::string section = scope.unreadOnly ? "Unread" : scope.group ? "Group" : "Inbox";
    if (controller.unlockPrompt()) {
        shownId_ = 0;
        slide_ = 1.0f;
        drawBar("Locked", controller, battery, diagnostics.clockNow);
        drawUnlock(controller);
    } else switch (controller.screen()) {
        case Screen::Home:
            drawBar(diagnostics.radioReady ? "ESPAGER32" : "RADIO ERROR", controller, battery,
                    diagnostics.clockNow);
            drawHome(controller);
            break;
        case Screen::Groups:
            drawBar("Groups", controller, battery, diagnostics.clockNow);
            drawGroups(controller);
            break;
        case Screen::Receptions:
            drawBar("Rx list", controller, battery, diagnostics.clockNow);
            drawReceptions(controller, diagnostics, nowMs);
            break;
        case Screen::Rubrics: {
            const config::Rubrics* rubrics = rics_.rubrics();
            const bool locked = rubrics != nullptr && rubrics->selection().locked;
            drawBar(locked ? "Rubrics: Locked" : "Rubrics", controller, battery,
                    diagnostics.clockNow);
            drawRubrics(controller);
            break;
        }
        case Screen::Rics:
            drawBar("RICs", controller, battery, diagnostics.clockNow);
            drawRics(controller, diagnostics.frequencyHz);
            break;
        case Screen::List:
            drawBar(section, controller, battery, diagnostics.clockNow);
            drawList(controller, elapsed < 40U ? elapsed : 40U);
            break;
        case Screen::NewPage: {
            std::string title = controller.locked() ? "Locked" : "New page";
            if (controller.newCount() > 1U) {
                title += " +" + std::to_string(controller.newCount() - 1U);
            }
            drawBar(title, controller, battery, diagnostics.clockNow);
            drawList(controller, elapsed < 40U ? elapsed : 40U);
            break;
        }
        case Screen::Menu: {
            std::vector<const char*> items;
            for (const Action action : controller.menu()) items.push_back(actionName(action));
            drawBar("Options", controller, battery, diagnostics.clockNow);
            drawMenu(items, controller.menuIndex());
            break;
        }
        case Screen::Confirm:
            drawBar("Confirm", controller, battery, diagnostics.clockNow);
            drawConfirm(controller);
            break;
        case Screen::SettingsHome:
            drawBar("Settings", controller, battery, diagnostics.clockNow);
            drawSettingsHome(controller);
            break;
        case Screen::Settings: {
            drawBar(kSettingsGroupNames[static_cast<uint8_t>(controller.currentSettingsGroup())],
                    controller, battery,
                    diagnostics.clockNow);
            std::vector<const char*> labels;
            static const std::string version = std::string("Version: ") + kFirmwareVersion;
            std::string themeLabel;
            std::string ownerLabel;
            std::vector<std::string> notes;
            std::string dstLabel;
            for (const SettingsItem item : controller.settingsItems()) {
                notes.resize(labels.size());
                switch (item) {
                    case SettingsItem::TimeZone:
                        labels.push_back("Time zone");
                        notes.push_back(zoneLabel(timezone_rules::zoneName(controller.timeZone())));
                        break;
                    case SettingsItem::Dst:
                        dstLabel = std::string("DST: ") +
                                   timezone_rules::kDstChoices[controller.dst()].label;
                        labels.push_back(dstLabel.c_str());
                        break;
                    case SettingsItem::Volume:
                        labels.push_back("Volume");
                        break;
                    case SettingsItem::ChargeLights:
                        labels.push_back(controller.chargeLights() ? "Charge lights: On"
                                                                   : "Charge lights: Off");
                        break;
                    case SettingsItem::Mute:
                        labels.push_back(controller.muted() ? "Mute: On" : "Mute: Off");
                        break;
                    case SettingsItem::Ringtone:
                        labels.push_back("Ringtone");
                        break;
                    case SettingsItem::Led:
                        labels.push_back("LED colour");
                        break;
                    case SettingsItem::Reminder:
                        labels.push_back(kReminders[controller.reminder()].label);
                        break;
                    case SettingsItem::Brightness:
                        labels.push_back("Brightness");
                        break;
                    case SettingsItem::Timeout:
                        labels.push_back(kTimeouts[controller.timeout()].label);
                        break;
                    case SettingsItem::KeyLock:
                        labels.push_back(controller.keyLockEnabled() ? "Key lock: On"
                                                                     : "Key lock: Off");
                        break;
                    case SettingsItem::BatterySaver:
                        labels.push_back(kSaverLabels[static_cast<uint8_t>(controller.saver())]);
                        break;
                    case SettingsItem::Receptions:
                        labels.push_back("Rx list");
                        break;
                    case SettingsItem::Rics:
                        labels.push_back("RICs");
                        break;
                    case SettingsItem::ShowAll:
                        labels.push_back(controller.showAllSetting() ? "Show all RICs: On"
                                                                     : "Show all RICs: Off");
                        break;
                    case SettingsItem::Diagnostics:
                        labels.push_back("Diagnostics");
                        break;
                    case SettingsItem::Reboot:
                        labels.push_back("Reboot");
                        break;
                    case SettingsItem::StorageMode:
                        labels.push_back("Hibernate");
                        break;
                    case SettingsItem::German:
                        labels.push_back(controller.germanText() ? "German text: On"
                                                                 : "German text: Off");
                        break;
                    case SettingsItem::Theme:
                        themeLabel = std::string("Theme: ") + kThemes[controller.theme()].name;
                        labels.push_back(themeLabel.c_str());
                        break;
                    case SettingsItem::Owner:
                        ownerLabel = fitted(canvas(),
                                            controller.owner().empty()
                                                ? std::string("Owner: not set")
                                                : "Owner: " + controller.owner(),
                                            display_.width() - 6 * kMargin, 4);
                        labels.push_back(ownerLabel.c_str());
                        break;
                    case SettingsItem::Version:
                        labels.push_back(version.c_str());
                        break;
                }
            }
            drawMenu(labels, controller.settingsIndex(), notes);
            break;
        }
        case Screen::TimeZone: {
            drawBar("Time zone", controller, battery, diagnostics.clockNow);
            std::vector<std::string> names;
            std::vector<std::string> offsets;
            for (uint8_t i = 0; i < timezone_rules::kZoneCount; ++i) {
                offsets.push_back(timezone_rules::offsetLabel(i));
                const int room = display_.width() - 3 * kMargin - 20 - 8 -
                                 canvas().textWidth(offsets.back().c_str(), 2);
                names.push_back(fitted(canvas(), zoneLabel(timezone_rules::zoneName(i)), room, 4));
            }
            std::vector<const char*> pointers;
            for (const std::string& name : names) pointers.push_back(name.c_str());
            drawMenu(pointers, controller.timeZone(), offsets);
            break;
        }
        case Screen::Brightness:
            drawBar("Brightness", controller, battery, diagnostics.clockNow);
            drawLevel(controller.brightness(), kMaxBrightness,
                      std::to_string(controller.brightness()));
            break;
        case Screen::Info: {
            drawBar("Info", controller, battery, diagnostics.clockNow);
            const storage::Message* message = log_.find(controller.currentId());
            if (message != nullptr) drawInfo(*message);
            break;
        }
        case Screen::Led: {
            drawBar("LED colour", controller, battery, diagnostics.clockNow);
            std::vector<const char*> names;
            for (const LedColour& colour : kLedColours) names.push_back(colour.name);
            drawMenu(names, controller.ledColour());
            break;
        }
        case Screen::Volume:
            drawBar("Volume", controller, battery, diagnostics.clockNow);
            drawLevel(controller.volume(), kMaxVolume,
                      controller.volume() == 0U ? std::string("Off")
                                                : std::to_string(controller.volume()));
            break;
        case Screen::Ringtone: {
            drawBar("Ringtone", controller, battery, diagnostics.clockNow);
            std::vector<const char*> names;
            for (uint8_t i = 0; i < audio::kRingtoneCount; ++i) {
                names.push_back(audio::ringtone(i).name);
            }
            drawMenu(names, controller.ringtone());
            break;
        }
        case Screen::Diagnostics:
            drawBar("Diagnostics", controller, battery, diagnostics.clockNow);
            drawDiagnostics(diagnostics, battery, controller.diagnosticsTop(), nowMs);
            break;
    }

    if (buffered_) {
        frame_.pushSprite(0, 0);
    } else {
        canvas().endWrite();
    }
}

void Renderer::setTheme(uint8_t index) {
    accent_ = kThemes[index < kThemeCount ? index : kDefaultTheme].colour;
}

void Renderer::drawSmallIcon(const uint8_t* alpha, int x, int y, uint16_t color) {
    TFT_eSPI& target = canvas();
    for (int row = 0; row < icons::kHeight / 2; ++row) {
        for (int column = 0; column < icons::kWidth / 2; ++column) {
            unsigned sum = 0;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    sum += pgm_read_byte(
                        &alpha[(row * 2 + dy) * icons::kWidth + column * 2 + dx]);
                }
            }
            const uint8_t value = static_cast<uint8_t>(sum / 4U);
            if (value < 8U) continue;
            target.drawPixel(x + column, y + row, target.alphaBlend(value, color, kBackground));
        }
    }
}

void Renderer::showBoot(const std::string& owner) {
    const int centre = display_.width() / 2;
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);
    // Move up to make room for the owner.
    const int shift = owner.empty() ? 0 : 14;
    drawIcon(icons::kMail, centre - icons::kWidth / 2, 22 - shift, accent_);
    text("ESPAGER32", centre, 108 - shift, 4, kForeground, MC_DATUM);
    TFT_eSPI& target = canvas();
    target.setFreeFont(&FreeSans9pt7b);
    target.setTextDatum(MC_DATUM);
    target.setTextColor(kSubtle, kBackground);
    target.drawString((std::string("Version ") + kFirmwareVersion).c_str(), centre, 136 - shift, 1);
    target.setTextFont(1);
    if (!owner.empty()) {
        text(fitted(target, owner, display_.width() - 2 * kMargin, 4), centre, 150, 4, kForeground,
             MC_DATUM);
    }
    if (buffered_) frame_.pushSprite(0, 0);
}

void Renderer::showNotice(const char* title, const char* detail) {
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);
    text(title, display_.width() / 2, display_.height() / 2 - 16, 4, kForeground, MC_DATUM);
    text(detail, display_.width() / 2, display_.height() / 2 + 18, 2, accent_, MC_DATUM);
    if (buffered_) frame_.pushSprite(0, 0);
}

void Renderer::showRebooting() {
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);
    text("Rebooting...", display_.width() / 2, display_.height() / 2, 4, kForeground, MC_DATUM);
    if (buffered_) frame_.pushSprite(0, 0);
}

void Renderer::showPoweringOff() {
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);
    text("Powering off...", display_.width() / 2, display_.height() / 2 - 12, 4, kForeground,
         MC_DATUM);
    text("Press Back to wake", display_.width() / 2, display_.height() / 2 + 20, 2, kMuted,
         MC_DATUM);
    if (buffered_) frame_.pushSprite(0, 0);
}

}  // namespace ui
