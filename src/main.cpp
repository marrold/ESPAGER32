#include <Arduino.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>
#include <sys/time.h>

#include "audio/beeper.h"
#include "version.h"
#include "board/battery.h"
#include "board/board.h"
#include "board/charger.h"
#include "board/leds.h"
#include "board/nfc.h"
#include "board/rail_test.h"
#include "board/pins.h"
#include "clock/time_page.h"
#include "config/protocol.h"
#include "config/settings.h"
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

constexpr const char* kBoardName = "t-embed-cc1101";
// Large enough for a whole configuration line.
constexpr size_t kSerialBuffer = config::kMaxLineLength + 512U;
// How long a serial reply may wait for the computer to read it.
constexpr uint32_t kReplyTimeoutMs = 200U;
constexpr uint32_t kClockKeptMagic = 0x45533332U;
// How long the storage mode instructions, and any refusal, stay on screen.
constexpr uint32_t kNoticeMs = 3000U;
// The supply should have gone this soon after disconnecting the battery.
constexpr uint32_t kPowerLossMs = 2000U;
// Fast enough for smooth drawing while the screen is on, and slow to save power
// while it is off. The peripheral bus stays at 80 MHz either way.
constexpr uint32_t kScreenOnCpuMhz = 240U;
constexpr uint32_t kScreenOffCpuMhz = 80U;  // As at start-up, in platformio.ini.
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
constexpr const char* kFrequencyKey = "freq";
constexpr const char* kShowAllKey = "showall";
constexpr const char* kRicsKey = "rics";
constexpr const char* kDedupeKey = "dedupe";
constexpr const char* kMuteKey = "mute";
constexpr const char* kChargeLightsKey = "chargeled";
constexpr const char* kThemeKey = "theme";
constexpr const char* kGermanKey = "german";
constexpr const char* kEventLogKey = "eventlog";
constexpr const char* kBaudKey = "baud";
constexpr const char* kRubricsKey = "rubrics";
constexpr const char* kRubricNamesKey = "rubricnames";
constexpr const char* kRubricNameRicKey = "rubricnameric";
constexpr const char* kRubricRicKey = "rubricric";
constexpr const char* kRubricSelectionKey = "rubricsel";
constexpr const char* kTimeZoneKey = "timezone";
constexpr const char* kDstKey = "dst";
constexpr const char* kOwnerKey = "owner";
constexpr const char* kPinKey = "pinhash";
constexpr const char* kPinFailuresKey = "pinfail";
// How long the screen must have been off before sleeping.
constexpr uint32_t kSleepDelayMs = 500U;
// Wake this often while asleep to check on the radio.
constexpr uint32_t kSleepCheckMs = 60000U;
// How often to look for external power while awake.
constexpr uint32_t kPowerCheckMs = 2000U;

// Whether a time page set the clock. Survives deep sleep like the clock itself,
// and is cleared by any other restart so that a stale time is never shown. The
// clock keeps UTC; Local is what versions before 0.7.6 kept, and is not trusted.
enum class ClockSource : uint8_t { Unset, Utc, Local };
RTC_DATA_ATTR ClockSource clockSource = ClockSource::Unset;
RTC_DATA_ATTR uint32_t clockSetAt = 0;
// A requested reboot keeps the clock: these survive it, unlike the above.
RTC_NOINIT_ATTR uint32_t keptMagic;
RTC_NOINIT_ATTR ClockSource keptSource;
RTC_NOINIT_ATTR uint32_t keptSetAt;

// Serial commands copy the whole configuration more than once; the default 8 KB
// was not enough.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

