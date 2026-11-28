#include "controller.h"

namespace ui {

bool Controller::takeDirty() {
    const bool result = dirty_;
    dirty_ = false;
    return result;
}

bool Controller::takePowerOffRequest() {
    const bool result = powerOff_;
    powerOff_ = false;
    return result;
}

bool Controller::takeSoundPreview() {
    const bool result = soundPreview_;
    soundPreview_ = false;
    return result;
}

bool Controller::takeLightPreview() {
    const bool result = lightPreview_;
    lightPreview_ = false;
    return result;
}

bool Controller::takeSettingsSave() {
    const bool result = settingsSave_;
    settingsSave_ = false;
    return result;
}

void Controller::noteSeen() {
    const bool viewing = screen_ == Screen::List || screen_ == Screen::NewPage;
    if (!viewing || !displayOn_ || locked_ || currentId_ == 0U) return;
    for (const uint32_t id : seen_) {
        if (id == currentId_) return;
    }
    seen_.push_back(currentId_);
}

void Controller::acknowledgeSeen() {
    for (const uint32_t id : seen_) log_.acknowledge(id);
    seen_.clear();
}

bool Controller::reminderDue(uint32_t nowMs) const {
    const uint32_t interval = kReminders[reminder_].ms;
    return interval != 0U && log_.anyUnacknowledged() && nowMs - alertedMs_ >= interval;
}

uint32_t Controller::reminderRemaining(uint32_t nowMs) const {
    const uint32_t interval = kReminders[reminder_].ms;
    if (interval == 0U || !log_.anyUnacknowledged()) return UINT32_MAX;
    const uint32_t elapsed = nowMs - alertedMs_;
    return elapsed >= interval ? 0U : interval - elapsed;
}

bool Controller::takeReminder() {
    const bool result = reminderPending_;
    reminderPending_ = false;
    return result;
}

void Controller::screenOff() {
    // Keep a sound or light setting changed before the screen timed out.
    const bool editing = screen_ == Screen::Volume || screen_ == Screen::Ringtone ||
                         screen_ == Screen::Led || screen_ == Screen::Brightness;
    if (editing) settingsSave_ = true;
    displayOn_ = false;
    locked_ = keyLockEnabled_;
    prompt_ = false;
    glance_ = false;
    sliding_ = false;
    settling_ = false;
}

void Controller::wake(uint32_t nowMs) {
    dirty_ = true;
    displayOn_ = true;
    activityMs_ = nowMs;
    prompt_ = locked_;
    sliding_ = false;
}

void Controller::handleLocked(const InputEvents& events, uint32_t nowMs) {
    activityMs_ = nowMs;
    if (!prompt_) {  // A page is showing: any input only brings up the prompt.
        prompt_ = true;
        sliding_ = false;
        return;
    }
    if (sliding_ && nowMs - unlockStartedMs_ >= kUnlockMs) sliding_ = false;

    // Press, then move the dot to one end and then the other.
    if (events.select || events.longSelect) {
        sliding_ = true;
        unlockDot_ = kUnlockDots / 2U;
        unlockEnd_ = -1;
        unlockStartedMs_ = nowMs;
    } else if (events.back) {
        sliding_ = false;
    } else if (sliding_ && events.encoder != 0) {
        int next = static_cast<int>(unlockDot_) + events.encoder;
        if (next < 0) next = 0;
        if (next >= kUnlockDots) next = kUnlockDots - 1;
        unlockDot_ = static_cast<uint8_t>(next);
        if (next != 0 && next != kUnlockDots - 1) return;
        if (unlockEnd_ < 0) {
            unlockEnd_ = static_cast<int8_t>(next);
        } else if (unlockEnd_ != next) {
            locked_ = false;
            prompt_ = false;
            sliding_ = false;
        }
    }
}

void Controller::handle(const InputEvents& events, uint32_t nowMs) {
    const bool button = events.select || events.longSelect || events.back;
    if (events.encoder == 0 && !button) return;
    if (!displayOn_) {
        if (button) wake(nowMs);  // Only a button wakes the screen.
        return;
    }
    dirty_ = true;
    if (locked_) {
        handleLocked(events, nowMs);
        if (!locked_) {
            settling_ = true;
            turnedMs_ = nowMs;
        }
        return;
    }
    if (settling_) {
        // Further detents of the same movement must not scroll what is revealed.
        if (!button && nowMs - turnedMs_ < kSettleMs) {
            turnedMs_ = nowMs;
            activityMs_ = nowMs;
            return;
        }
        settling_ = false;
    }
    activityMs_ = nowMs;
    glance_ = false;
    noteSeen();
    dispatch(events);
    noteSeen();
}

void Controller::dispatch(const InputEvents& events) {
    switch (screen_) {
        case Screen::Home:
            handleHome(events);
            break;
        case Screen::List:
            handleList(events);
            break;
        case Screen::NewPage:
            handleNewPage(events);
            break;
        case Screen::Menu:
            handleMenu(events);
            break;
        case Screen::Confirm:
            handleConfirm(events);
            break;
        case Screen::Settings:
            handleSettings(events);
            break;
        case Screen::Volume:
            handleVolume(events);
            break;
        case Screen::Ringtone:
            handleRingtone(events);
            break;
        case Screen::Led:
            handleLed(events);
            break;
        case Screen::Brightness:
            handleBrightness(events);
            break;
        case Screen::Info:
            if (events.back || events.select) screen_ = menuReturn_;
            break;
        case Screen::Diagnostics:
            if (events.encoder > 0 &&
                diagnosticsTop_ + kDiagnosticsVisible < kDiagnosticsLines) {
                ++diagnosticsTop_;
            }
            if (events.encoder < 0 && diagnosticsTop_ > 0U) --diagnosticsTop_;
            if (events.back) screen_ = Screen::Settings;
            break;
    }
}

void Controller::handleHome(const InputEvents& events) {
    if (events.encoder != 0) {
        int next = static_cast<int>(homeIndex_) + events.encoder;
        if (next < 0) next = 0;
        if (next >= kHomeItemCount) next = kHomeItemCount - 1;
        homeIndex_ = static_cast<uint8_t>(next);
    }
    if (!events.select) return;
    switch (static_cast<HomeItem>(homeIndex_)) {
        case HomeItem::Unread:
            openList(false);
            break;
        case HomeItem::Read:
            openList(true);
            break;
        case HomeItem::Settings:
            screen_ = Screen::Settings;
            settingsIndex_ = 0;
            break;
        case HomeItem::ScreenOff:
            screenOff();
            break;
        case HomeItem::PowerOff:
            menuReturn_ = Screen::Home;
            askConfirm(Action::PowerOff);
            break;
    }
}

void Controller::openList(bool read) {
    screen_ = Screen::List;
    listRead_ = read;
    currentId_ = 0;
    settleList(0);
}

size_t Controller::currentIndex() const {
    const std::vector<uint32_t> ids = log_.ids(listRead_);
    for (size_t index = 0; index < ids.size(); ++index) {
        if (ids[index] == currentId_) return index;
    }
    return 0;
}

void Controller::settleList(size_t preferredIndex) {
    const std::vector<uint32_t> ids = log_.ids(listRead_);
    for (const uint32_t id : ids) {
        if (id == currentId_) return;
    }
    textPage_ = 0;
    if (ids.empty()) {
        currentId_ = 0;
    } else {
        currentId_ = ids[preferredIndex < ids.size() ? preferredIndex : ids.size() - 1U];
    }
}

void Controller::browse(int direction) {
    const storage::Message* message = log_.find(currentId_);
    if (message == nullptr || direction == 0) return;
    const std::vector<uint32_t> ids = log_.ids(listRead_);
    const size_t index = currentIndex();
    if (direction > 0) {
        if (textPage_ + 1U < pageCount_(*message)) {
            ++textPage_;
        } else if (index + 1U < ids.size()) {
            currentId_ = ids[index + 1U];
            textPage_ = 0;
        }
    } else if (textPage_ > 0U) {
        --textPage_;
    } else if (index > 0U) {
        currentId_ = ids[index - 1U];
        const size_t pages = pageCount_(*log_.find(currentId_));
        textPage_ = pages > 0U ? pages - 1U : 0U;
    }
}

void Controller::handleList(const InputEvents& events) {
    if (events.back) {
        acknowledgeSeen();
        goHome();
        return;
    }
    if (log_.find(currentId_) == nullptr) return;
    browse(events.encoder);

    if (events.longSelect) {
        if (listRead_) {
            openMenu({Action::AskDeleteAll, Action::Cancel});
        } else {
            openMenu({Action::MarkAllRead, Action::AskDeleteAll, Action::Cancel});
        }
    } else if (events.select) {
        openMenu({listRead_ ? Action::MarkUnread : Action::MarkRead, Action::Delete,
                  Action::Info, Action::Cancel});
    }
}

void Controller::handleNewPage(const InputEvents& events) {
    if (events.back) {
        acknowledgeSeen();
        goHome();
        return;
    }
    browse(events.encoder);
    if (events.select) {
        openMenu({Action::MarkRead, Action::Delete, Action::Info, Action::Cancel});
    }
}

void Controller::openMenu(const std::vector<Action>& actions) {
    if (screen_ != Screen::Menu) {
        menuReturn_ = screen_;
        // Bulk actions must not touch pages that arrive while the menu is open.
        menuUpToId_ = log_.newestId();
    }
    screen_ = Screen::Menu;
    menu_ = actions;
    menuIndex_ = 0;
}

void Controller::handleMenu(const InputEvents& events) {
    if (events.back) {
        screen_ = menuReturn_;
        if (screen_ != Screen::Home) acknowledgeSeen();
        return;
    }
    if (events.encoder > 0 && menuIndex_ + 1U < menu_.size()) ++menuIndex_;
    if (events.encoder < 0 && menuIndex_ > 0U) --menuIndex_;
    if (events.select) perform(menu_[menuIndex_]);
}

void Controller::askConfirm(Action action) {
    screen_ = Screen::Confirm;
    confirmAction_ = action;
    confirmYes_ = false;  // No is the safe default.
}

void Controller::handleConfirm(const InputEvents& events) {
    if (events.back) {
        screen_ = menuReturn_;
        return;
    }
    // Yes is drawn on the left, No on the right.
    if (events.encoder != 0) confirmYes_ = events.encoder < 0;
    if (!events.select) return;
    if (confirmYes_) {
        perform(confirmAction_);
    } else {
        screen_ = menuReturn_;
    }
}

void Controller::handleSettings(const InputEvents& events) {
    if (events.back) {
        goHome();
        return;
    }
    if (events.encoder > 0 && settingsIndex_ + 1U < kSettingsItemCount) ++settingsIndex_;
    if (events.encoder < 0 && settingsIndex_ > 0U) --settingsIndex_;
    if (!events.select) return;
    switch (static_cast<SettingsItem>(settingsIndex_)) {
        case SettingsItem::Volume:
            screen_ = Screen::Volume;
            valueOnEntry_ = volume_;
            break;
        case SettingsItem::Ringtone:
            screen_ = Screen::Ringtone;
            valueOnEntry_ = ringtone_;
            break;
        case SettingsItem::Led:
            screen_ = Screen::Led;
            valueOnEntry_ = ledColour_;
            break;
        case SettingsItem::KeyLock:
            keyLockEnabled_ = !keyLockEnabled_;
            settingsSave_ = true;
            break;
        case SettingsItem::Reminder:
            reminder_ = static_cast<uint8_t>((reminder_ + 1U) % kReminderCount);
            settingsSave_ = true;
            break;
        case SettingsItem::Brightness:
            screen_ = Screen::Brightness;
            valueOnEntry_ = brightness_;
            break;
        case SettingsItem::Timeout:
            timeout_ = static_cast<uint8_t>((timeout_ + 1U) % kTimeoutCount);
            settingsSave_ = true;
            break;
        case SettingsItem::BatterySaver:
            saver_ = static_cast<Saver>((static_cast<uint8_t>(saver_) + 1U) % kSaverCount);
            settingsSave_ = true;
            break;
        case SettingsItem::Diagnostics:
            screen_ = Screen::Diagnostics;
            diagnosticsTop_ = 0;
            break;
    }
}

void Controller::handleVolume(const InputEvents& events) {
    const int next = static_cast<int>(volume_) + events.encoder;
    if (events.encoder != 0 && next >= 0 && next <= kMaxVolume) {
        volume_ = static_cast<uint8_t>(next);
        soundPreview_ = true;
    }
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        if (volume_ != valueOnEntry_) settingsSave_ = true;
    }
}

