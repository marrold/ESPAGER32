#pragma once

#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <vector>

#include <string>

#include "themes.h"
#include "audio/ringtones.h"
#include "clock/time_zone.h"
#include "config/ric_table.h"
#include "events.h"
#include "led_colours.h"
#include "storage/message_log.h"

namespace ui {

enum class Screen {
    Home,
    Groups,
    List,
    NewPage,
    Menu,
    Confirm,
    SettingsHome,  // The settings groups, as icons.
    Settings,      // The settings in one group.
    Volume,
    Ringtone,
    Led,
    Brightness,
    TimeZone,
    Rics,
    Rubrics,
    Receptions,
    Info,
    Diagnostics,
};
// The groups the settings are split into, shown like the home menu.
// Rubrics is there only while rubrics are on, and opens the rubric list.
enum class SettingsGroup : uint8_t { General, Sound, Display, Rubrics, Alerts, Power, Info };
constexpr uint8_t kSettingsGroupCount = 7U;

enum class SettingsItem : uint8_t {
    Volume,
    Mute,
    Ringtone,
    Led,
    ChargeLights,
    Reminder,
    Brightness,
    Theme,
    German,
    Timeout,
    KeyLock,
    BatterySaver,
    Rics,
    Receptions,
    ShowAll,  // Only in builds that can receive unlisted RICs.
    Diagnostics,
    Reboot,
    StorageMode,
    TimeZone,
    Dst,
    Owner,    // Shows the owner; selecting it does nothing.
    Version,  // Shows the firmware version; selecting it does nothing.
};
// Rows of the RIC list that fit on screen.
constexpr uint8_t kRicRows = 1U;  // One RIC per page.
// Rows of the Rx list list that fit on screen.
constexpr uint8_t kReceptionRows = 4U;
constexpr uint8_t kMaxBrightness = 8U;
constexpr uint8_t kDefaultBrightness = 5U;
// A choice in a setting that cycles through values.
struct Interval {
    const char* label;
    const char* value;  // As used by the serial protocol.
    uint32_t ms;        // Zero is off.
};
// How often to repeat the alert while a page is unacknowledged.
constexpr Interval kReminders[] = {{"Reminder: Off", "off", 0},    {"Reminder: 1m", "1m", 60000},
                                   {"Reminder: 5m", "5m", 300000}, {"Reminder: 15m", "15m", 900000},
                                   {"Reminder: 30m", "30m", 1800000},
                                   {"Reminder: 1h", "1h", 3600000}};
constexpr uint8_t kReminderCount = sizeof(kReminders) / sizeof(kReminders[0]);
constexpr uint8_t kDefaultReminder = 3U;
// Off keeps the processor running. Low light sleeps with the radio listening
// continuously. High also lets the radio sleep between checks for a preamble.
enum class Saver : uint8_t { Off, Low, High };
constexpr uint8_t kSaverCount = 3U;
#if defined(ESPAGER32_RAIL_TEST) && ESPAGER32_RAIL_TEST
constexpr uint8_t kDiagnosticsLines = 31U;
#else
constexpr uint8_t kDiagnosticsLines = 29U;
#endif
// Idle time before the screen turns off (and locks) by itself.
constexpr Interval kTimeouts[] = {{"Timeout: Off", "off", 0},
                                  {"Timeout: 15s", "15s", 15000},
                                  {"Timeout: 30s", "30s", 30000},
                                  {"Timeout: 1m", "1m", 60000},
                                  {"Timeout: 5m", "5m", 300000}};
constexpr uint8_t kTimeoutCount = sizeof(kTimeouts) / sizeof(kTimeouts[0]);
constexpr uint8_t kDefaultTimeout = 2U;
// The unlock dot starts in the middle and must visit both ends.
constexpr uint8_t kUnlockDots = 7U;
constexpr uint8_t kDiagnosticsVisible = 5U;
constexpr uint8_t kMaxVolume = 10U;
enum class HomeItem : uint8_t { Inbox, Groups, Settings, ScreenOff, PowerOff };
constexpr uint8_t kHomeItemCount = 5U;

enum class Action : uint8_t {
    MarkRead,
    MarkUnread,
    Delete,
    Info,
    ShowUnread,
    ShowAll,
    MuteGroup,
    UnmuteGroup,
    MarkAllRead,
    AskDeleteRead,
    AskDeleteAll,
    DeleteRead,
    DeleteAll,
    PowerOff,
    Reboot,
    StorageMode,
    Cancel,
};

// Screen navigation and message actions, independent of the display hardware.
class Controller {
public:
    static constexpr uint32_t kBannerMs = 4000U;
    // The unlock sequence must be completed this soon after its first press.
    static constexpr uint32_t kUnlockMs = 6000U;
    // How long the screen stays on, untouched, while locked or after a page woke it.
    static constexpr uint32_t kIdleOffMs = 10000U;
    // After unlocking, the wheel is ignored until it has been still this long.
    static constexpr uint32_t kSettleMs = 400U;
    // Returns how many scroll positions a message body has.
    typedef std::function<size_t(const storage::Message&)> PageCounter;

