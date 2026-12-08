#include <algorithm>

#include <unity.h>

#include "ui/controller.h"
#include "ui/text_layout.h"

using storage::MessageLog;
using ui::Action;
using ui::Controller;
using ui::Screen;

namespace {

struct NullStore : storage::Store {
    bool save(const storage::Message&) override { return true; }
    void remove(uint32_t) override {}
};

// Messages starting with "long" need three screens.
size_t pages(const storage::Message& message) { return message.text.find("long") == 0 ? 3U : 1U; }

// RIC 88 is personal. Group 1000 does not repeat, 2000 does, and 3000 is silent.
struct Fixture {
    NullStore store;
    MessageLog log{store};
    config::RicTable rics;
    Controller controller{log, rics, pages};
    uint32_t now = 0;

    Fixture() {
        rics.put(config::makeRic(88, false, "Alex"));
        rics.put(config::makeRic(1000, true, "Weather"));
        config::Ric urgent = config::makeRic(2000, true, "Urgent");
        urgent.remind = true;
        rics.put(urgent);
        config::Ric quiet = config::makeRic(3000, true, "Quiet");
        quiet.notify = false;
        rics.put(quiet);
        log.setPolicy(&rics);
    }
    uint32_t receive(const char* text, uint32_t ric = 88) {
        const uint32_t id = log.add(ric, 3, text, now);
        controller.onNewMessage(id, now);
        return id;
    }
    void send(int encoder, bool select, bool longSelect, bool back) {
        ui::InputEvents events;
        events.encoder = static_cast<int8_t>(encoder);
        events.select = select;
        events.longSelect = longSelect;
        events.back = back;
        controller.handle(events, now);
    }
    void turn(int amount) { send(amount, false, false, false); }
    void click() { send(0, true, false, false); }
    void hold() { send(0, false, true, false); }
    void back() { send(0, false, false, true); }
    void expect(Screen screen) {
        TEST_ASSERT_EQUAL(static_cast<int>(screen), static_cast<int>(controller.screen()));
    }
};

void test_home_wheel_stops_at_ends() {
    Fixture f;
    f.turn(-1);
    TEST_ASSERT_EQUAL_UINT8(0, f.controller.homeIndex());
    for (int i = 0; i < 10; ++i) f.turn(1);
    TEST_ASSERT_EQUAL_UINT8(4, f.controller.homeIndex());
}

void test_idle_page_is_shown_and_back_leaves_it_unread() {
    Fixture f;
    f.receive("one");
    const uint32_t second = f.receive("two");
    f.expect(Screen::NewPage);
    TEST_ASSERT_EQUAL_UINT32(second, f.controller.currentId());
    TEST_ASSERT_EQUAL_UINT32(2, f.controller.newCount());
    f.back();
    f.expect(Screen::Home);
    TEST_ASSERT_EQUAL_UINT32(2, f.log.count(false));
}

void test_new_page_can_be_marked_read() {
    Fixture f;
    f.receive("one");
    f.click();
    f.click();
    f.expect(Screen::Home);
    TEST_ASSERT_EQUAL_UINT32(1, f.log.count(true));
}

void test_busy_screen_gets_banner_that_expires() {
    Fixture f;
    f.turn(1);
    f.turn(1);
    f.click();
    f.expect(Screen::SettingsHome);
    const uint32_t id = f.receive("one");
    f.expect(Screen::SettingsHome);
    TEST_ASSERT_EQUAL_UINT32(id, f.controller.bannerId());
    f.controller.tick(Controller::kBannerMs);
    TEST_ASSERT_EQUAL_UINT32(0, f.controller.bannerId());
}

void test_viewing_does_not_mark_read_and_arrivals_keep_position() {
    Fixture f;
    const uint32_t older = f.receive("one");
    const uint32_t newer = f.receive("two");
    f.back();
    f.click();
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
    f.turn(1);
    f.receive("three");
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    TEST_ASSERT_EQUAL_UINT32(3, f.log.count(false));
}

void test_wheel_steps_through_long_message_first() {
    Fixture f;
    const uint32_t older = f.receive("long old");
    const uint32_t newer = f.receive("short");
    f.back();
    f.click();
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    f.turn(1);
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(2, f.controller.textPage());
    f.turn(-1);
    f.turn(-1);
    f.turn(-1);
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(0, f.controller.textPage());
}

// Inbox hold menu: unread/all, mark all read, delete read, delete all, cancel.
void choose(Fixture& f, int row) {
    f.hold();
    for (int i = 0; i < row; ++i) f.turn(1);
    f.click();
}

void test_marking_read_keeps_the_page_in_the_inbox() {
    Fixture f;
    f.receive("one");
    const uint32_t newer = f.receive("two");
    f.back();
    f.click();
    f.click();
    f.click();  // Mark read.
    f.expect(Screen::List);
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
    f.click();
    f.click();  // Mark unread.
    TEST_ASSERT_EQUAL_UINT32(2, f.log.count(false));
}

void test_unread_only_filter_moves_to_neighbour_and_can_be_removed() {
    Fixture f;
    const uint32_t older = f.receive("one");
    const uint32_t newer = f.receive("two");
    f.back();
    f.click();
    choose(f, 0);  // Unread only.
    TEST_ASSERT_TRUE(f.controller.scope().unreadOnly);
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
    f.click();
    f.click();  // Mark read.
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    f.click();
    f.click();
    TEST_ASSERT_EQUAL_UINT32(0, f.controller.currentId());
    choose(f, 0);  // Show all, from the empty list.
    TEST_ASSERT_FALSE(f.controller.scope().unreadOnly);
    TEST_ASSERT_NOT_EQUAL(0, f.controller.currentId());
}

void test_inbox_opens_at_newest_unread() {
    Fixture f;
    const uint32_t older = f.receive("one");
    const uint32_t newer = f.receive("two");
    f.log.setRead(newer, true);
    f.back();
    f.click();
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
}

void test_delete_single_message() {
    Fixture f;
    f.receive("one");
    f.back();
    f.click();
    f.click();
    f.turn(1);
    f.click();
    TEST_ASSERT_EQUAL_UINT32(0, f.log.count(false));
    f.expect(Screen::List);
}

void test_delete_all_needs_confirmation_and_spares_late_arrivals() {
    Fixture f;
    f.receive("one");
    f.back();
    f.click();
    choose(f, 3);  // Delete all.
    f.click();     // Default is no.
    TEST_ASSERT_EQUAL_UINT32(1, f.log.count(false));
    choose(f, 3);
    const uint32_t late = f.receive("late");
    f.turn(-1);
    f.click();
    TEST_ASSERT_EQUAL_UINT32(1, f.log.count(false));
    TEST_ASSERT_EQUAL_UINT32(late, f.controller.currentId());
}

void test_delete_read_keeps_unread_and_other_lists() {
    Fixture f;
    const uint32_t read = f.receive("one");
    const uint32_t unread = f.receive("two");
    const uint32_t group = f.receive("rain", 1000);
    f.log.setRead(read, true);
    f.log.setRead(group, true);
    f.back();
    f.click();
    choose(f, 2);  // Delete all read.
    f.turn(-1);
    f.click();
    TEST_ASSERT_NULL(f.log.find(read));
    TEST_ASSERT_NOT_NULL(f.log.find(unread));
    TEST_ASSERT_NOT_NULL(f.log.find(group));
}

void test_eviction_of_viewed_message_closes_its_menu() {
    Fixture f;
    for (int i = 0; i < 50; ++i) f.log.add(88, 3, std::to_string(i), 0);
    f.log.setRead(1, true);
    f.click();  // Inbox.
    for (int i = 0; i < 49; ++i) f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(1, f.controller.currentId());
    f.click();  // Menu for message 1.
    f.receive("push out");
    f.expect(Screen::List);
    TEST_ASSERT_EQUAL_UINT32(2, f.controller.currentId());
}

void test_power_off_needs_confirmation() {
    Fixture f;
    for (int i = 0; i < 4; ++i) f.turn(1);
    f.click();
    f.expect(Screen::Confirm);
    f.click();  // No is the default.
    f.expect(Screen::Home);
    TEST_ASSERT_FALSE(f.controller.takePowerOffRequest());
    f.click();
    f.turn(-1);
    f.click();
    TEST_ASSERT_TRUE(f.controller.takePowerOffRequest());
}

void test_wheel_browses_unread_from_new_page() {
    Fixture f;
    const uint32_t older = f.receive("one");
    f.back();
    const uint32_t newer = f.receive("two");
    f.expect(Screen::NewPage);
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    f.turn(-1);
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
}

void test_inbox_leaves_out_group_pages() {
    Fixture f;
    const uint32_t personal = f.receive("one");
    f.back();
    f.receive("rain", 1000);
    f.back();
    f.click();
    TEST_ASSERT_EQUAL_UINT32(personal, f.controller.currentId());
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(personal, f.controller.currentId());
}

void test_groups_open_one_group_and_back_returns_to_the_list() {
    Fixture f;
    f.receive("one");
    f.back();
    const uint32_t urgent = f.receive("fire", 2000);
    f.back();
    f.turn(1);
    f.click();
    f.expect(Screen::Groups);
    f.turn(1);  // Weather, then Urgent.
    f.click();
    f.expect(Screen::List);
    TEST_ASSERT_EQUAL_UINT32(urgent, f.controller.currentId());
    f.click();
    f.click();  // Mark read, as in the inbox.
    TEST_ASSERT_TRUE(f.log.find(urgent)->read);
    f.back();
    f.expect(Screen::Groups);
    f.back();
    f.expect(Screen::Home);
}

void test_new_group_page_browses_that_group() {
    Fixture f;
    f.receive("one");
    f.back();
    const uint32_t older = f.receive("rain", 1000);
    f.back();
    f.receive("two");
    f.back();
    const uint32_t newer = f.receive("sun", 1000);
    f.expect(Screen::NewPage);
    TEST_ASSERT_TRUE(f.controller.scope().group);
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    f.turn(1);
    TEST_ASSERT_EQUAL_UINT32(older, f.controller.currentId());
    f.turn(-1);
    TEST_ASSERT_EQUAL_UINT32(newer, f.controller.currentId());
}

void test_silent_page_is_stored_without_disturbing() {
    Fixture f;
    f.receive("psst", 3000);
    f.expect(Screen::Home);
    TEST_ASSERT_EQUAL_UINT32(1, f.log.count(false));
    TEST_ASSERT_FALSE(f.log.anyUnacknowledged());
    for (int i = 0; i < 3; ++i) f.turn(1);
    f.click();  // Screen off.
    f.receive("psst again", 3000);
    TEST_ASSERT_FALSE(f.controller.displayOn());
}

void test_only_chosen_rics_repeat() {
    Fixture f;
    f.receive("rain", 1000);
    f.receive("stranger", 77);
    TEST_ASSERT_FALSE(f.log.anyUnacknowledged());
    f.receive("fire", 2000);
    TEST_ASSERT_TRUE(f.log.anyUnacknowledged());
    f.back();
    TEST_ASSERT_FALSE(f.log.anyUnacknowledged());
}

void test_quiet_group_does_not_postpone_the_reminder() {
    Fixture f;
    f.receive("one");
    const uint32_t interval = ui::kReminders[ui::kDefaultReminder].ms;
    f.now = interval - 1;
    f.receive("rain", 1000);
    f.controller.tick(interval);
    TEST_ASSERT_TRUE(f.controller.takeReminder());
}

// Settings rows: eight choices, RICs, [show all,] diagnostics, reboot.
void turnMany(Fixture& f, int direction, int count);

// Open the settings group, then the row within it.
void openSetting(Fixture& f, ui::SettingsGroup group, int row) {
    f.turn(1);
    f.turn(1);
    f.click();
    f.expect(Screen::SettingsHome);
    const std::vector<ui::SettingsGroup> groups = f.controller.settingsGroups();
    turnMany(f, 1, static_cast<int>(std::find(groups.begin(), groups.end(), group) - groups.begin()));
    f.click();
    f.expect(Screen::Settings);
    turnMany(f, 1, row);
    f.click();
}

void test_reboot_needs_confirmation() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Power, 2);
    f.expect(Screen::Confirm);
    f.click();  // No is the default.
    f.expect(Screen::Settings);
    TEST_ASSERT_FALSE(f.controller.takeRebootRequest());
    f.click();
    f.turn(-1);
    f.click();
    TEST_ASSERT_TRUE(f.controller.takeRebootRequest());
}