void Controller::handleRingtone(const InputEvents& events) {
    const int next = static_cast<int>(ringtone_) + events.encoder;
    if (events.encoder != 0 && next >= 0 && next < audio::kRingtoneCount) {
        ringtone_ = static_cast<uint8_t>(next);
        soundPreview_ = true;
    }
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        if (ringtone_ != valueOnEntry_) settingsSave_ = true;
    }
}

void Controller::handleLed(const InputEvents& events) {
    const int next = static_cast<int>(ledColour_) + events.encoder;
    if (events.encoder != 0 && next >= 0 && next < kLedColourCount) {
        ledColour_ = static_cast<uint8_t>(next);
        lightPreview_ = true;
    }
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        if (ledColour_ != valueOnEntry_) settingsSave_ = true;
    }
}

void Controller::handleBrightness(const InputEvents& events) {
    const int next = static_cast<int>(brightness_) + events.encoder;
    if (next >= 1 && next <= kMaxBrightness) brightness_ = static_cast<uint8_t>(next);
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        if (brightness_ != valueOnEntry_) settingsSave_ = true;
    }
}

void Controller::perform(Action action) {
    if (action == Action::AskDeleteAll) {
        askConfirm(Action::DeleteAll);
        return;
    }
    const size_t index = menuReturn_ == Screen::List ? currentIndex() : 0U;
    screen_ = menuReturn_;
    switch (action) {
        case Action::Info:
            screen_ = Screen::Info;
            return;
        case Action::MarkRead:
            log_.setRead(currentId_, true);
            break;
        case Action::MarkUnread:
            log_.setRead(currentId_, false);
            break;
        case Action::Delete:
            log_.remove(currentId_);
            break;
        case Action::MarkAllRead:
            log_.markAllRead(menuUpToId_);
            break;
        case Action::DeleteAll:
            log_.removeAll(listRead_, menuUpToId_);
            break;
        case Action::PowerOff:
            powerOff_ = true;
            return;
        case Action::Cancel:
            if (screen_ != Screen::Home) acknowledgeSeen();
            return;
        case Action::AskDeleteAll:
            return;
    }
    if (screen_ == Screen::NewPage) {
        goHome();
    } else if (screen_ == Screen::List) {
        settleList(index);
    }
}