    Controller(storage::MessageLog& log, config::RicTable& rics, PageCounter pageCount)
        : log_(log), rics_(rics), pageCount_(pageCount) {}

    void handle(const InputEvents& events, uint32_t nowMs);
    void onNewMessage(uint32_t id, uint32_t nowMs);
    void tick(uint32_t nowMs);
    // Settings were changed from outside the UI. A changed RIC list may move
    // messages, so any view of them is closed.
    void configChanged(bool ricsChanged);
    // The stored messages were replaced. Repeat alerts start their wait afresh.
    void messagesReplaced(uint32_t nowMs);

    Screen screen() const { return screen_; }
    uint8_t homeIndex() const { return homeIndex_; }
    // The messages being viewed.
    const storage::Scope& scope() const { return scope_; }
    size_t groupIndex() const { return groupIndex_; }
    uint8_t ricsTop() const { return ricsTop_; }
    uint8_t receptionsTop() const { return receptionsTop_; }
    // The rubrics listed for choosing, and the highlighted one.
    std::vector<uint8_t> rubricList() const;
    size_t rubricIndex() const { return rubricIndex_; }
    // How many receptions there are to scroll through.
    void setReceptionCount(size_t count) { receptionCount_ = count; }
    // The settings groups shown, in order: Rubrics only while rubrics are on.
    std::vector<SettingsGroup> settingsGroups() const;
    // The position of the highlighted one in that list, and which it is.
    uint8_t settingsGroup() const { return settingsGroup_; }
    SettingsGroup currentSettingsGroup() const;
    // The settings in the open group.
    std::vector<SettingsItem> settingsItems() const;
    std::vector<SettingsItem> settingsItems(SettingsGroup group) const;
    void setAllRicsAvailable(bool available) { allRicsAvailable_ = available; }
    // Whether pages to unlisted RICs are wanted.
    bool showAll() const { return allRicsAvailable_ && showAll_; }
    void setShowAll(bool enabled) { showAll_ = enabled; }
    bool showAllSetting() const { return showAll_; }
    uint32_t currentId() const { return currentId_; }
    size_t textPage() const { return textPage_; }
    const std::vector<Action>& menu() const { return menu_; }
    size_t menuIndex() const { return menuIndex_; }
    uint32_t newCount() const { return newCount_; }
    uint32_t bannerId() const { return bannerId_; }  // Zero when hidden.