void test_time_zone_is_chosen_from_a_list() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::General, 0);
    f.expect(Screen::TimeZone);
    TEST_ASSERT_EQUAL_UINT8(timezone_rules::kDefaultZone, f.controller.timeZone());
    f.turn(-1);  // Already at the first.
    TEST_ASSERT_EQUAL_UINT8(0, f.controller.timeZone());
    uint8_t london = 0;
    TEST_ASSERT_TRUE(timezone_rules::findZone("Europe/London", london));
    turnMany(f, 1, london);
    TEST_ASSERT_EQUAL_UINT8(london, f.controller.timeZone());
    f.click();
    f.expect(Screen::Settings);
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
    // DST cycles through its choices on the next row.
    f.turn(1);
    f.click();
    TEST_ASSERT_EQUAL_STRING("off", timezone_rules::kDstChoices[f.controller.dst()].value);
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
}

void test_storage_mode_needs_confirmation() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Power, 3);
    f.expect(Screen::Confirm);
    f.click();  // No is the default.
    f.expect(Screen::Settings);
    TEST_ASSERT_FALSE(f.controller.takeStorageRequest());
    f.click();
    f.turn(-1);
    f.click();
    TEST_ASSERT_TRUE(f.controller.takeStorageRequest());
    TEST_ASSERT_FALSE(f.controller.takeRebootRequest());
}