void Controller::goHome() {
    screen_ = Screen::Home;
    newCount_ = 0;
    seen_.clear();
}

void Controller::onNewMessage(uint32_t id, uint32_t nowMs) {
    dirty_ = true;
    if (!displayOn_) {
        displayOn_ = true;
        glance_ = true;
        prompt_ = false;
    }
    // A page restarts the idle timer, and is shown unless unlocking is under way.
    activityMs_ = nowMs;
    alertedMs_ = nowMs;
    if (!sliding_) prompt_ = false;
    if (screen_ == Screen::Home || screen_ == Screen::NewPage) {
        // Idle: show the page immediately.
        screen_ = Screen::NewPage;
        listRead_ = false;
        currentId_ = id;
        textPage_ = 0;
        bannerId_ = 0;
        ++newCount_;
    } else {
        bannerId_ = id;
        bannerStartedMs_ = nowMs;
    }

    // Adding a message may have evicted the one on screen.
    const bool overlay =
        screen_ == Screen::Menu || screen_ == Screen::Confirm || screen_ == Screen::Info;
    const Screen view = overlay ? menuReturn_ : screen_;
    if (view == Screen::List) {
        if (log_.find(currentId_) == nullptr) {
            if (screen_ == Screen::Menu || screen_ == Screen::Info) screen_ = Screen::List;
            settleList(log_.kCapacity);
        } else if (currentId_ == 0U) {
            settleList(0);
        }
    } else if (view == Screen::NewPage && log_.find(currentId_) == nullptr) {
        goHome();
    }
}

void Controller::tick(uint32_t nowMs) {
    if (reminderDue(nowMs)) {
        alertedMs_ = nowMs;
        reminderPending_ = true;
    }
    if (sliding_ && nowMs - unlockStartedMs_ >= kUnlockMs) {
        sliding_ = false;
        dirty_ = true;
    }
    if (displayOn_) {
        if (locked_ || glance_) {
            if (nowMs - activityMs_ >= kIdleOffMs) {
                displayOn_ = false;
                prompt_ = false;
                glance_ = false;
                sliding_ = false;
                dirty_ = true;
            }
        } else if (kTimeouts[timeout_].ms != 0U &&
                   nowMs - activityMs_ >= kTimeouts[timeout_].ms) {
            screenOff();
            goHome();  // So that the next page is shown straight away.
            dirty_ = true;
        }
    }
    if (bannerId_ != 0U && nowMs - bannerStartedMs_ >= kBannerMs) {
        bannerId_ = 0;
        dirty_ = true;
    }
}

}  // namespace ui
