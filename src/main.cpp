#include <Arduino.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>
#include <sys/time.h>

#include "audio/beeper.h"
#include "board/battery.h"
#include "board/board.h"
#include "board/leds.h"
#include "board/nfc.h"
#include "board/pins.h"
#include "clock/time_page.h"
#include "power/light_sleep.h"
#include "radio/pocsag_receiver.h"
#include "storage/flash_store.h"
#include "storage/message_log.h"
#include "ui/controller.h"
#include "ui/input.h"
#include "ui/renderer.h"

// The radio is captured and decoded on core 0. This file's loop, which owns the
// display, storage, and UI, runs on core 1.

namespace {

constexpr uint32_t kStatsIntervalMs = 1000U;
constexpr uint32_t kBatteryIntervalMs = 5000U;
constexpr uint32_t kEarliestValidTime = 1704067200U;  // 2024-01-01.
constexpr const char* kSettingsNamespace = "pager";
constexpr const char* kVolumeKey = "volume";
constexpr const char* kRingtoneKey = "ringtone";
constexpr const char* kLedKey = "led";
constexpr const char* kKeyLockKey = "keylock";
constexpr uint32_t kSplashMs = 1500U;
constexpr const char* kTimeoutKey = "autolock";
constexpr const char* kSleepKey = "sleep";  // Replaced by the battery saver level.
constexpr const char* kSaverKey = "saver";
constexpr const char* kReminderKey = "remind";
constexpr const char* kBrightnessKey = "backlight";
constexpr const char* kPolarityKey = "inverted";
// How long the screen must have been off before sleeping.
constexpr uint32_t kSleepDelayMs = 500U;
// Wake this often while asleep to check on the radio.
constexpr uint32_t kSleepCheckMs = 30000U;

// Which time page set the clock. Survives deep sleep like the clock itself, and
// is cleared by any other restart so that a stale time is never shown.
enum class ClockSource : uint8_t { Unset, Utc, Local };
RTC_DATA_ATTR ClockSource clockSource = ClockSource::Unset;
RTC_DATA_ATTR uint32_t clockSetAt = 0;

TFT_eSPI display;
storage::FlashStore store;
storage::MessageLog messages(store);
ui::Renderer renderer(display, messages);
ui::Controller controller(messages, [](const storage::Message& message) {
    return renderer.pageCount(message);
});
ui::Input input;
radio::PocsagReceiver receiver;
audio::Beeper beeper;
board::PageLights lights;
Preferences settings;
board::BatteryStatus battery;
ui::Diagnostics diagnostics;
uint32_t lastStatsMs = 0;
uint32_t lastBatteryMs = 0;
uint32_t lastEdgeCount = 0;
uint32_t shownMinute = 0;
uint32_t pageHeardMs = 0;
bool pageHeard = false;
bool displayOn = true;
uint32_t screenOffSinceMs = 0;
uint64_t asleepMs = 0;
// POCSAG sends a one as the lower frequency, the opposite of the radio, so
// expect inverted until a received page shows otherwise.
bool signalInverted = true;

uint32_t clockNow() {
    const time_t now = time(nullptr);
    const bool valid =
        clockSource != ClockSource::Unset && now >= static_cast<time_t>(kEarliestValidTime);
    return valid ? static_cast<uint32_t>(now) : 0U;
}

void applyLedColour() {
    const ui::LedColour& colour = ui::kLedColours[controller.ledColour()];
    lights.setColour(colour.red, colour.green, colour.blue);
}

void updateAges() {
    const uint32_t now = clockNow();
    diagnostics.clockSetAge = now == 0U ? -1 : static_cast<int32_t>(now - clockSetAt);
    diagnostics.pageHeardAge =
        pageHeard ? static_cast<int32_t>((millis() - pageHeardMs) / 1000U) : -1;
}

// Set the clock from a time page. Returns false if this is an ordinary page.
bool handleTimePage(const pocsag::Page& page, const std::string& text) {
    const timepage::Source source = timepage::source(page.ric, page.function);
    uint32_t epoch = 0;
    if (source == timepage::Source::None || !timepage::parse(text, epoch)) return false;
    const bool local = source == timepage::Source::Local;
    // Prefer local time; use UTC only until local time has been received.
    if (local || clockSource != ClockSource::Local) {
        const timeval value = {static_cast<time_t>(epoch), 0};
        settimeofday(&value, nullptr);
        clockSource = local ? ClockSource::Local : ClockSource::Utc;
        clockSetAt = epoch;
        Serial.printf("Clock set from %s time page: %s\n", local ? "local" : "UTC", text.c_str());
    }
    return true;
}

// Both return true when something visible may have changed.
bool updateBattery(uint32_t now) {
    if (now - lastBatteryMs < kBatteryIntervalMs) return false;
    lastBatteryMs = now;
    const board::BatteryStatus latest = board::readBattery();
    const bool changed = latest.valid != battery.valid || latest.percent != battery.percent ||
                         latest.charging != battery.charging;
    battery = latest;
    return changed;
}

bool updateDiagnostics(uint32_t now) {
    const uint32_t elapsed = now - lastStatsMs;
    if (elapsed < kStatsIntervalMs) return false;
    lastStatsMs = now;
    updateAges();
    diagnostics.asleepPercent = static_cast<uint8_t>(asleepMs * 100U / (now == 0U ? 1U : now));
    diagnostics.usbHost = Serial.isPlugged();
    diagnostics.clockNow = clockNow();

    const uint32_t edges = receiver.edgeCount();
    diagnostics.edgesPerSecond = (edges - lastEdgeCount) * 1000U / elapsed;
    lastEdgeCount = edges;
    diagnostics.radioReady = receiver.ready();
    diagnostics.syncs = receiver.syncCount();
    diagnostics.overflows = receiver.edgeOverflowCount();
    diagnostics.droppedPages = receiver.droppedPageCount();
    diagnostics.failedWrites = messages.failedWrites();
    if (receiver.ready()) {
        diagnostics.rssiDbm = receiver.rssiDbm();
        diagnostics.marcState = receiver.marcState();
    }
    return controller.screen() == ui::Screen::Diagnostics;
}

void processPage(const pocsag::Page& page) {
    ++diagnostics.pages;
    pageHeard = true;
    pageHeardMs = millis();
    const std::string text = storage::messageText(page);
    if (handleTimePage(page, text)) {
        diagnostics.clockNow = clockNow();
        return;
    }
    const uint32_t id = messages.add(page.ric, page.function, text, millis(), clockNow(),
                                     page.correctedBits, page.uncorrectableCodewords);
    Serial.printf("POCSAG page: RIC=%lu function=%u%s text=\"%s\"\n",
                  static_cast<unsigned long>(page.ric), page.function,
                  id == 0U ? " (duplicate)" : "", text.c_str());
    if (id == 0U) return;
    beeper.play();
    lights.start(millis());
    controller.onNewMessage(id, millis());
}

void receivePages() {
    pocsag::Page page;
    while (receiver.take(page)) processPage(page);
}

void serviceAlerts() {
    beeper.update();
    lights.update(millis());
}

void learnPolarity() {
    const int8_t polarity = receiver.polarity();
    if (polarity < 0 || (polarity == 1) == signalInverted) return;
    signalInverted = polarity == 1;
    settings.putBool(kPolarityKey, signalInverted);
}

bool buttonHeld() {
    return digitalRead(board::kEncoderButton) == LOW || digitalRead(board::kBackButton) == LOW;
}

bool maySleep(uint32_t now) {
    // A computer on USB keeps the processor awake, so that logging and flashing
    // keep working.
    return !controller.displayOn() && controller.saver() != ui::Saver::Off && receiver.ready() &&
           now - screenOffSinceMs >= kSleepDelayMs && !Serial.isPlugged() && !beeper.playing() &&
           !lights.active() && !buttonHeld() && !controller.reminderDue(now);
}

void onSleepingPage(const pocsag::Page& page) {
    ++diagnostics.pagesAsleep;
    processPage(page);
}

void listenForPage() {
    ++diagnostics.radioWakes;
    if (!receiver.listen(onSleepingPage, serviceAlerts)) ++diagnostics.falseWakes;
}

// Light sleep until a button is pressed or something needs showing or sounding.
void sleepUntilNeeded() {
    const bool dutyCycle = controller.saver() == ui::Saver::High;
    learnPolarity();
    receiver.beginSleepListen(signalInverted, dutyCycle);
    receivePages();  // Any decoded while handing the radio over.
    while (!controller.displayOn() && !beeper.playing() && !lights.active() &&
           !controller.reminderDue(millis())) {
        // Wake for the repeating alert, or sooner to check on the radio.
        uint32_t limit = kSleepCheckMs;
        const uint32_t reminder = controller.reminderRemaining(millis());
        if (reminder < limit) limit = reminder;

        const uint32_t started = millis();
        ++diagnostics.sleeps;
        // GDO0 may already be high if a sync word arrived while preparing.
        const power::Wake wake = digitalRead(board::kCc1101Gdo0) == HIGH
                                     ? power::Wake::Radio
                                     : power::lightSleep(limit, dutyCycle);
        asleepMs += millis() - started;

        if (wake == power::Wake::Button) {
            input.ignoreHeld();
            controller.wake(millis());
        } else if (wake == power::Wake::Radio) {
            listenForPage();
        } else if (wake == power::Wake::Preamble) {
            ++diagnostics.preambleWakes;
            if (receiver.awaitSync(serviceAlerts)) {
                listenForPage();
            } else {
                receiver.restartSleepListen();
            }
        } else {
            if (limit == kSleepCheckMs) receiver.checkSleepListen();
            if (Serial.isPlugged()) break;
        }
    }
    receiver.endSleepListen();
    screenOffSinceMs = millis();
}

void powerOff() {
    renderer.showPoweringOff();
    delay(800);
    display.writecommand(0x28);  // DISPOFF
    display.writecommand(0x10);  // SLPIN
    delay(120);
    board::enterDeepSleep();
}

}  // namespace