void test_show_all_exists_only_when_available() {
    Fixture normal;
    TEST_ASSERT_EQUAL_UINT32(5, normal.controller.settingsItems(ui::SettingsGroup::Info).size());
    normal.controller.setShowAll(true);
    TEST_ASSERT_FALSE(normal.controller.showAll());

    Fixture enabled;
    enabled.controller.setAllRicsAvailable(true);
    TEST_ASSERT_EQUAL_UINT32(6, enabled.controller.settingsItems(ui::SettingsGroup::Info).size());
    TEST_ASSERT_FALSE(enabled.controller.showAll());  // Off by default.
    openSetting(enabled, ui::SettingsGroup::Info, 4);
    TEST_ASSERT_TRUE(enabled.controller.showAll());
    TEST_ASSERT_TRUE(enabled.controller.takeSettingsSave());
}

void test_ric_list_scrolls_to_its_end() {
    Fixture f;
    for (uint32_t ric = 1; ric <= 4; ++ric) f.rics.put(config::makeRic(ric, false, "x"));
    openSetting(f, ui::SettingsGroup::Info, 2);
    f.expect(Screen::Rics);
    for (int i = 0; i < 10; ++i) f.turn(1);
    TEST_ASSERT_EQUAL_UINT8(8 - ui::kRicRows, f.controller.ricsTop());
    f.back();
    f.expect(Screen::Settings);
}

