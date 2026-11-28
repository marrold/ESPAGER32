#include "renderer.h"

#include <math.h>

#include <algorithm>

#include "clock/time_page.h"
#include "icons.h"
#include "text_layout.h"

namespace ui {

namespace {

constexpr uint16_t kBackground = TFT_BLACK;
constexpr uint16_t kForeground = TFT_WHITE;
constexpr uint16_t kMuted = 0x8410;
constexpr uint16_t kAccent = 0x04FF;
constexpr uint16_t kBarBackground = 0x10A2;
constexpr uint16_t kSelectedBackground = 0x18E3;

constexpr int kBarHeight = 30;
constexpr int kMargin = 8;
// Message view positions, relative to the area below the menu bar.
constexpr int kBodyTop = 24;
constexpr int kBodyLineHeight = 26;
constexpr size_t kBodyLines = 4U;
constexpr uint8_t kBodyFont = 4U;
constexpr int kIconSpacing = 112;

const char* actionName(Action action, bool read) {
    switch (action) {
        case Action::MarkRead:
            return "Mark read";
        case Action::MarkUnread:
            return "Mark unread";
        case Action::Delete:
            return "Delete";
        case Action::Info:
            return "Info";
        case Action::MarkAllRead:
            return "Mark all read";
        case Action::AskDeleteAll:
            return read ? "Delete all read" : "Delete all unread";
        case Action::DeleteAll:
            return "Delete all";
        case Action::PowerOff:
            return "Power off";
        case Action::Cancel:
            return "Cancel";
    }
    return "";
}

const char* const kSaverLabels[kSaverCount] = {"Battery saver: Off", "Battery saver: Low",
                                               "Battery saver: High"};

std::string ricLabel(uint32_t ric) { return "RIC " + std::to_string(ric); }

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
    std::string body = message.text.empty() ? std::string("(tone only)") : message.text;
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

void Renderer::drawBattery(const board::BatteryStatus& battery, uint16_t background) {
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
}

void Renderer::drawBar(const std::string& title, const Controller& controller,
                       const board::BatteryStatus& battery, uint32_t clockNow) {
    const storage::Message* banner = log_.find(controller.bannerId());
    const uint16_t background = banner != nullptr ? kAccent : kBarBackground;
    canvas().fillRect(0, 0, display_.width(), kBarHeight, background);
    if (banner != nullptr) {
        barText("New page - " + ricLabel(banner->ric), kMargin, TFT_BLACK, background,
                ML_DATUM);
        return;
    }
    barText(title, kMargin, kForeground, background, ML_DATUM);
    barText(timepage::clockText(clockNow), display_.width() / 2, kForeground, background,
            MC_DATUM);
    drawBattery(battery, background);
}

void Renderer::drawIcon(const uint8_t* alpha, int x, int y, uint16_t color) {
    TFT_eSPI& target = canvas();
    for (int row = 0; row < icons::kSize; ++row) {
        for (int column = 0; column < icons::kSize; ++column) {
            const uint8_t value = pgm_read_byte(&alpha[row * icons::kSize + column]);
            const int px = x + column;
            if (value < 8U || px < 0 || px >= display_.width()) continue;
            target.drawPixel(px, y + row, target.alphaBlend(value, color, kBackground));
        }
    }
}

void Renderer::drawHome(const Controller& controller) {
    static const uint8_t* const kIcons[kHomeItemCount] = {
        icons::kMail, icons::kDrafts, icons::kSettings, icons::kSleep, icons::kPower};
    static const char* const kLabels[kHomeItemCount] = {"Unread", "Read", "Settings",
                                                        "Screen off", "Power off"};
    const int centre = display_.width() / 2;

    for (int i = 0; i < kHomeItemCount; ++i) {
        const int x = centre + static_cast<int>((i - homePosition_) * kIconSpacing) -
                      icons::kSize / 2;
        if (x <= -icons::kSize || x >= display_.width()) continue;
        const bool selected = i == controller.homeIndex();
        drawIcon(kIcons[i], x, 48, selected ? kAccent : kSelectedBackground + 0x3186);
        const size_t unread = log_.count(false);
        if (i == static_cast<int>(HomeItem::Unread) && unread > 0U) {
            canvas().fillCircle(x + icons::kSize - 2, 50, 11, TFT_RED);
            text(std::to_string(unread), x + icons::kSize - 2, 51, 2, kForeground, MC_DATUM);
        }
    }

    const int index = controller.homeIndex();
    text(kLabels[index], centre, 132, 4, kForeground, MC_DATUM);
    if (index > 0) text("<", kMargin, 132, 4, kMuted, ML_DATUM);
    if (index < kHomeItemCount - 1) {
        text(">", display_.width() - kMargin, 132, 4, kMuted, MR_DATUM);
    }
    for (int i = 0; i < kHomeItemCount; ++i) {
        canvas().fillCircle(centre + (i * 16) - 32, 158, 3, i == index ? kAccent : kMuted);
    }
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

    target.setTextDatum(TL_DATUM);
    target.setTextColor(kAccent);
    target.drawString(ricLabel(message.ric).c_str(), kMargin, top + 4, 2);
    target.setTextDatum(TR_DATUM);
    target.drawString(timepage::dateTime(message.receivedAt).c_str(),
                      display_.width() - kMargin, top + 4, 2);
    // Position among the messages in the same list, newest first.
    const std::vector<uint32_t> ids = log_.ids(message.read);
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] != message.id) continue;
        const std::string position = std::to_string(i + 1U) + "/" + std::to_string(ids.size());
        target.setTextDatum(TC_DATUM);
        target.drawString(position.c_str(), display_.width() / 2, top + 4, 2);
    }

    if (lines.size() > kBodyLines) {
        const int x = display_.width() - 5;
        const int count = static_cast<int>(lines.size());
        const int thumb = std::max(12, bodyHeight * static_cast<int>(kBodyLines) / count);
        const int range = (count - static_cast<int>(kBodyLines)) * kBodyLineHeight;
        target.fillRect(x, bodyTop, 3, bodyHeight, kSelectedBackground);
        target.fillRect(x, bodyTop + (bodyHeight - thumb) * std::min(scroll, range) / range, 3,
                        thumb, kAccent);
    }
}