    // On the confirmation screen: the action being confirmed and the highlighted answer.
    Action confirmAction() const { return confirmAction_; }
    bool confirmYes() const { return confirmYes_; }
    uint8_t settingsIndex() const { return settingsIndex_; }
    uint8_t volume() const { return volume_; }
    void setVolume(uint8_t volume) { volume_ = volume > kMaxVolume ? kMaxVolume : volume; }
    bool muted() const { return muted_; }
    void setMuted(bool muted) { muted_ = muted; }
    bool chargeLights() const { return chargeLights_; }
    bool germanText() const { return germanText_; }
    void setGermanText(bool on) { germanText_ = on; }
    // An index into timezone_rules::kZones.
    uint8_t timeZone() const { return timeZone_; }
    void setTimeZone(uint8_t index) {
        timeZone_ = index < timezone_rules::kZoneCount ? index : timezone_rules::kDefaultZone;
    }
    // An index into timezone_rules::kDstChoices.
    uint8_t dst() const { return dst_; }
    void setDst(uint8_t index) {
        dst_ = index < timezone_rules::kDstChoiceCount ? index : timezone_rules::kDefaultDst;
    }
    uint8_t theme() const { return theme_; }
    void setTheme(uint8_t index) { theme_ = index < kThemeCount ? index : kDefaultTheme; }
    const std::string& owner() const { return owner_; }
    void setOwner(const std::string& owner) { owner_ = owner; }
    void setChargeLights(bool on) { chargeLights_ = on; }
    // The volume at which a page to this RIC should sound, or zero if muted.
    uint8_t alertVolume(uint32_t ric) const;
    // The loudest of those waiting for a repeat alert.
    uint8_t reminderVolume() const;
    uint8_t ringtone() const { return ringtone_; }
    void setRingtone(uint8_t index) {
        ringtone_ = index < audio::kRingtoneCount ? index : audio::kDefaultRingtone;
    }
    uint8_t ledColour() const { return ledColour_; }
    void setLedColour(uint8_t index) {
        ledColour_ = index < kLedColourCount ? index : kDefaultLedColour;
    }
    bool keyLockEnabled() const { return keyLockEnabled_; }
    void setKeyLockEnabled(bool enabled) { keyLockEnabled_ = enabled; }
    uint8_t diagnosticsTop() const { return diagnosticsTop_; }

    bool displayOn() const { return displayOn_; }
    bool locked() const { return locked_; }
    bool unlockPrompt() const { return prompt_; }
    bool unlockSliding() const { return sliding_; }  // False while awaiting a press.
    uint8_t unlockDot() const { return unlockDot_; }
    int8_t unlockEndReached() const { return unlockEnd_; }  // First end visited, or -1.
    uint8_t timeout() const { return timeout_; }
    void setTimeout(uint8_t index) {
        timeout_ = index < kTimeoutCount ? index : kDefaultTimeout;
    }
    uint8_t reminder() const { return reminder_; }
    void setReminder(uint8_t index) {
        reminder_ = index < kReminderCount ? index : kDefaultReminder;
    }
    uint8_t brightness() const { return brightness_; }
    void setBrightness(uint8_t level) {
        brightness_ = level >= 1U && level <= kMaxBrightness ? level : kDefaultBrightness;
    }
    Saver saver() const { return saver_; }
    void setSaver(uint8_t value) {
        saver_ = value < kSaverCount ? static_cast<Saver>(value) : Saver::Low;
    }
    bool reminderDue(uint32_t nowMs) const;
    // Time until the next repeat, or UINT32_MAX if none is waiting.
    uint32_t reminderRemaining(uint32_t nowMs) const;
    // True once when the repeating alert should sound.
    bool takeReminder();
    // A button press that only turns the screen on.
    void wake(uint32_t nowMs);
    // Restart the idle timer, for example when start-up finishes.
    void noteActivity(uint32_t nowMs) { activityMs_ = nowMs; }

    // True once when the alert should be sounded or shown, or settings saved.
    bool takeSoundPreview();
    bool takeLightPreview();
    bool takeSettingsSave();
    // True once after the RIC list has been changed here.
    bool takeRicSave();