void test_changed_ric_list_closes_message_views() {
    Fixture f;
    f.receive("rain", 1000);
    f.expect(Screen::NewPage);
    f.controller.configChanged(false);
    f.expect(Screen::NewPage);
    f.controller.configChanged(true);
    f.expect(Screen::Home);
}

void test_volume_previews_and_saves_changes() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Sound, 0);
    f.expect(Screen::Volume);
    f.turn(1);  // Already at maximum.
    TEST_ASSERT_FALSE(f.controller.takeSoundPreview());
    f.turn(-1);
    TEST_ASSERT_TRUE(f.controller.takeSoundPreview());
    TEST_ASSERT_EQUAL_UINT8(9, f.controller.volume());
    TEST_ASSERT_FALSE(f.controller.takeSettingsSave());
    f.back();
    f.expect(Screen::Settings);
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
}

void test_ringtone_previews_and_saves_selection() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Sound, 2);
    f.expect(Screen::Ringtone);
    TEST_ASSERT_EQUAL_UINT8(audio::kDefaultRingtone, f.controller.ringtone());
    f.turn(-1);
    TEST_ASSERT_TRUE(f.controller.takeSoundPreview());
    TEST_ASSERT_EQUAL_STRING("Motorola", audio::ringtone(f.controller.ringtone()).name);
    f.click();
    f.expect(Screen::Settings);
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
}

void turnScreenOff(Fixture& f) {
    for (int i = 0; i < 3; ++i) f.turn(1);
    f.click();
}

void test_screen_off_without_lock_wakes_on_button_only() {
    Fixture f;
    f.controller.setKeyLockEnabled(false);
    turnScreenOff(f);
    TEST_ASSERT_FALSE(f.controller.displayOn());
    f.turn(1);
    TEST_ASSERT_FALSE(f.controller.displayOn());
    f.back();
    TEST_ASSERT_TRUE(f.controller.displayOn());
    TEST_ASSERT_FALSE(f.controller.unlockPrompt());
    TEST_ASSERT_EQUAL_UINT8(3, f.controller.homeIndex());
}