void setup() {
    // Never let logging stall the UI. With USB connected but no program reading
    // it, the default timeout blocks each write for seconds.
    Serial.setTxBufferSize(2048);
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
    delay(150);

    const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
    diagnostics.wakeCause = board::wakeCauseName(wakeCause);
    Serial.printf("T-Embed POCSAG Receiver\nWake cause: %s (%d)\n", diagnostics.wakeCause,
                  static_cast<int>(wakeCause));

    board::begin();

    display.init();
    // Match Bruce's T-Embed-CC1101 panel startup sequence. This panel can miss
    // the first command immediately after initialization.
    display.setRotation(3);
    display.invertDisplay(true);
    display.setRotation(3);
    display.fillScreen(TFT_BLACK);

    if (!beeper.begin()) Serial.println("Warning: speaker initialisation failed");
    settings.begin(kSettingsNamespace);
    controller.setVolume(settings.getUChar(kVolumeKey, ui::kMaxVolume));
    beeper.setVolume(controller.volume());
    controller.setRingtone(settings.getUChar(kRingtoneKey, audio::kDefaultRingtone));
    beeper.setRingtone(controller.ringtone());
    controller.setLedColour(settings.getUChar(kLedKey, ui::kDefaultLedColour));
    controller.setKeyLockEnabled(settings.getBool(kKeyLockKey, true));
    if (!lights.begin()) Serial.println("Warning: LED initialisation failed");
    applyLedColour();
    controller.setTimeout(settings.getUChar(kTimeoutKey, ui::kDefaultTimeout));
    controller.setReminder(settings.getUChar(kReminderKey, ui::kDefaultReminder));
    controller.setBrightness(settings.getUChar(kBrightnessKey, ui::kDefaultBrightness));
    board::setBrightness(controller.brightness());
    const uint8_t saver = settings.getBool(kSleepKey, true) ? 1U : 0U;
    controller.setSaver(settings.getUChar(kSaverKey, saver));
    signalInverted = settings.getBool(kPolarityKey, true);
    power::prepare();
    diagnostics.clockNow = clockNow();
    board::beginBattery();
    const board::NfcPowerDown nfc = board::powerDownNfc();
    Serial.printf("NFC: %s before power-down, %s after\n",
                  nfc.respondedBefore ? "responding" : "silent",
                  nfc.respondsAfter ? "STILL RESPONDING" : "silent");
    battery = board::readBattery();

    diagnostics.storageReady = store.begin();
    if (!diagnostics.storageReady) Serial.println("Warning: message storage unavailable");
    messages.restore(store.load());

    renderer.begin();
    if (!input.begin()) Serial.println("Error: input task failed to start");

    diagnostics.radioReady = receiver.begin(display.getSPIinstance());
    diagnostics.partNumber = receiver.partNumber();
    diagnostics.version = receiver.version();
    Serial.printf("CC1101: %s, part 0x%02X, version 0x%02X, 438.800 MHz, %lu baud\n",
                  diagnostics.radioReady ? "ready" : "not found", receiver.partNumber(),
                  receiver.version(), static_cast<unsigned long>(radio::PocsagReceiver::kBaud));

    // Reception is already running; pages arriving now are queued.
    renderer.showBoot();
    board::setBacklight(true);
    beeper.play(audio::startupSound());
    const uint32_t splashStarted = millis();
    while (millis() - splashStarted < kSplashMs || beeper.playing()) {
        beeper.update();
        delay(2);
    }
    ui::InputEvents ignored;
    while (input.take(ignored)) {
    }
    controller.noteActivity(millis());
    controller.takeDirty();
    renderer.draw(controller, battery, diagnostics, millis());
    Serial.printf("CPU: %lu MHz\n", static_cast<unsigned long>(getCpuFrequencyMhz()));
    Serial.printf("Ready: %u unread, %u read, battery %d%%\n",
                  static_cast<unsigned>(messages.count(false)),
                  static_cast<unsigned>(messages.count(true)),
                  battery.valid ? battery.percent : -1);
}