    // True once after anything visible has changed.
    bool takeDirty();
    bool takePowerOffRequest();
    bool takeRebootRequest();
    bool takeStorageRequest();

private:
    void handleHome(const InputEvents& events);
    void handleLocked(const InputEvents& events, uint32_t nowMs);
    void handleLed(const InputEvents& events);
    void handleBrightness(const InputEvents& events);
    void handleTimeZone(const InputEvents& events);
    void dispatch(const InputEvents& events);
    // Remember messages the user has had on screen, unlocked.
    void noteSeen();
    void acknowledgeSeen();
    void screenOff();
    void handleGroups(const InputEvents& events);
    void handleRics(const InputEvents& events);
    void handleReceptions(const InputEvents& events);
    void handleRubrics(const InputEvents& events);
    void handleList(const InputEvents& events);
    void handleNewPage(const InputEvents& events);
    void handleMenu(const InputEvents& events);
    void handleConfirm(const InputEvents& events);
    void handleSettingsHome(const InputEvents& events);
    void handleSettings(const InputEvents& events);
    void handleVolume(const InputEvents& events);
    void handleRingtone(const InputEvents& events);
    // Move through the current list, stepping through long messages first.
    void browse(int direction);
    void askConfirm(Action action);
    void openMenu(const std::vector<Action>& actions);
    void perform(Action action);
    void goHome();
    // Open a list at its newest unread message, or else its newest.
    void openList(const storage::Scope& scope);
    void leaveList();
    storage::Scope scopeFor(uint32_t ric) const;
    // Keep the current selection valid after messages change.
    void settleList(size_t preferredIndex);
    size_t currentIndex() const;

    storage::MessageLog& log_;
    config::RicTable& rics_;
    PageCounter pageCount_;
    Screen screen_ = Screen::Home;
    Screen menuReturn_ = Screen::Home;
    std::vector<Action> menu_;
    size_t menuIndex_ = 0;
    uint32_t menuUpToId_ = 0;
    uint8_t homeIndex_ = 0;
    storage::Scope scope_;
    size_t groupIndex_ = 0;
    uint8_t ricsTop_ = 0;
    uint8_t receptionsTop_ = 0;
    size_t rubricIndex_ = 0;
    size_t receptionCount_ = 0;
    bool allRicsAvailable_ = false;
    bool showAll_ = false;
    bool reboot_ = false;
    bool storage_ = false;
    uint32_t currentId_ = 0;
    size_t textPage_ = 0;
    uint32_t newCount_ = 0;
    uint32_t bannerId_ = 0;
    uint32_t bannerStartedMs_ = 0;
    bool dirty_ = true;
    bool powerOff_ = false;
    Action confirmAction_ = Action::Cancel;
    bool confirmYes_ = false;
    uint8_t settingsIndex_ = 0;
    uint8_t settingsGroup_ = 0;
    uint8_t volume_ = kMaxVolume;
    uint8_t ringtone_ = audio::kDefaultRingtone;
    uint8_t valueOnEntry_ = 0;
    bool soundPreview_ = false;
    bool settingsSave_ = false;
    bool muted_ = false;
    bool chargeLights_ = true;
    uint8_t theme_ = kDefaultTheme;
    bool germanText_ = false;
    uint8_t timeZone_ = timezone_rules::kDefaultZone;
    uint8_t dst_ = timezone_rules::kDefaultDst;
    std::string owner_;
    bool ricSave_ = false;
    bool lightPreview_ = false;
    uint8_t ledColour_ = kDefaultLedColour;
    uint8_t diagnosticsTop_ = 0;
    bool keyLockEnabled_ = true;
    bool displayOn_ = true;
    bool locked_ = false;
    bool prompt_ = false;
    bool settling_ = false;  // Ignoring the tail of the unlocking turn.
    uint32_t turnedMs_ = 0;
    bool glance_ = false;  // Woken by a page; turns off again if left alone.
    bool sliding_ = false;
    uint8_t unlockDot_ = kUnlockDots / 2U;
    int8_t unlockEnd_ = -1;
    uint8_t timeout_ = kDefaultTimeout;
    uint8_t reminder_ = kDefaultReminder;
    uint8_t brightness_ = kDefaultBrightness;
    Saver saver_ = Saver::Low;
    std::vector<uint32_t> seen_;
    uint32_t alertedMs_ = 0;
    bool reminderPending_ = false;
    uint32_t unlockStartedMs_ = 0;
    uint32_t activityMs_ = 0;
};

}  // namespace ui