void turnMany(Fixture& f, int direction, int count) {
    for (int i = 0; i < count; ++i) f.turn(direction);
}

void unlockFromPrompt(Fixture& f, int first) {
    f.click();
    turnMany(f, first, 3);
    turnMany(f, -first, 6);
}

void test_unlock_needs_press_then_both_ends() {
    for (const int first : {1, -1}) {
        Fixture f;
        turnScreenOff(f);
        f.click();  // Wakes only.
        TEST_ASSERT_TRUE(f.controller.unlockPrompt());
        TEST_ASSERT_FALSE(f.controller.unlockSliding());
        f.click();
        TEST_ASSERT_TRUE(f.controller.unlockSliding());
        TEST_ASSERT_EQUAL_UINT8(3, f.controller.unlockDot());
        turnMany(f, first, 5);  // Stops at the end.
        TEST_ASSERT_EQUAL_UINT8(first > 0 ? 6 : 0, f.controller.unlockDot());
        turnMany(f, -first, 5);
        TEST_ASSERT_TRUE(f.controller.locked());
        f.turn(-first);
        TEST_ASSERT_FALSE(f.controller.locked());
        TEST_ASSERT_EQUAL_UINT8(3, f.controller.homeIndex());
    }
}

void test_turning_before_pressing_does_not_unlock() {
    Fixture f;
    turnScreenOff(f);
    f.back();
    TEST_ASSERT_TRUE(f.controller.unlockPrompt());
    turnMany(f, 1, 6);
    turnMany(f, -1, 6);
    TEST_ASSERT_TRUE(f.controller.locked());
}

void test_slow_unlock_resets_and_screen_turns_off() {
    Fixture f;
    turnScreenOff(f);
    f.click();
    f.click();
    turnMany(f, 1, 3);
    f.now = Controller::kUnlockMs;
    turnMany(f, -1, 6);
    TEST_ASSERT_TRUE(f.controller.locked());
    TEST_ASSERT_FALSE(f.controller.unlockSliding());
    f.controller.tick(f.now + Controller::kIdleOffMs);
    TEST_ASSERT_FALSE(f.controller.displayOn());
    TEST_ASSERT_TRUE(f.controller.locked());
}

void test_page_wakes_locked_screen_but_actions_need_unlock() {
    Fixture f;
    turnScreenOff(f);
    f.receive("one");
    TEST_ASSERT_TRUE(f.controller.displayOn());
    TEST_ASSERT_FALSE(f.controller.unlockPrompt());
    f.expect(Screen::NewPage);
    f.click();  // Shows the prompt instead of opening the menu.
    f.expect(Screen::NewPage);
    TEST_ASSERT_TRUE(f.controller.unlockPrompt());
    unlockFromPrompt(f, 1);
    TEST_ASSERT_FALSE(f.controller.locked());
    f.expect(Screen::NewPage);
    f.click();
    f.expect(Screen::Menu);
}

void test_inactivity_locks_and_returns_home() {
    Fixture f;
    f.turn(1);
    f.turn(1);
    f.click();
    const uint32_t timeout = ui::kTimeouts[ui::kDefaultTimeout].ms;
    f.controller.tick(timeout - 1);
    TEST_ASSERT_TRUE(f.controller.displayOn());
    f.controller.tick(timeout);
    TEST_ASSERT_FALSE(f.controller.displayOn());
    TEST_ASSERT_TRUE(f.controller.locked());
    f.expect(Screen::Home);
}

void test_auto_lock_can_be_disabled() {
    Fixture f;
    f.controller.setTimeout(0);
    f.controller.tick(100000000U);
    TEST_ASSERT_TRUE(f.controller.displayOn());
}

void test_untouched_page_turns_screen_off_again() {
    Fixture f;
    f.controller.setKeyLockEnabled(false);
    turnScreenOff(f);
    f.receive("one");
    f.controller.tick(Controller::kIdleOffMs);
    TEST_ASSERT_FALSE(f.controller.displayOn());
}

