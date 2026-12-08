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

bool Controller::takeRebootRequest() {
    const bool result = reboot_;
    reboot_ = false;
    return result;
}

bool Controller::takeStorageRequest() {
    const bool result = storage_;
    storage_ = false;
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

uint8_t Controller::alertVolume(uint32_t ric) const {
    const config::Ric* entry = rics_.find(ric);
    // Priority pages sound even with the volume turned right down.
    if (entry != nullptr && entry->priority) return volume_ == 0U ? kMaxVolume : volume_;
    if (muted_ || (entry != nullptr && entry->muted)) return 0U;
    return volume_;
}

uint8_t Controller::reminderVolume() const {
    uint8_t loudest = 0;
    for (const storage::Message& message : log_.all()) {
        if (!log_.repeating(message)) continue;
        const uint8_t volume = alertVolume(message.ric);
        if (volume > loudest) loudest = volume;
    }
    return loudest;
}

bool Controller::takeRicSave() {
    const bool result = ricSave_;
    ricSave_ = false;
    return result;
}

bool Controller::takeReminder() {
    const bool result = reminderPending_;
    reminderPending_ = false;
    return result;
}

void Controller::screenOff() {
    // Keep a sound or light setting changed before the screen timed out.
    const bool editing = screen_ == Screen::Volume || screen_ == Screen::Ringtone ||
                         screen_ == Screen::Led || screen_ == Screen::Brightness ||
                         screen_ == Screen::TimeZone;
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
        case Screen::Groups:
            handleGroups(events);
            break;
        case Screen::Rics:
            handleRics(events);
            break;
        case Screen::Receptions:
            handleReceptions(events);
            break;
        case Screen::Rubrics:
            handleRubrics(events);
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
        case Screen::SettingsHome:
            handleSettingsHome(events);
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
        case Screen::TimeZone:
            handleTimeZone(events);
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
        case HomeItem::Inbox:
            openList(storage::Scope());
            break;
        case HomeItem::Groups:
            screen_ = Screen::Groups;
            groupIndex_ = 0;
            break;
        case HomeItem::Settings:
            screen_ = Screen::SettingsHome;
            settingsGroup_ = 0;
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

void Controller::openList(const storage::Scope& scope) {
    screen_ = Screen::List;
    scope_ = scope;
    textPage_ = 0;
    currentId_ = 0;
    for (const uint32_t id : log_.ids(scope_)) {
        if (!log_.find(id)->read) {
            currentId_ = id;
            break;
        }
    }
    settleList(0);
}

void Controller::leaveList() {
    const bool group = scope_.group;
    goHome();
    if (group) screen_ = Screen::Groups;
}

storage::Scope Controller::scopeFor(uint32_t ric) const {
    storage::Scope scope;
    scope.group = rics_.kind(ric) == storage::Kind::Group;
    if (scope.group) scope.ric = ric;
    return scope;
}

void Controller::handleGroups(const InputEvents& events) {
    if (events.back) {
        goHome();
        return;
    }
    const std::vector<config::Ric> groups = rics_.groups();
    if (groups.empty()) return;
    if (events.encoder > 0 && groupIndex_ + 1U < groups.size()) ++groupIndex_;
    if (events.encoder < 0 && groupIndex_ > 0U) --groupIndex_;
    if (!events.select) return;
    storage::Scope scope;
    scope.group = true;
    scope.ric = groups[groupIndex_].ric;
    openList(scope);
}

void Controller::handleRics(const InputEvents& events) {
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        return;
    }
    if (events.encoder > 0 && ricsTop_ + kRicRows < rics_.entries().size()) ++ricsTop_;
    if (events.encoder < 0 && ricsTop_ > 0U) --ricsTop_;
}

std::vector<uint8_t> Controller::rubricList() const {
    std::vector<uint8_t> list;
    const config::Rubrics* rubrics = rics_.rubrics();
    if (rubrics == nullptr) return list;
    for (uint8_t rubric = 1; rubric <= config::kMaxRubric; ++rubric) {
        if (rubrics->known(rubric)) list.push_back(rubric);
    }
    return list;
}

void Controller::handleRubrics(const InputEvents& events) {
    if (events.back) {
        screen_ = Screen::SettingsHome;
        return;
    }
    const std::vector<uint8_t> list = rubricList();
    if (events.encoder > 0 && rubricIndex_ + 1U < list.size()) ++rubricIndex_;
    if (events.encoder < 0 && rubricIndex_ > 0U) --rubricIndex_;
    // Pressing shows or hides it, unless the choice is locked.
    if (events.select && rubricIndex_ < list.size() &&
        rics_.rubrics()->toggle(list[rubricIndex_])) {
        settingsSave_ = true;
    }
}

void Controller::handleReceptions(const InputEvents& events) {
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        return;
    }
    if (events.encoder > 0 && receptionsTop_ + kReceptionRows < receptionCount_) ++receptionsTop_;
    if (events.encoder < 0 && receptionsTop_ > 0U) --receptionsTop_;
}