void loop() {
    receivePages();
    ui::InputEvents events;
    while (input.take(events)) controller.handle(events, millis());
    if (controller.takePowerOffRequest()) powerOff();
    if (controller.takeSoundPreview()) {
        beeper.setVolume(controller.volume());
        beeper.setRingtone(controller.ringtone());
        beeper.play();
    }
    if (controller.takeLightPreview()) {
        applyLedColour();
        lights.start(millis());
    }
    if (controller.takeSettingsSave()) {
        applyLedColour();
        settings.putUChar(kVolumeKey, controller.volume());
        settings.putUChar(kRingtoneKey, controller.ringtone());
        settings.putUChar(kLedKey, controller.ledColour());
        settings.putBool(kKeyLockKey, controller.keyLockEnabled());
        settings.putUChar(kTimeoutKey, controller.timeout());
        settings.putUChar(kReminderKey, controller.reminder());
        settings.putUChar(kBrightnessKey, controller.brightness());
        settings.putUChar(kSaverKey, static_cast<uint8_t>(controller.saver()));
    }
    beeper.update();

    const uint32_t now = millis();
    controller.tick(now);
    if (controller.takeReminder()) {
        beeper.play();
        lights.start(now);
    }
    // Follow the brightness setting while it is being adjusted.
    static uint8_t brightness = 0;
    if (brightness != controller.brightness()) {
        brightness = controller.brightness();
        board::setBrightness(brightness);
    }
    lights.update(now);
    diagnostics.clockNow = clockNow();
    const uint32_t minute = diagnostics.clockNow / 60U;
    bool redraw = minute != shownMinute;
    shownMinute = minute;
    redraw |= updateBattery(now);
    redraw |= updateDiagnostics(now);
    redraw |= controller.takeDirty();
    // Nothing is drawn while the screen is off. Waking draws before lighting up.
    const bool wake = controller.displayOn() && !displayOn;
    if (!controller.displayOn()) {
        if (displayOn) {
            board::setBacklight(false);
            display.writecommand(0x28);  // DISPOFF
            display.writecommand(0x10);  // SLPIN
            screenOffSinceMs = millis();
        }
    } else if (redraw || wake || renderer.animating(controller)) {
        if (wake) {
            display.writecommand(0x11);  // SLPOUT
            delay(10);
        }
        renderer.draw(controller, battery, diagnostics, millis());
        if (wake) {
            display.writecommand(0x29);  // DISPON
            board::setBacklight(true);
        }
        beeper.update();
    }
    displayOn = controller.displayOn();

    learnPolarity();
    if (maySleep(millis())) {
        sleepUntilNeeded();
        return;
    }
    delay(2);
}