void test_settings_toggle_lock_and_choose_light() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Alerts, 0);
    f.expect(Screen::Led);
    TEST_ASSERT_EQUAL_UINT8(ui::kDefaultLedColour, f.controller.ledColour());
    f.turn(-1);
    TEST_ASSERT_TRUE(f.controller.takeLightPreview());
    f.click();
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
    f.expect(Screen::Settings);
    f.back();  // To the groups, then the Display group.
    f.expect(Screen::SettingsHome);
    f.turn(-1);
    f.click();
    turnMany(f, 1, 4);
    TEST_ASSERT_TRUE(f.controller.keyLockEnabled());
    f.click();
    TEST_ASSERT_FALSE(f.controller.keyLockEnabled());
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
    f.back();
    f.back();
    f.expect(Screen::Home);
}

const uint32_t kRemind = ui::kReminders[ui::kDefaultReminder].ms;

bool remindsAt(Fixture& f, uint32_t now) {
    f.controller.tick(now);
    return f.controller.takeReminder();
}

void test_unacknowledged_page_repeats_alert() {
    Fixture f;
    f.receive("one");
    TEST_ASSERT_FALSE(remindsAt(f, kRemind - 1));
    TEST_ASSERT_EQUAL_UINT32(1, f.controller.reminderRemaining(kRemind - 1));
    TEST_ASSERT_TRUE(remindsAt(f, kRemind));
    TEST_ASSERT_FALSE(remindsAt(f, kRemind + 1));
    TEST_ASSERT_TRUE(remindsAt(f, 2 * kRemind));
}

void test_screen_timeout_does_not_acknowledge() {
    Fixture f;
    f.receive("one");
    f.controller.tick(ui::kTimeouts[ui::kDefaultTimeout].ms);
    TEST_ASSERT_TRUE(f.log.anyUnacknowledged());
}

void test_back_cancel_and_mark_read_acknowledge() {
    Fixture back;
    back.receive("one");
    back.back();
    TEST_ASSERT_FALSE(back.log.anyUnacknowledged());
    TEST_ASSERT_EQUAL_UINT32(1, back.log.count(false));
    TEST_ASSERT_FALSE(remindsAt(back, kRemind));

    Fixture cancel;
    cancel.receive("one");
    cancel.click();
    turnMany(cancel, 1, 3);
    cancel.click();
    TEST_ASSERT_FALSE(cancel.log.anyUnacknowledged());

    Fixture read;
    read.receive("one");
    read.click();
    read.click();
    TEST_ASSERT_FALSE(read.log.anyUnacknowledged());
}

void test_unseen_page_keeps_alerting() {
    Fixture f;
    f.turn(1);
    f.turn(1);
    f.click();  // Settings: new pages are not shown.
    const uint32_t unseen = f.receive("one");
    f.back();
    f.receive("two");
    f.back();
    TEST_ASSERT_FALSE(f.log.find(unseen)->acknowledged);
}

void test_locked_back_does_not_acknowledge() {
    Fixture f;
    turnScreenOff(f);
    f.receive("one");
    f.back();
    TEST_ASSERT_TRUE(f.log.anyUnacknowledged());
}

void test_reminder_can_be_disabled() {
    Fixture f;
    f.controller.setReminder(0);
    f.receive("one");
    TEST_ASSERT_FALSE(remindsAt(f, 100000000U));
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, f.controller.reminderRemaining(0));
}

void test_battery_saver_cycles_through_levels() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Power, 0);
    TEST_ASSERT_EQUAL(static_cast<int>(ui::Saver::High), static_cast<int>(f.controller.saver()));
    f.click();
    TEST_ASSERT_EQUAL(static_cast<int>(ui::Saver::Off), static_cast<int>(f.controller.saver()));
    f.click();
    TEST_ASSERT_EQUAL(static_cast<int>(ui::Saver::Low), static_cast<int>(f.controller.saver()));
    f.click();
    TEST_ASSERT_EQUAL(static_cast<int>(ui::Saver::High), static_cast<int>(f.controller.saver()));
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
}

void test_info_returns_to_the_same_page_without_changing_it() {
    Fixture f;
    const uint32_t id = f.receive("one");
    f.click();
    f.turn(1);
    f.turn(1);
    f.click();
    f.expect(Screen::Info);
    f.turn(1);
    f.expect(Screen::Info);
    f.back();
    f.expect(Screen::NewPage);
    TEST_ASSERT_EQUAL_UINT32(id, f.controller.currentId());
    TEST_ASSERT_EQUAL_UINT32(1, f.log.count(false));
}