size_t Controller::currentIndex() const {
    const std::vector<uint32_t> ids = log_.ids(scope_);
    for (size_t index = 0; index < ids.size(); ++index) {
        if (ids[index] == currentId_) return index;
    }
    return 0;
}

void Controller::settleList(size_t preferredIndex) {
    const std::vector<uint32_t> ids = log_.ids(scope_);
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
    const std::vector<uint32_t> ids = log_.ids(scope_);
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
        leaveList();
        return;
    }
    // The list options stay available when nothing is left to show.
    if (events.longSelect) {
        std::vector<Action> actions = {
            scope_.unreadOnly ? Action::ShowAll : Action::ShowUnread, Action::MarkAllRead,
            Action::AskDeleteRead, Action::AskDeleteAll, Action::Cancel};
        // A priority group cannot be muted.
        const config::Ric* group = scope_.group ? rics_.find(scope_.ric) : nullptr;
        if (group != nullptr && !group->priority) {
            actions.insert(actions.begin() + 1,
                           group->muted ? Action::UnmuteGroup : Action::MuteGroup);
        }
        openMenu(actions);
        return;
    }
    const storage::Message* message = log_.find(currentId_);
    if (message == nullptr) return;
    browse(events.encoder);
    if (events.select) {
        message = log_.find(currentId_);
        openMenu({message->read ? Action::MarkUnread : Action::MarkRead, Action::Delete,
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
        if (screen_ == Screen::List || screen_ == Screen::NewPage) acknowledgeSeen();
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

std::vector<SettingsItem> Controller::settingsItems(SettingsGroup group) const {
    switch (group) {
        case SettingsGroup::General:
            return {SettingsItem::TimeZone, SettingsItem::Dst};
        case SettingsGroup::Sound:
            return {SettingsItem::Volume, SettingsItem::Mute, SettingsItem::Ringtone};
        case SettingsGroup::Display:
            return {SettingsItem::Brightness, SettingsItem::Theme, SettingsItem::German,
                    SettingsItem::Timeout, SettingsItem::KeyLock};
        case SettingsGroup::Alerts:
            return {SettingsItem::Led, SettingsItem::Reminder};
        case SettingsGroup::Power:
            return {SettingsItem::BatterySaver, SettingsItem::ChargeLights, SettingsItem::Reboot,
                    SettingsItem::StorageMode};
        case SettingsGroup::Info: {
            std::vector<SettingsItem> items = {SettingsItem::Owner, SettingsItem::Version,
                                               SettingsItem::Rics, SettingsItem::Receptions};
            if (allRicsAvailable_) items.push_back(SettingsItem::ShowAll);
            items.push_back(SettingsItem::Diagnostics);
            return items;
        }
        case SettingsGroup::Rubrics:
            return {};  // Opens the rubric list instead.
    }
    return {};
}

std::vector<SettingsItem> Controller::settingsItems() const {
    return settingsItems(currentSettingsGroup());
}

void Controller::handleSettingsHome(const InputEvents& events) {
    if (events.back) {
        goHome();
        return;
    }
    if (events.encoder != 0) {
        int next = static_cast<int>(settingsGroup_) + events.encoder;
        if (next < 0) next = 0;
        const int count = static_cast<int>(settingsGroups().size());
        if (next >= count) next = count - 1;
        settingsGroup_ = static_cast<uint8_t>(next);
    }
    if (events.select) {
        if (currentSettingsGroup() == SettingsGroup::Rubrics) {
            screen_ = Screen::Rubrics;
            rubricIndex_ = 0;
        } else {
            screen_ = Screen::Settings;
            settingsIndex_ = 0;
        }
    }
}

std::vector<SettingsGroup> Controller::settingsGroups() const {
    std::vector<SettingsGroup> groups;
    const config::Rubrics* rubrics = rics_.rubrics();
    const bool withRubrics = rubrics != nullptr && rubrics->enabled();
    for (uint8_t i = 0; i < kSettingsGroupCount; ++i) {
        const SettingsGroup group = static_cast<SettingsGroup>(i);
        if (group != SettingsGroup::Rubrics || withRubrics) groups.push_back(group);
    }
    return groups;
}

SettingsGroup Controller::currentSettingsGroup() const {
    const std::vector<SettingsGroup> groups = settingsGroups();
    return groups[settingsGroup_ < groups.size() ? settingsGroup_ : groups.size() - 1U];
}

void Controller::handleSettings(const InputEvents& events) {
    if (events.back) {
        screen_ = Screen::SettingsHome;
        return;
    }
    const std::vector<SettingsItem> items = settingsItems();
    if (events.encoder > 0 && settingsIndex_ + 1U < items.size()) ++settingsIndex_;
    if (events.encoder < 0 && settingsIndex_ > 0U) --settingsIndex_;
    if (!events.select) return;
    switch (items[settingsIndex_]) {
        case SettingsItem::Volume:
            screen_ = Screen::Volume;
            valueOnEntry_ = volume_;
            break;
        case SettingsItem::Mute:
            muted_ = !muted_;
            settingsSave_ = true;
            break;
        case SettingsItem::Ringtone:
            screen_ = Screen::Ringtone;
            valueOnEntry_ = ringtone_;
            break;
        case SettingsItem::Led:
            screen_ = Screen::Led;
            valueOnEntry_ = ledColour_;
            break;
        case SettingsItem::ChargeLights:
            chargeLights_ = !chargeLights_;
            settingsSave_ = true;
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
        case SettingsItem::Rics:
            screen_ = Screen::Rics;
            ricsTop_ = 0;
            break;
        case SettingsItem::Receptions:
            screen_ = Screen::Receptions;
            receptionsTop_ = 0;
            break;

        case SettingsItem::ShowAll:
            showAll_ = !showAll_;
            settingsSave_ = true;
            break;
        case SettingsItem::Diagnostics:
            screen_ = Screen::Diagnostics;
            diagnosticsTop_ = 0;
            break;
        case SettingsItem::Reboot:
            menuReturn_ = Screen::Settings;
            askConfirm(Action::Reboot);
            break;
        case SettingsItem::StorageMode:
            menuReturn_ = Screen::Settings;
            askConfirm(Action::StorageMode);
            break;
        case SettingsItem::German:
            germanText_ = !germanText_;
            settingsSave_ = true;
            dirty_ = true;
            break;
        case SettingsItem::Theme:
            theme_ = static_cast<uint8_t>((theme_ + 1U) % kThemeCount);
            settingsSave_ = true;
            break;
        case SettingsItem::TimeZone:
            screen_ = Screen::TimeZone;
            valueOnEntry_ = timeZone_;
            break;
        case SettingsItem::Dst:
            dst_ = static_cast<uint8_t>((dst_ + 1U) % timezone_rules::kDstChoiceCount);
            settingsSave_ = true;
            break;
        case SettingsItem::Owner:
        case SettingsItem::Version:
            break;
    }
}

void Controller::handleTimeZone(const InputEvents& events) {
    const int next = static_cast<int>(timeZone_) + events.encoder;
    if (events.encoder != 0 && next >= 0 && next < timezone_rules::kZoneCount) {
        timeZone_ = static_cast<uint8_t>(next);
    }
    if (events.back || events.select) {
        screen_ = Screen::Settings;
        if (timeZone_ != valueOnEntry_) settingsSave_ = true;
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
    if (action == Action::AskDeleteRead) {
        askConfirm(Action::DeleteRead);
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
        case Action::ShowUnread:
            scope_.unreadOnly = true;
            break;
        case Action::ShowAll:
            scope_.unreadOnly = false;
            break;
        case Action::MuteGroup:
        case Action::UnmuteGroup:
            rics_.setMuted(scope_.ric, action == Action::MuteGroup);
            ricSave_ = true;
            break;
        case Action::MarkAllRead:
            log_.markAllRead(scope_, menuUpToId_);
            break;
        case Action::DeleteRead:
            log_.removeAll(scope_, true, menuUpToId_);
            break;
        case Action::DeleteAll:
            log_.removeAll(scope_, false, menuUpToId_);
            break;
        case Action::PowerOff:
            powerOff_ = true;
            return;
        case Action::Reboot:
            reboot_ = true;
            return;
        case Action::StorageMode:
            storage_ = true;
            return;
        case Action::Cancel:
            if (screen_ == Screen::List || screen_ == Screen::NewPage) acknowledgeSeen();
            return;
        case Action::AskDeleteRead:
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
    scope_ = storage::Scope();
}

void Controller::configChanged(bool ricsChanged) {
    dirty_ = true;
    // Turning rubrics off removes their settings group.
    const size_t groups = settingsGroups().size();
    if (settingsGroup_ >= groups) settingsGroup_ = static_cast<uint8_t>(groups - 1U);
    if (!ricsChanged) return;
    switch (screen_) {
        case Screen::Groups:
        case Screen::List:
        case Screen::NewPage:
        case Screen::Menu:
        case Screen::Confirm:
        case Screen::Info:
        case Screen::Rics:
        case Screen::Rubrics:
        case Screen::Receptions:
            goHome();
            break;
        default:
            break;
    }
    bannerId_ = 0;
}

void Controller::messagesReplaced(uint32_t nowMs) {
    configChanged(true);  // Leave any screen showing the old messages.
    newCount_ = 0;
    alertedMs_ = nowMs;
}

void Controller::onNewMessage(uint32_t id, uint32_t nowMs) {
    const storage::Message* message = log_.find(id);
    if (message == nullptr) return;
    dirty_ = true;
    // A silent page is only stored: it leaves the screen and timers alone.
    if (rics_.alerts(message->ric)) {
        if (!displayOn_) {
            displayOn_ = true;
            glance_ = true;
            prompt_ = false;
        }
        // A page restarts the idle timer, and is shown unless unlocking is under way.
        activityMs_ = nowMs;
        if (log_.repeating(*message)) alertedMs_ = nowMs;
        if (!sliding_) prompt_ = false;
        if (screen_ == Screen::Home || screen_ == Screen::NewPage) {
            // Idle: show the page immediately.
            screen_ = Screen::NewPage;
            scope_ = scopeFor(message->ric);
            scope_.unreadOnly = true;
            currentId_ = id;
            textPage_ = 0;
            bannerId_ = 0;
            ++newCount_;
        } else {
            bannerId_ = id;
            bannerStartedMs_ = nowMs;
        }
    }

    // Adding a message may have evicted the one on screen.
    const bool overlay =
        screen_ == Screen::Menu || screen_ == Screen::Confirm || screen_ == Screen::Info;
    const Screen view = overlay ? menuReturn_ : screen_;
    if (view == Screen::List) {
        if (log_.find(currentId_) == nullptr) {
            if (currentId_ != 0U) {
                if (screen_ == Screen::Menu || screen_ == Screen::Info) screen_ = Screen::List;
                settleList(log_.kTotalCapacity);
            } else {
                settleList(0);
            }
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