void Renderer::drawList(const Controller& controller, uint32_t elapsedMs) {
    const storage::Message* message = log_.find(controller.currentId());
    if (message == nullptr) {
        shownId_ = 0;
        slide_ = 1.0f;
        text("No messages", display_.width() / 2, 96, 4, kMuted, MC_DATUM);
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
    char lines[7][64];
    const std::string received = timepage::fullDateTime(message.receivedAt);
    snprintf(lines[0], 64, "Received: %s",
             received.empty() ? "time unknown" : received.c_str());
    snprintf(lines[1], 64, "RIC: %lu", static_cast<unsigned long>(message.ric));
    static const char* const kTypes[] = {"numeric", "tone", "activation", "text"};
    snprintf(lines[2], 64, "Function: %u (%s)", message.function, kTypes[message.function & 3U]);
    snprintf(lines[3], 64, "Length: %u characters",
             static_cast<unsigned>(message.text.size()));
    snprintf(lines[4], 64, "Status: %s%s", message.read ? "read" : "unread",
             message.acknowledged ? "" : ", alert repeating");
    if (message.correctedBits == storage::kUnknownQuality) {
        snprintf(lines[5], 64, "Reception: not recorded");
    } else if (message.correctedBits == 0U && message.lostCodewords == 0U) {
        snprintf(lines[5], 64, "Reception: no errors");
    } else {
        snprintf(lines[5], 64, "Reception: %u bits fixed, %u words lost", message.correctedBits,
                 message.lostCodewords);
    }
    snprintf(lines[6], 64, "Message number: %lu", static_cast<unsigned long>(message.id));
    for (int i = 0; i < 7; ++i) {
        text(lines[i], kMargin, kBarHeight + 8 + i * 18, 2, kForeground);
    }
}

void Renderer::drawConfirm(const Controller& controller) {
    std::string question = "Power off?";
    if (controller.confirmAction() == Action::DeleteAll) {
        question = controller.viewingRead() ? "Delete all read?" : "Delete all unread?";
    }
    text(question, display_.width() / 2, 68, 4, kForeground, MC_DATUM);

    const char* const answers[] = {"Yes", "No"};
    for (int i = 0; i < 2; ++i) {
        const int x = 40 + i * 130;
        const bool active = controller.confirmYes() == (i == 0);
        if (active) {
            canvas().fillRoundRect(x, 100, 110, 42, 6, kAccent);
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
                               i < level ? kAccent : kSelectedBackground);
    }
    text("Turn to adjust, press to save", display_.width() / 2, 156, 2, kMuted, MC_DATUM);
}

void Renderer::drawMenu(const std::vector<const char*>& items, size_t selected) {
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
        text(items[i], 20, y + 16, 4, active ? kAccent : kForeground, ML_DATUM);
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
    drawIcon(icons::kLock, centre - icons::kSize / 2, kBarHeight + 6, kAccent);
    const bool sliding = controller.unlockSliding();
    const int reached = controller.unlockEndReached();
    const char* prompt = "Press to unlock";
    if (sliding) prompt = reached < 0 ? "Scroll to both ends" : "Now the other end";
    text(prompt, centre, 120, 4, kForeground, MC_DATUM);
    if (!sliding) return;
    for (int i = 0; i < kUnlockDots; ++i) {
        const int x = centre + (i - kUnlockDots / 2) * 36;
        if (i == controller.unlockDot()) {
            canvas().fillCircle(x, 150, 10, kAccent);
        } else if (i == reached) {
            canvas().fillCircle(x, 150, 7, TFT_GREEN);
        } else {
            const bool end = i == 0 || i == kUnlockDots - 1;
            canvas().drawCircle(x, 150, end ? 7 : 4, end ? kForeground : kMuted);
        }
    }
}

void Renderer::drawDiagnostics(const Diagnostics& d, const board::BatteryStatus& battery,
                               size_t top) {
    char lines[kDiagnosticsLines][64];
    const auto age = [](char* line, const char* label, int32_t seconds) {
        if (seconds < 0) {
            snprintf(line, 64, "%s: never", label);
        } else {
            snprintf(line, 64, "%s: %02ld:%02ld:%02ld ago", label,
                     static_cast<long>(seconds / 3600), static_cast<long>(seconds / 60 % 60),
                     static_cast<long>(seconds % 60));
        }
    };
    age(lines[0], "Clock set", d.clockSetAge);
    age(lines[1], "Last page heard", d.pageHeardAge);
    snprintf(lines[2], 64, "438.800 MHz  1200 baud");
    snprintf(lines[3], 64, "CC1101 %s  P%02X V%02X  State %02X",
             d.radioReady ? "OK" : "NOT FOUND", d.partNumber, d.version, d.marcState);
    snprintf(lines[4], 64, "RSSI %d dBm  Edges/s %lu", d.rssiDbm,
             static_cast<unsigned long>(d.edgesPerSecond));
    snprintf(lines[5], 64, "Syncs %lu  Pages %lu", static_cast<unsigned long>(d.syncs),
             static_cast<unsigned long>(d.pages));
    snprintf(lines[6], 64, "Edge overflow %lu  Dropped pages %lu",
             static_cast<unsigned long>(d.overflows),
             static_cast<unsigned long>(d.droppedPages));
    snprintf(lines[7], 64, "Storage %s  Failed writes %lu", d.storageReady ? "OK" : "FAILED",
             static_cast<unsigned long>(d.failedWrites));
    if (battery.valid) {
        snprintf(lines[8], 64, "Battery %u%%  %u mV  %d mA", battery.percent,
                 battery.millivolts, battery.milliamps);
    } else {
        snprintf(lines[8], 64, "Battery gauge not responding");
    }
    snprintf(lines[9], 64, "Wake: %s%s", d.wakeCause, d.usbHost ? "  USB: no sleep" : "");
    snprintf(lines[10], 64, "Sleeps %lu  Asleep %u%%  Preamble %lu",
             static_cast<unsigned long>(d.sleeps), d.asleepPercent,
             static_cast<unsigned long>(d.preambleWakes));
    snprintf(lines[11], 64, "Radio wakes %lu  false %lu  pages %lu",
             static_cast<unsigned long>(d.radioWakes),
             static_cast<unsigned long>(d.falseWakes),
             static_cast<unsigned long>(d.pagesAsleep));
    static const uint8_t kOrder[kDiagnosticsLines] = {0, 1, 10, 11, 2, 3, 4, 5, 6, 7, 8, 9};
    for (size_t row = 0; row < kDiagnosticsVisible && top + row < kDiagnosticsLines; ++row) {
        text(lines[kOrder[top + row]], kMargin, kBarHeight + 4 + static_cast<int>(row) * 16, 2,
             kForeground);
    }
}

void Renderer::draw(const Controller& controller, const board::BatteryStatus& battery,
                    const Diagnostics& diagnostics, uint32_t nowMs) {
    // Ease the carousel towards the selected item.
    const float target = controller.homeIndex();
    const uint32_t elapsed = nowMs - lastFrameMs_;
    lastFrameMs_ = nowMs;
    if (controller.screen() != Screen::Home || !buffered_) {
        homePosition_ = target;
    } else {
        const float step = 1.0f - expf(-static_cast<float>(elapsed < 40U ? elapsed : 40U) / 45.0f);
        homePosition_ += (target - homePosition_) * step;
        if (fabsf(target - homePosition_) < 0.02f) homePosition_ = target;
    }

    // Forget the shown message when leaving, so returning does not slide.
    if (controller.screen() != Screen::List && controller.screen() != Screen::NewPage) {
        shownId_ = 0;
        slide_ = 1.0f;
    }

    if (!buffered_) canvas().startWrite();
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);

    const std::string section = controller.viewingRead() ? "Read" : "Unread";
    if (controller.unlockPrompt()) {
        shownId_ = 0;
        slide_ = 1.0f;
        drawBar("Locked", controller, battery, diagnostics.clockNow);
        drawUnlock(controller);
    } else switch (controller.screen()) {
        case Screen::Home:
            drawBar(diagnostics.radioReady ? "Pager" : "RADIO ERROR", controller, battery, diagnostics.clockNow);
            drawHome(controller);
            break;
        case Screen::List: {
            const std::string title = section;
            drawBar(title, controller, battery, diagnostics.clockNow);
            drawList(controller, elapsed < 40U ? elapsed : 40U);
            break;
        }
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
            for (const Action action : controller.menu()) {
                items.push_back(actionName(action, controller.viewingRead()));
            }
            drawBar("Options", controller, battery, diagnostics.clockNow);
            drawMenu(items, controller.menuIndex());
            break;
        }
        case Screen::Confirm:
            drawBar("Confirm", controller, battery, diagnostics.clockNow);
            drawConfirm(controller);
            break;
        case Screen::Settings:
            drawBar("Settings", controller, battery, diagnostics.clockNow);
            drawMenu({"Volume", "Ring tone", "LED alert",
                      kReminders[controller.reminder()].label, "Brightness",
                      kTimeouts[controller.timeout()].label,
                      controller.keyLockEnabled() ? "Key lock: On" : "Key lock: Off",
                      kSaverLabels[static_cast<uint8_t>(controller.saver())], "Diagnostics"},
                     controller.settingsIndex());
            break;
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
            drawBar("LED alert", controller, battery, diagnostics.clockNow);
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
            drawBar("Ring tone", controller, battery, diagnostics.clockNow);
            std::vector<const char*> names;
            for (uint8_t i = 0; i < audio::kRingtoneCount; ++i) {
                names.push_back(audio::ringtone(i).name);
            }
            drawMenu(names, controller.ringtone());
            break;
        }
        case Screen::Diagnostics:
            drawBar("Diagnostics", controller, battery, diagnostics.clockNow);
            drawDiagnostics(diagnostics, battery, controller.diagnosticsTop());
            break;
    }

    if (buffered_) {
        frame_.pushSprite(0, 0);
    } else {
        canvas().endWrite();
    }
}

void Renderer::showBoot() {
    const int centre = display_.width() / 2;
    canvas().fillRect(0, 0, display_.width(), display_.height(), kBackground);
    drawIcon(icons::kMail, centre - icons::kSize / 2, 30, kAccent);
    text("POCSAG Pager", centre, 122, 4, kForeground, MC_DATUM);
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