void test_wheel_is_ignored_until_it_pauses_after_unlock() {
    Fixture f;
    turnScreenOff(f);
    f.click();
    unlockFromPrompt(f, 1);
    TEST_ASSERT_FALSE(f.controller.locked());
    // Still turning: each detent restarts the pause.
    for (int i = 0; i < 4; ++i) {
        f.now += Controller::kSettleMs - 1;
        f.turn(-1);
    }
    TEST_ASSERT_EQUAL_UINT8(3, f.controller.homeIndex());
    f.now += Controller::kSettleMs;
    f.turn(-1);
    TEST_ASSERT_EQUAL_UINT8(2, f.controller.homeIndex());
}

void test_button_works_immediately_after_unlock() {
    Fixture f;
    turnScreenOff(f);
    f.click();
    unlockFromPrompt(f, 1);
    f.click();  // Screen off again.
    TEST_ASSERT_FALSE(f.controller.displayOn());
}

void test_wrap_breaks_words_and_newlines() {
    const auto measure = [](const std::string& text) { return static_cast<int>(text.size()); };
    const std::vector<std::string> lines = ui::wrapText("one two three\nabcdefghij", 7, measure);
    TEST_ASSERT_EQUAL_UINT32(4, lines.size());
    TEST_ASSERT_EQUAL_STRING("one two", lines[0].c_str());
    TEST_ASSERT_EQUAL_STRING("three", lines[1].c_str());
    TEST_ASSERT_EQUAL_STRING("abcdefg", lines[2].c_str());
    TEST_ASSERT_EQUAL_STRING("hij", lines[3].c_str());
}

void test_mute_silences_pages_but_not_priority_ones() {
    Fixture f;
    f.controller.setVolume(4);
    TEST_ASSERT_EQUAL_UINT8(4, f.controller.alertVolume(88));
    f.rics.setMuted(1000, true);
    TEST_ASSERT_EQUAL_UINT8(0, f.controller.alertVolume(1000));
    TEST_ASSERT_EQUAL_UINT8(4, f.controller.alertVolume(88));
    config::Ric vital = config::makeRic(3000, true, "Vital");
    vital.notify = false;
    vital.muted = true;
    vital.priority = true;
    f.rics.put(vital);
    f.controller.setMuted(true);
    TEST_ASSERT_EQUAL_UINT8(0, f.controller.alertVolume(88));
    TEST_ASSERT_EQUAL_UINT8(4, f.controller.alertVolume(3000));
    TEST_ASSERT_TRUE(f.rics.alerts(3000));
    f.controller.setVolume(0);
    TEST_ASSERT_EQUAL_UINT8(ui::kMaxVolume, f.controller.alertVolume(3000));
}

void test_repeat_alert_sounds_only_if_something_waiting_may() {
    Fixture f;
    f.controller.setVolume(4);
    f.controller.setMuted(true);
    f.receive("one");
    TEST_ASSERT_EQUAL_UINT8(0, f.controller.reminderVolume());
    config::Ric vital = config::makeRic(2000, true, "Vital");
    vital.remind = true;
    vital.priority = true;
    f.rics.put(vital);
    f.receive("two", 2000);
    TEST_ASSERT_EQUAL_UINT8(4, f.controller.reminderVolume());
}

void test_group_can_be_muted_from_its_options() {
    Fixture f;
    f.turn(1);
    f.click();  // Groups.
    f.click();  // The first group.
    f.hold();
    TEST_ASSERT_TRUE(f.controller.menu()[1] == Action::MuteGroup);
    f.turn(1);
    f.click();
    f.expect(Screen::List);
    TEST_ASSERT_TRUE(f.rics.find(1000)->muted);
    TEST_ASSERT_TRUE(f.controller.takeRicSave());
    TEST_ASSERT_FALSE(f.controller.takeRicSave());
    f.hold();
    TEST_ASSERT_TRUE(f.controller.menu()[1] == Action::UnmuteGroup);
}

void test_mute_is_toggled_in_settings() {
    Fixture f;
    openSetting(f, ui::SettingsGroup::Sound, 1);
    TEST_ASSERT_TRUE(f.controller.muted());
    TEST_ASSERT_TRUE(f.controller.takeSettingsSave());
}

void test_german_characters_are_spelt_out() {
    TEST_ASSERT_EQUAL_STRING("Aerger Oel Uebung aendern hoeren Tuer Strasse",
                             ui::germanText("[rger \\l ]bung {ndern h|ren T}r Stra~e").c_str());
}