TFT_eSPI display;
storage::FlashStore store;
storage::MessageLog messages(store);
storage::FlashEventFile eventFile;
storage::EventLog events(eventFile);
config::Rubrics rubrics;
config::RicTable rics;
ui::Renderer renderer(display, messages, rics);
ui::Controller controller(messages, rics, [](const storage::Message& message) {
    return renderer.pageCount(message);
});
config::LineReader serialLines;
config::MessageTransfer messageTransfer(messages);
config::PinLock pinLock([]() {
    char salt[17];
    snprintf(salt, sizeof(salt), "%08lx%08lx", static_cast<unsigned long>(esp_random()),
             static_cast<unsigned long>(esp_random()));
    return std::string(salt);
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
uint32_t lastPowerCheckMs = 0;
bool externalPower = false;
uint32_t lastEdgeCount = 0;
uint32_t shownMinute = 0;
uint8_t dedupe = config::kDefaultDedupe;
uint32_t pageHeardMs = 0;
bool pageHeard = false;
bool displayOn = true;
uint32_t screenOffSinceMs = 0;
uint64_t asleepMs = 0;
// Battery current sampled while asleep, for the current battery saver level.
int64_t sleepCurrentSum = 0;  // Milliamps drawn, so positive.
uint32_t sleepCurrentSamples = 0;
ui::Saver sleepCurrentSaver = ui::Saver::Off;
// Timer wakes in a row with nothing else happening. The gauge filters its
// reading, so a sample is only taken once a receive or button press has passed.
uint8_t quietChecks = 0;
constexpr uint8_t kQuietChecksBeforeSample = 2U;
// POCSAG sends a one as the lower frequency, the opposite of the radio, so
// expect inverted until a received page shows otherwise.
bool signalInverted = true;

// UTC seconds, or zero if the clock is unset.
uint32_t clockUtc() {
    const time_t now = time(nullptr);
    const bool valid =
        clockSource == ClockSource::Utc && now >= static_cast<time_t>(kEarliestValidTime);
    return valid ? static_cast<uint32_t>(now) : 0U;
}

// Local wall-clock seconds, as shown and stored, or zero if the clock is unset.
uint32_t clockNow() {
    return timezone_rules::localTime(clockUtc(), controller.timeZone(), controller.dst());
}

void applyLedColour() {
    const ui::LedColour& colour = ui::kLedColours[controller.ledColour()];
    lights.setColour(colour.red, colour.green, colour.blue);
}

void updateAges() {
    const uint32_t now = clockUtc();
    diagnostics.clockSetAge = now == 0U ? -1 : static_cast<int32_t>(now - clockSetAt);
    diagnostics.pageHeardAge =
        pageHeard ? static_cast<int32_t>((millis() - pageHeardMs) / 1000U) : -1;
}

// Log lines must not be able to imitate a protocol reply.
std::string printable(const std::string& text) {
    std::string result = text;
    for (char& c : result) {
        if (static_cast<uint8_t>(c) < ' ') c = ' ';
    }
    return result;
}

// Set the clock from a time page. Returns false if this is an ordinary page.
bool handleTimePage(const pocsag::Page& page, const std::string& text) {
    const timepage::Source source = timepage::source(page.ric, page.function);
    uint32_t epoch = 0;
    if (source == timepage::Source::None ||
        !timepage::parse(text, timepage::format(page.ric), epoch)) {
        return false;
    }
    // DAPNET's local time is German time, so only UTC is used; the time zone
    // setting gives local time.
    if (source == timepage::Source::Local) {
        Serial.printf("Ignored local time page: %s\n", printable(text).c_str());
        return true;
    }
    const timeval value = {static_cast<time_t>(epoch), 0};
    settimeofday(&value, nullptr);
    clockSource = ClockSource::Utc;
    clockSetAt = epoch;
    Serial.printf("Clock set from UTC time page: %s\n", printable(text).c_str());
    return true;
}

// Sound the alert, unless this volume says it is muted.
void ring(uint8_t volume) {
    if (volume == 0U) return;
    beeper.setVolume(volume);
    beeper.play();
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

// The event log: nothing until the clock is set, then the boot time, the
// battery level, and changes worth a line (see storage::BatteryWatch).
bool eventLogOn = false;
bool eventLogStarted = false;
storage::BatteryWatch batteryWatch;
// The charger as last seen twice running, so that a loose plug is not logged
// over and over.
bool chargerSteady = false;
bool chargerSeen = false;
uint8_t chargerCount = 0;

void serviceEventLog() {
    if (externalPower == chargerSeen) {
        if (chargerCount < 2U) ++chargerCount;
    } else {
        chargerSeen = externalPower;
        chargerCount = 1;
    }
    if (chargerCount >= 2U) chargerSteady = chargerSeen;
    if (!eventLogOn || !diagnostics.storageReady) return;
    const uint32_t utc = clockUtc();
    if (utc == 0U) return;
    if (!eventLogStarted) {
        eventLogStarted = true;
        chargerSteady = externalPower;
        const uint32_t booted = utc - millis() / 1000U;
        events.add(booted, std::string("Booted (") + diagnostics.wakeCause + ")");
        events.add(utc, battery.valid ? batteryWatch.start(battery.percent, chargerSteady)
                                      : std::string("Battery unknown"));
        return;
    }
    if (!battery.valid) return;
    const std::string text = batteryWatch.update(battery.percent, chargerSteady);
    if (!text.empty()) events.add(utc, text);
}

void readPower() {
    lastPowerCheckMs = millis();
    bool present = false;
    externalPower = board::readExternalPower(present) && present;
    serviceEventLog();
}

void updatePower() {
    if (millis() - lastPowerCheckMs >= kPowerCheckMs) readPower();
}

// A charger or a computer. The second test still works if the charger cannot be
// read.
bool pluggedIn() {
    return externalPower || Serial.isPlugged();
}

bool updateDiagnostics(uint32_t now) {
    const uint32_t elapsed = now - lastStatsMs;
    if (elapsed < kStatsIntervalMs) return false;
    lastStatsMs = now;
    updateAges();
    diagnostics.asleepPercent = static_cast<uint8_t>(asleepMs * 100U / (now == 0U ? 1U : now));
    diagnostics.pluggedIn = pluggedIn();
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

// Add to the Rx list list, newest first.
void noteReception(const pocsag::Page& page, ui::Reception::Kind kind,
                   const std::string& transmitter = std::string()) {
    ui::Reception entry;
    entry.ric = page.ric;
    entry.transmitter = transmitter;
    entry.function = page.function;
    entry.rssiDbm = page.rssiDbm;
    entry.atMs = millis();
    entry.clock = clockNow();
    entry.kind = kind;
    std::vector<ui::Reception>& list = diagnostics.receptions;
    list.insert(list.begin(), entry);
    if (list.size() > ui::kMaxReceptions) list.pop_back();
    controller.setReceptionCount(list.size());
    if (controller.screen() == ui::Screen::Receptions) controller.configChanged(false);  // Redraw.
}

// List every rubric that has stored news.
void knowRubrics() {
    for (const storage::Message& message : messages.all()) {
        if (config::isRubricRic(message.ric)) rubrics.know(config::rubricOf(message.ric));
    }
}

// Store a DAPNET rubric name or news page. Returns false if this is not one, or
// rubrics are off, so that it is handled as an ordinary page.
bool handleRubricPage(const pocsag::Page& page, const std::string& text) {
    if (!rubrics.enabled()) return false;
    // Every rubric is available, so DAPNET's Skyper activation call is dropped.
    if (rics.find(page.ric) != nullptr &&
        config::isActivationCall(page.ric, page.function, text)) {
        Serial.printf("Ignored Skyper activation call to RIC %lu\n",
                      static_cast<unsigned long>(page.ric));
        noteReception(page, ui::Reception::Kind::Rubric);
        return true;
    }
    if (page.function != config::kRubricFunction) return false;
    uint8_t rubric = 0;
    if (page.ric == rubrics.nameRic()) {
        std::string name;
        if (!config::parseRubricName(text, rubric, name)) return false;
        const bool isNew = !rubrics.known(rubric);
        if (rubrics.setName(rubric, name)) {
            settings.putString(kRubricNamesKey, rubrics.encodeNames().c_str());
            Serial.printf("Rubric %u is named \"%s\"\n", rubric,
                          printable(rubrics.label(rubric)).c_str());
            controller.configChanged(false);  // Redraw the name.
        }
        if (isNew && controller.screen() == ui::Screen::Groups) controller.configChanged(false);
        noteReception(page, ui::Reception::Kind::Rubric);
        return true;
    }
    if (page.ric != rubrics.newsRic()) return false;
    uint8_t slot = 0;
    std::string news;
    if (!config::parseRubricNews(text, rubric, slot, news)) return false;
    if (rubrics.know(rubric)) {
        settings.putString(kRubricNamesKey, rubrics.encodeNames().c_str());
    }
    if (!rubrics.shown(rubric)) {
        Serial.printf("Rubric news for hidden rubric %u ignored\n", rubric);
        noteReception(page, ui::Reception::Kind::Rubric);
        return true;
    }
    // Silent: news is updated often, and stored without alerting.
    const uint32_t id = messages.add(config::rubricRic(rubric), page.function, news, millis(),
                                     clockNow(), page.correctedBits,
                                     page.uncorrectableCodewords, page.rssiDbm, slot);
    Serial.printf("Rubric news: rubric=%u news=%u%s text=\"%s\"\n", rubric, slot,
                  id == 0U ? " (unchanged)" : "", printable(news).c_str());
    noteReception(page, id == 0U ? ui::Reception::Kind::Repeat : ui::Reception::Kind::Rubric);
    if (id != 0U) controller.onNewMessage(id, millis());
    return true;
}

void processPage(const pocsag::Page& page) {
    ++diagnostics.pages;
    pageHeard = true;
    pageHeardMs = millis();
    const std::string text = storage::messageText(page);
    if (handleTimePage(page, text)) {
        diagnostics.clockNow = clockNow();
        noteReception(page, ui::Reception::Kind::Time);
        return;
    }
    if (handleRubricPage(page, text)) return;
    // A DAPNET transmitter naming itself goes in the Rx list, and only in the
    // inbox if RIC 8 is configured.
    std::string transmitter;
    if (config::parseTransmitterIdent(page.ric, page.function, text, transmitter)) {
        Serial.printf("Transmitter ident: \"%s\"\n", printable(transmitter).c_str());
    }
    const bool listed = rics.find(page.ric) != nullptr || controller.showAll();
    if (!transmitter.empty() && !listed) {
        noteReception(page, ui::Reception::Kind::Ident, transmitter);
        return;
    }
    // Time and rubric pages are handled above, whatever the filter says.
    if (!listed) {
        ++diagnostics.filteredPages;
        noteReception(page, ui::Reception::Kind::Unlisted);
        Serial.printf("Filtered page: RIC=%lu\n", static_cast<unsigned long>(page.ric));
        return;
    }
    const uint32_t id = messages.add(page.ric, page.function, text, millis(), clockNow(),
                                     page.correctedBits, page.uncorrectableCodewords,
                                     page.rssiDbm);
    Serial.printf("POCSAG page: RIC=%lu function=%u%s text=\"%s\"\n",
                  static_cast<unsigned long>(page.ric), page.function,
                  id == 0U ? " (duplicate)" : "", printable(text).c_str());
    noteReception(page, id == 0U ? ui::Reception::Kind::Repeat : ui::Reception::Kind::Stored,
                  transmitter);
    if (id == 0U) return;
    if (rics.alerts(page.ric)) {
        ring(controller.alertVolume(page.ric));
        lights.start(millis());
    }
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
    // External power keeps the processor awake. There is no battery to save, and
    // logging and flashing keep working.
    return !controller.displayOn() && controller.saver() != ui::Saver::Off && receiver.ready() &&
           now - screenOffSinceMs >= kSleepDelayMs && !pluggedIn() && !beeper.playing() &&
           !lights.busy() && !buttonHeld() && !controller.reminderDue(now);
}

void sampleSleepCurrent() {
    if (controller.saver() != sleepCurrentSaver) {
        sleepCurrentSaver = controller.saver();
        sleepCurrentSum = 0;
        sleepCurrentSamples = 0;
        diagnostics.sleepTenthsMa = 0;
    }
    if (quietChecks < kQuietChecksBeforeSample) return;
    int16_t milliamps = 0;
    if (!board::readAverageCurrent(milliamps) || milliamps >= 0) return;  // Charging.
    sleepCurrentSum += -milliamps;
    ++sleepCurrentSamples;
    const uint32_t tenths =
        static_cast<uint32_t>((sleepCurrentSum * 10 + sleepCurrentSamples / 2) / sleepCurrentSamples);
    diagnostics.sleepTenthsMa = tenths == 0U ? 1U : tenths;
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

        if (wake != power::Wake::Timer || limit != kSleepCheckMs) {
            quietChecks = 0;
        } else if (quietChecks < kQuietChecksBeforeSample) {
            ++quietChecks;
        }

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
            if (limit == kSleepCheckMs) {
                receiver.checkSleepListen();
                sampleSleepCurrent();
            }
            // A wall charger does not wake the pager, so look while logging.
            if (eventLogOn) {
                battery = board::readBattery();
                readPower();
            }
            if (Serial.isPlugged()) break;
        }
    }
    receiver.endSleepListen();
    quietChecks = 0;
    screenOffSinceMs = millis();
}

void powerOff() {
    renderer.showPoweringOff();
    lights.off();
    delay(800);
    display.writecommand(0x28);  // DISPOFF
    display.writecommand(0x10);  // SLPIN
    delay(120);
    board::enterDeepSleep();
}

config::Config currentConfig() {
    config::Config current;
    current.volume = controller.volume();
    current.ringtone = controller.ringtone();
    current.ledColour = controller.ledColour();
    current.reminder = controller.reminder();
    current.brightness = controller.brightness();
    current.timeout = controller.timeout();
    current.keyLock = controller.keyLockEnabled();
    current.saver = static_cast<uint8_t>(controller.saver());
    current.showAll = controller.showAllSetting();
    current.frequencyHz = receiver.frequency();
    current.dedupe = dedupe;
    current.mute = controller.muted();
    current.chargeLights = controller.chargeLights();
    current.theme = controller.theme();
    current.german = controller.germanText();
    current.eventLog = eventLogOn;
    current.baud = receiver.baud();
    current.rubrics = rubrics.enabled();
    current.rubricRic = rubrics.newsRic();
    current.rubricNameRic = rubrics.nameRic();
    current.rubricNames = rubrics.names();
    current.rubricSelection = rubrics.selection();
    current.timeZone = controller.timeZone();
    current.dst = controller.dst();
    current.owner = controller.owner();
    current.rics = rics;
    return current;
}

// Put a configuration into effect, apart from the RIC list.
void applyConfig(const config::Config& next) {
    controller.setVolume(next.volume);
    controller.setRingtone(next.ringtone);
    controller.setLedColour(next.ledColour);
    controller.setReminder(next.reminder);
    controller.setBrightness(next.brightness);
    controller.setTimeout(next.timeout);
    controller.setKeyLockEnabled(next.keyLock);
    controller.setSaver(next.saver);
    controller.setShowAll(next.showAll);
    controller.setMuted(next.mute);
    controller.setChargeLights(next.chargeLights);
    controller.setTheme(next.theme);
    controller.setGermanText(next.german);
    eventLogOn = next.eventLog;
    controller.setOwner(next.owner);
    renderer.setTheme(controller.theme());
    beeper.setVolume(controller.volume());
    beeper.setRingtone(controller.ringtone());
    applyLedColour();
    receiver.setFrequency(next.frequencyHz);
    receiver.setBaud(next.baud);
    rubrics.setEnabled(next.rubrics);
    rubrics.setNewsRic(next.rubricRic);
    rubrics.setNameRic(next.rubricNameRic);
    rubrics.setNames(next.rubricNames);
    rubrics.setSelection(next.rubricSelection);
    controller.setTimeZone(next.timeZone);
    controller.setDst(next.dst);
    diagnostics.clockNow = clockNow();
    diagnostics.baud = receiver.baud();
    dedupe = next.dedupe;
    messages.setDuplicateWindow(config::kDedupe[dedupe].ms);
    diagnostics.frequencyHz = receiver.frequency();
}

config::Config loadConfig() {
    config::Config saved;
    saved.volume = settings.getUChar(kVolumeKey, saved.volume);
    saved.ringtone = settings.getUChar(kRingtoneKey, saved.ringtone);
    saved.ledColour = settings.getUChar(kLedKey, saved.ledColour);
    saved.keyLock = settings.getBool(kKeyLockKey, saved.keyLock);
    saved.timeout = settings.getUChar(kTimeoutKey, saved.timeout);
    saved.reminder = settings.getUChar(kReminderKey, saved.reminder);
    saved.brightness = settings.getUChar(kBrightnessKey, saved.brightness);
    const uint8_t saver = settings.getBool(kSleepKey, true) ? 1U : 0U;
    saved.saver = settings.getUChar(kSaverKey, saver);
    saved.showAll = settings.getBool(kShowAllKey, false);
    saved.mute = settings.getBool(kMuteKey, false);
    saved.chargeLights = settings.getBool(kChargeLightsKey, true);
    saved.theme = settings.getUChar(kThemeKey, saved.theme);
    saved.german = settings.getBool(kGermanKey, false);
    saved.eventLog = settings.getBool(kEventLogKey, false);
    const uint32_t baud = settings.getUInt(kBaudKey, saved.baud);
    if (radio::validBaud(baud)) saved.baud = baud;
    saved.rubrics = settings.getBool(kRubricsKey, false);
    const uint32_t rubricNameRic = settings.getUInt(kRubricNameRicKey, saved.rubricNameRic);
    if (rubricNameRic >= config::kMinRic && rubricNameRic <= config::kMaxRic) {
        saved.rubricNameRic = rubricNameRic;
    }
    const uint32_t rubricRic = settings.getUInt(kRubricRicKey, saved.rubricRic);
    if (rubricRic >= config::kMinRic && rubricRic <= config::kMaxRic &&
        rubricRic != saved.rubricNameRic) {
        saved.rubricRic = rubricRic;
    }
    saved.rubricNames.decode(settings.getString(kRubricNamesKey, "").c_str());
    saved.rubricSelection.decode(settings.getString(kRubricSelectionKey, "").c_str());
    // Saved by name, so that the list can change.
    timezone_rules::findZone(settings.getString(kTimeZoneKey, "UTC").c_str(), saved.timeZone);
    timezone_rules::findDst(settings.getString(kDstKey, "auto").c_str(), saved.dst);
    const std::string owner = settings.getString(kOwnerKey, "").c_str();
    if (config::validOwner(owner)) saved.owner = owner;
    const uint32_t frequency = settings.getUInt(kFrequencyKey, saved.frequencyHz);
    // Kept even if invalid, so that setup() can refuse to start.
    saved.frequencyHz = frequency;
    const uint8_t savedDedupe = settings.getUChar(kDedupeKey, saved.dedupe);
    if (savedDedupe < config::kDedupeCount) saved.dedupe = savedDedupe;
    const size_t length = settings.isKey(kRicsKey) ? settings.getBytesLength(kRicsKey) : 0U;
    if (length > 0U) {
        std::string json(length, '\0');
        if (settings.getBytes(kRicsKey, &json[0], length) != length ||
            !config::decodeRics(json, saved.rics)) {
            Serial.println("Warning: saved RIC list is unreadable");
        }
    }
    return saved;
}

void saveSettings() {
    const config::Config current = currentConfig();
    settings.putUChar(kVolumeKey, current.volume);
    settings.putUChar(kRingtoneKey, current.ringtone);
    settings.putUChar(kLedKey, current.ledColour);
    settings.putBool(kKeyLockKey, current.keyLock);
    settings.putUChar(kTimeoutKey, current.timeout);
    settings.putUChar(kReminderKey, current.reminder);
    settings.putUChar(kBrightnessKey, current.brightness);
    settings.putUChar(kSaverKey, current.saver);
    settings.putBool(kShowAllKey, current.showAll);
    settings.putUInt(kFrequencyKey, current.frequencyHz);
    settings.putUChar(kDedupeKey, current.dedupe);
    settings.putBool(kMuteKey, current.mute);
    settings.putBool(kChargeLightsKey, current.chargeLights);
    settings.putUChar(kThemeKey, current.theme);
    settings.putBool(kGermanKey, current.german);
    settings.putBool(kEventLogKey, current.eventLog);
    settings.putUInt(kBaudKey, current.baud);
    settings.putBool(kRubricsKey, current.rubrics);
    settings.putUInt(kRubricRicKey, current.rubricRic);
    settings.putUInt(kRubricNameRicKey, current.rubricNameRic);
    settings.putString(kRubricNamesKey, current.rubricNames.encode().c_str());
    settings.putString(kRubricSelectionKey, current.rubricSelection.encode().c_str());
    settings.putString(kTimeZoneKey, timezone_rules::zoneName(current.timeZone));
    settings.putString(kDstKey, timezone_rules::kDstChoices[current.dst].value);
    settings.putString(kOwnerKey, current.owner.c_str());
}

// Save the RIC list after a change made on the pager.
void saveRics() {
    const std::string encoded = config::encodeRics(rics);
    if (settings.putBytes(kRicsKey, encoded.data(), encoded.size()) != encoded.size()) {
        Serial.println("Warning: could not save the RIC list");
    }
}

// Save and apply a configuration received over serial.
bool storeConfig(const config::Config& next) {
    if (!config::validFrequency(next.frequencyHz)) return false;
    const std::string encoded = config::encodeRics(next.rics);
    const bool ricsChanged = encoded != config::encodeRics(rics);
    // Turning rubrics on or off changes the groups too.
    const bool groupsChanged = ricsChanged || next.rubrics != rubrics.enabled() ||
                               next.rubricSelection != rubrics.selection() ||
                               next.rubricNames != rubrics.names();
    // Save the list first, so that a failure changes nothing.
    if (ricsChanged &&
        settings.putBytes(kRicsKey, encoded.data(), encoded.size()) != encoded.size()) {
        return false;
    }
    const config::RubricNames namesBefore = rubrics.names();
    rics = next.rics;
    applyConfig(next);
    saveSettings();
    // A forgotten rubric takes its news with it, or that news would bring it back.
    for (uint8_t rubric = 1; rubric <= config::kMaxRubric; ++rubric) {
        if (!namesBefore.known[rubric] || next.rubricNames.known[rubric]) continue;
        std::vector<uint32_t> ids;
        for (const storage::Message& message : messages.all()) {
            if (message.ric == config::rubricRic(rubric)) ids.push_back(message.id);
        }
        for (const uint32_t id : ids) messages.remove(id);
        if (!ids.empty()) {
            Serial.printf("Rubric %u forgotten, with %u news pages\n", rubric,
                          static_cast<unsigned>(ids.size()));
        }
    }
    controller.configChanged(groupsChanged);
    return true;
}

void reboot() {
    renderer.showRebooting();
    if (!controller.displayOn()) {
        display.writecommand(0x11);  // SLPOUT
        delay(10);
        renderer.showRebooting();
        display.writecommand(0x29);  // DISPON
        board::setBacklight(true);
    }
    keptSource = clockSource;
    keptSetAt = clockSetAt;
    keptMagic = kClockKeptMagic;
    Serial.println("Rebooting");
    delay(500);
    esp_restart();
}

// Disconnect the battery for long-term storage. Returns only if that was not
// possible.
void storageMode() {
    const char* title = "Hibernate failed";
    const char* detail = "The charger did not respond";
    bool external = false;
    if (board::readExternalPower(external)) {
        if (external) {
            // The charger cannot cut a supply that comes from USB.
            title = "Unplug USB first";
            detail = "Then choose Hibernate again";
        } else {
            renderer.showNotice("Hibernating", "To wake, connect USB");
            delay(kNoticeMs);
            if (board::enterShippingMode()) {
                delay(kPowerLossMs);
                // Still running, so something else is supplying power.
                board::cancelShippingMode();
                detail = "The power stayed on";
            }
        }
    }
    Serial.printf("%s: %s\n", title, detail);
    renderer.showNotice(title, detail);
    delay(kNoticeMs);
    ui::InputEvents ignored;
    while (input.take(ignored)) {
    }
    controller.noteActivity(millis());
    controller.configChanged(false);  // Redraw.
}

void serviceSerial() {
    while (Serial.available() > 0) {
        const config::LineReader::Result result =
            serialLines.add(static_cast<char>(Serial.read()));
        if (result == config::LineReader::Result::Pending) continue;

        config::Reply reply;
        if (result == config::LineReader::Result::TooLong) {
            reply.lines.push_back("ERR line too long");
        } else {
            const config::DeviceInfo device = {kFirmwareVersion, kBoardName,
                                               config::kAllRicsBuild, &rubrics};
            config::Config next = currentConfig();
            reply = config::handleCommand(serialLines.line(), next, device, &messageTransfer,
                                          &pinLock, millis(),
                                          diagnostics.storageReady ? &events : nullptr);
            if (reply.pinChanged) {
                settings.putString(kPinKey, pinLock.stored().c_str());
                settings.putUChar(kPinFailuresKey, pinLock.failures());
            }
            if (reply.messagesReplaced) {
                knowRubrics();
                controller.messagesReplaced(millis());
            }
            if (reply.changed && !storeConfig(next)) reply.lines.back() = "ERR could not save";
        }
        // Unlike logging, a reply was asked for, so wait for it to be read.
        Serial.setTxTimeoutMs(kReplyTimeoutMs);
        for (const std::string& line : reply.lines) {
            Serial.write(reinterpret_cast<const uint8_t*>(line.data()), line.size());
            Serial.write('\n');
        }
        Serial.setTxTimeoutMs(0);
        if (reply.reboot) reboot();
    }
}

// Refuse to start with a frequency the radio cannot use. Only the serial
// protocol runs, so that a valid one can be set, after which startup continues.
void requireValidFrequency() {
    if (config::validFrequency(receiver.frequency())) return;
    const std::string detail =
        config::formatFrequency(receiver.frequency()) + " MHz. Set another over USB";
    Serial.printf("Error: invalid frequency %s\n", detail.c_str());
    renderer.showNotice("Invalid frequency", detail.c_str());
    board::setBacklight(true);
    while (!config::validFrequency(receiver.frequency())) {
        serviceSerial();
        delay(10);
    }
}

}  // namespace

void setup() {
    // Never let logging stall the UI. With USB connected but no program reading
    // it, the default timeout blocks each write for seconds.
    Serial.setRxBufferSize(kSerialBuffer);
    Serial.setTxBufferSize(kSerialBuffer);
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);
    delay(150);

    const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
    diagnostics.wakeCause = board::wakeCauseName(wakeCause);
    Serial.printf("ESPAGER32 %s\nWake cause: %s (%d)\n", kFirmwareVersion,
                  diagnostics.wakeCause, static_cast<int>(wakeCause));
    if (esp_reset_reason() == ESP_RST_SW && keptMagic == kClockKeptMagic &&
        keptSource == ClockSource::Utc) {
        clockSource = keptSource;
        clockSetAt = keptSetAt;
    }
    keptMagic = 0;

    board::begin();
    setCpuFrequencyMhz(kScreenOnCpuMhz);
    board::beginBattery();
    const board::NfcPowerDown nfc = board::powerDownNfc();

#if defined(ESPAGER32_RAIL_TEST) && ESPAGER32_RAIL_TEST
    // Power experiment (POWER.md): before the display and radio start.
    const board::RailTest rail = board::runRailTest(display.getSPIinstance());
    diagnostics.railRadio = board::railRadioName(rail.radio);
    diagnostics.railMeasured = rail.measured;
    diagnostics.railTenthsMa = rail.railTenthsMa;
    Serial.printf("Rail test: radio %s", diagnostics.railRadio);
    if (rail.measured) {
        Serial.printf(", rail %ld.%ld mA (board %ld mA rail on, %ld mA rail off)",
                      static_cast<long>(rail.railTenthsMa / 10),
                      static_cast<long>(abs(rail.railTenthsMa % 10)),
                      static_cast<long>(rail.onTenthsMa / 10),
                      static_cast<long>(rail.offTenthsMa / 10));
    }
    Serial.println();
#endif

    display.init();
    // Match Bruce's T-Embed-CC1101 panel startup sequence. This panel can miss
    // the first command immediately after initialization.
    display.setRotation(3);
    display.invertDisplay(true);
    display.setRotation(3);
    display.fillScreen(TFT_BLACK);

    if (!beeper.begin()) Serial.println("Warning: speaker initialisation failed");
    settings.begin(kSettingsNamespace);
    if (!lights.begin()) Serial.println("Warning: LED initialisation failed");
    controller.setAllRicsAvailable(config::kAllRicsBuild);
    const config::Config saved = loadConfig();
    pinLock.load(settings.getString(kPinKey, "").c_str(), settings.getUChar(kPinFailuresKey, 0),
                 millis());
    rics.setRubrics(&rubrics);
    rics = saved.rics;
    applyConfig(saved);
    board::setBrightness(controller.brightness());
    signalInverted = settings.getBool(kPolarityKey, true);
    power::prepare();
    diagnostics.clockNow = clockNow();
    // Otherwise unplugging USB after waking could cut the power again.
    if (board::cancelShippingMode()) Serial.println("Charger: cleared storage mode");
    Serial.printf("NFC: %s before power-down, %s after\n",
                  nfc.respondedBefore ? "responding" : "silent",
                  nfc.respondsAfter ? "STILL RESPONDING" : "silent");
    battery = board::readBattery();
    readPower();

    diagnostics.storageReady = store.begin();
    if (!diagnostics.storageReady) Serial.println("Warning: message storage unavailable");
    messages.setPolicy(&rics);
    messages.restore(store.load());
    knowRubrics();

    renderer.begin();
    requireValidFrequency();
    if (!input.begin()) Serial.println("Error: input task failed to start");

    diagnostics.radioReady = receiver.begin(display.getSPIinstance());
    diagnostics.partNumber = receiver.partNumber();
    diagnostics.version = receiver.version();
    Serial.printf("CC1101: %s, part 0x%02X, version 0x%02X, %s MHz, %lu baud\n",
                  diagnostics.radioReady ? "ready" : "not found", receiver.partNumber(),
                  receiver.version(), config::formatFrequency(receiver.frequency()).c_str(),
                  static_cast<unsigned long>(receiver.baud()));
    Serial.printf("RICs: %u configured%s\n", static_cast<unsigned>(rics.entries().size()),
                  controller.showAll() ? ", showing all" : "");

    // Reception is already running; pages arriving now are queued.
    renderer.showBoot(controller.owner());
    board::setBacklight(true);
    if (!controller.muted()) beeper.play(audio::startupSound());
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
    receiver.sampleSignal();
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
        saveSettings();
    }
    if (controller.takeRicSave()) saveRics();
    if (controller.takeRebootRequest()) reboot();
    if (controller.takeStorageRequest()) storageMode();
    serviceSerial();
    beeper.update();

    const uint32_t now = millis();
    controller.tick(now);
    if (controller.takeReminder()) {
        ring(controller.reminderVolume());
        lights.start(now);
    }
    // Follow the brightness setting while it is being adjusted.
    static uint8_t brightness = 0;
    if (brightness != controller.brightness()) {
        brightness = controller.brightness();
        board::setBrightness(brightness);
    }
    updatePower();
    lights.setCharging(controller.chargeLights() && externalPower && battery.valid,
                       battery.percent);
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
            setCpuFrequencyMhz(kScreenOffCpuMhz);
        }
    } else if (redraw || wake || renderer.animating(controller)) {
        if (wake) {
            setCpuFrequencyMhz(kScreenOnCpuMhz);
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