void test_receptions_scroll_within_the_list() {
    Fixture f;
    f.controller.setReceptionCount(5);
    openSetting(f, ui::SettingsGroup::Info, 3);
    f.expect(Screen::Receptions);
    turnMany(f, 1, 10);
    TEST_ASSERT_EQUAL_UINT8(5 - ui::kReceptionRows, f.controller.receptionsTop());
    f.back();
    f.expect(Screen::Settings);
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_receptions_scroll_within_the_list);
    RUN_TEST(test_german_characters_are_spelt_out);
    RUN_TEST(test_mute_silences_pages_but_not_priority_ones);
    RUN_TEST(test_repeat_alert_sounds_only_if_something_waiting_may);
    RUN_TEST(test_group_can_be_muted_from_its_options);
    RUN_TEST(test_mute_is_toggled_in_settings);
    RUN_TEST(test_home_wheel_stops_at_ends);
    RUN_TEST(test_idle_page_is_shown_and_back_leaves_it_unread);
    RUN_TEST(test_new_page_can_be_marked_read);
    RUN_TEST(test_busy_screen_gets_banner_that_expires);
    RUN_TEST(test_viewing_does_not_mark_read_and_arrivals_keep_position);
    RUN_TEST(test_wheel_steps_through_long_message_first);
    RUN_TEST(test_marking_read_keeps_the_page_in_the_inbox);
    RUN_TEST(test_unread_only_filter_moves_to_neighbour_and_can_be_removed);
    RUN_TEST(test_inbox_opens_at_newest_unread);
    RUN_TEST(test_delete_single_message);
    RUN_TEST(test_delete_all_needs_confirmation_and_spares_late_arrivals);
    RUN_TEST(test_eviction_of_viewed_message_closes_its_menu);
    RUN_TEST(test_power_off_needs_confirmation);
    RUN_TEST(test_wheel_browses_unread_from_new_page);
    RUN_TEST(test_delete_read_keeps_unread_and_other_lists);
    RUN_TEST(test_inbox_leaves_out_group_pages);
    RUN_TEST(test_groups_open_one_group_and_back_returns_to_the_list);
    RUN_TEST(test_new_group_page_browses_that_group);
    RUN_TEST(test_silent_page_is_stored_without_disturbing);
    RUN_TEST(test_only_chosen_rics_repeat);
    RUN_TEST(test_quiet_group_does_not_postpone_the_reminder);
    RUN_TEST(test_reboot_needs_confirmation);
    RUN_TEST(test_storage_mode_needs_confirmation);
    RUN_TEST(test_time_zone_is_chosen_from_a_list);
    RUN_TEST(test_show_all_exists_only_when_available);
    RUN_TEST(test_ric_list_scrolls_to_its_end);
    RUN_TEST(test_changed_ric_list_closes_message_views);
    RUN_TEST(test_volume_previews_and_saves_changes);
    RUN_TEST(test_ringtone_previews_and_saves_selection);
    RUN_TEST(test_screen_off_without_lock_wakes_on_button_only);
    RUN_TEST(test_unlock_needs_press_then_both_ends);
    RUN_TEST(test_turning_before_pressing_does_not_unlock);
    RUN_TEST(test_slow_unlock_resets_and_screen_turns_off);
    RUN_TEST(test_page_wakes_locked_screen_but_actions_need_unlock);
    RUN_TEST(test_untouched_page_turns_screen_off_again);
    RUN_TEST(test_inactivity_locks_and_returns_home);
    RUN_TEST(test_auto_lock_can_be_disabled);
    RUN_TEST(test_settings_toggle_lock_and_choose_light);
    RUN_TEST(test_unacknowledged_page_repeats_alert);
    RUN_TEST(test_screen_timeout_does_not_acknowledge);
    RUN_TEST(test_back_cancel_and_mark_read_acknowledge);
    RUN_TEST(test_unseen_page_keeps_alerting);
    RUN_TEST(test_locked_back_does_not_acknowledge);
    RUN_TEST(test_reminder_can_be_disabled);
    RUN_TEST(test_battery_saver_cycles_through_levels);
    RUN_TEST(test_info_returns_to_the_same_page_without_changing_it);
    RUN_TEST(test_wheel_is_ignored_until_it_pauses_after_unlock);
    RUN_TEST(test_button_works_immediately_after_unlock);
    RUN_TEST(test_wrap_breaks_words_and_newlines);
    return UNITY_END();
}
