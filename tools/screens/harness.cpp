// Drives the real controller and renderer from commands on standard input, one
// per line with tab-separated fields, and writes frames as PPM images. Used by
// tools/render_screens.py.
#include <stdlib.h>

#include <algorithm>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "config/ric_table.h"
#include "config/settings.h"
#include "ui/controller.h"
#include "ui/renderer.h"

// The same as in config/settings.cpp, which is not built here because it needs
// ArduinoJson.
std::string config::formatFrequency(uint32_t hz) {
    char text[24];
    snprintf(text, sizeof(text), "%lu.%06lu", static_cast<unsigned long>(hz / 1000000U),
             static_cast<unsigned long>(hz % 1000000U));
    std::string result = text;
    const size_t shortest = result.find('.') + 4U;
    while (result.size() > shortest && result.back() == '0') result.pop_back();
    return result;
}

namespace {

class NullStore : public storage::Store {
public:
    bool save(const storage::Message&) override { return true; }
    void remove(uint32_t) override {}
};

// One simulated pager, from power-on.
struct Pager {
    NullStore store;
    config::Rubrics rubrics;
    config::RicTable rics;
    storage::MessageLog log{store};
    TFT_eSPI display;
    ui::Renderer renderer{display, log, rics};
    ui::Controller controller{log, rics, [this](const storage::Message& message) {
                                  return renderer.pageCount(message);
                              }};
    board::BatteryStatus battery;
    ui::Diagnostics diagnostics;
    uint32_t nowMs = 9023000;  // About 2.5 hours of uptime.

    Pager() {
        log.setPolicy(&rics);
        rics.setRubrics(&rubrics);
        renderer.begin();
        battery.valid = true;
        battery.percent = 82;
        battery.millivolts = 3987;
        battery.milliamps = -46;
        diagnostics.radioReady = true;
        diagnostics.baud = 1200;
        diagnostics.partNumber = 0x00;
        diagnostics.version = 0x14;
        diagnostics.marcState = 0x0D;
        diagnostics.rssiDbm = -71;
        diagnostics.edgesPerSecond = 590;
        diagnostics.syncs = 214;
        diagnostics.pages = 37;
        diagnostics.storageReady = true;
        diagnostics.clockSetAge = 252;
        diagnostics.pageHeardAge = 18;
        diagnostics.sleeps = 128;
        diagnostics.asleepPercent = 91;
        diagnostics.radioWakes = 43;
        diagnostics.falseWakes = 6;
        diagnostics.pagesAsleep = 29;
        diagnostics.sleepTenthsMa = 64;
        diagnostics.frequencyHz = config::kDefaultFrequencyHz;
        diagnostics.filteredPages = 12;
        diagnostics.wakeCause = "Back button";
    }

    uint32_t add(uint32_t ric, uint8_t function, uint32_t receivedAt, const std::string& text) {
        nowMs += 100;
        return log.add(ric, function, text, nowMs, receivedAt);
    }

    void input(const ui::InputEvents& events) {
        nowMs += 100;
        controller.handle(events, nowMs);
        controller.tick(nowMs);
    }

    // Draw until any animation has finished.
    void settle() {
        for (int frame = 0; frame < 200; ++frame) {
            nowMs += 40;
            renderer.draw(controller, battery, diagnostics, nowMs);
            if (frame > 0 && !renderer.animating(controller)) break;
        }
    }

    bool save(const std::string& path) {
        FILE* file = fopen(path.c_str(), "wb");
        if (file == nullptr) return false;
        fprintf(file, "P6\n%d %d\n255\n", display.width(), display.height());
        for (const uint16_t pixel : display.pixels()) {
            const uint8_t r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
            const uint8_t rgb[3] = {static_cast<uint8_t>((r << 3) | (r >> 2)),
                                    static_cast<uint8_t>((g << 2) | (g >> 4)),
                                    static_cast<uint8_t>((b << 3) | (b >> 2))};
            fwrite(rgb, 1, 3, file);
        }
        return fclose(file) == 0;
    }
};

const char* screenName(ui::Screen screen) {
    static const char* const kNames[] = {
        "Home",     "Groups",   "List", "NewPage", "Menu",       "Confirm", "SettingsHome", "Settings",
        "Volume",   "Ringtone", "Led",  "Brightness", "TimeZone", "Rics",    "Rubrics", "Receptions", "Info",    "Diagnostics"};
    return kNames[static_cast<int>(screen)];
}

uint32_t number(const std::string& value) {
    return static_cast<uint32_t>(strtoul(value.c_str(), nullptr, 10));
}

}  // namespace

int main() {
    std::unique_ptr<Pager> pager(new Pager);
    std::string line;
    while (std::getline(std::cin, line)) {
        std::vector<std::string> f;
        std::stringstream fields(line);
        for (std::string field; std::getline(fields, field, '\t');) f.push_back(field);
        if (f.empty()) continue;
        const std::string command = f[0];
        if (f.size() < 7U) f.resize(7);
        ui::InputEvents events;
        if (command == "reset") {
            pager.reset(new Pager);
        } else if (command == "ric") {  // ric type notify remind name
            config::Ric entry = config::makeRic(number(f[1]), f[2] == "group", f[5]);
            entry.notify = f[3] == "1";
            entry.remind = f[4] == "1";
            if (!pager->rics.put(entry)) {
                std::cerr << "Invalid RIC: " << line << "\n";
                return 1;
            }
        } else if (command == "clock") {
            pager->diagnostics.clockNow = number(f[1]);
        } else if (command == "reception") {  // ric rssi kind clock seconds-ago [transmitter]
            ui::Reception entry;
            entry.transmitter = f[6];
            entry.ric = number(f[1]);
            entry.rssiDbm = static_cast<int16_t>(std::stol(f[2]));
            entry.kind = static_cast<ui::Reception::Kind>(number(f[3]));
            entry.clock = number(f[4]);
            entry.atMs = pager->nowMs - number(f[5]) * 1000U;
            pager->diagnostics.receptions.push_back(entry);
            pager->controller.setReceptionCount(pager->diagnostics.receptions.size());
        } else if (command == "battery") {  // percent charging
            pager->battery.percent = static_cast<uint8_t>(number(f[1]));
            pager->battery.charging = f[2] == "1";
        } else if (command == "radio") {
            pager->diagnostics.radioReady = f[1] == "1";
        } else if (command == "theme") {
            pager->controller.setTheme(static_cast<uint8_t>(number(f[1])));
            pager->renderer.setTheme(pager->controller.theme());
        } else if (command == "mute") {
            pager->controller.setMuted(f[1] == "1");
        } else if (command == "owner") {
            pager->controller.setOwner(f.size() > 1 ? f[1] : std::string());
        } else if (command == "showall") {
            pager->controller.setAllRicsAvailable(true);
            pager->controller.setShowAll(f[1] == "1");
        } else if (command == "page") {  // ric function time read text
            const uint32_t id =
                pager->add(number(f[1]), number(f[2]), number(f[3]), f[5]);
            if (f[4] == "1") pager->log.setRead(id, true);
        } else if (command == "rubric") {  // number name
            pager->rubrics.setEnabled(true);
            pager->rubrics.setName(number(f[1]), f[2]);
            // Shown, as if chosen on the pager.
            if (!pager->rubrics.shown(number(f[1]))) pager->rubrics.toggle(number(f[1]));
        } else if (command == "news") {  // rubric slot time read text
            pager->rubrics.setEnabled(true);
            pager->rubrics.know(number(f[1]));
            pager->nowMs += 100;
            const uint32_t id = pager->log.add(config::rubricRic(number(f[1])), 3, f[5],
                                               pager->nowMs, number(f[3]), 0, 0, -78,
                                               number(f[2]));
            if (f[4] == "1") pager->log.setRead(id, true);
        } else if (command == "incoming") {  // ric function time text
            const uint32_t id = pager->add(number(f[1]), number(f[2]), number(f[3]), f[4]);
            pager->controller.onNewMessage(id, pager->nowMs);
        } else if (command == "turn") {
            const int steps = atoi(f[1].c_str());
            events.encoder = steps < 0 ? -1 : 1;
            for (int i = 0; i < abs(steps); ++i) pager->input(events);
        } else if (command == "press") {
            events.select = true;
            pager->input(events);
        } else if (command == "hold") {
            events.longSelect = true;
            pager->input(events);
        } else if (command == "back") {
            events.back = true;
            pager->input(events);
        } else if (command == "wait") {
            pager->nowMs += number(f[1]);
            pager->controller.tick(pager->nowMs);
        } else if (command == "shot" || command == "boot" || command == "reboot" ||
                   command == "poweroff" || command == "notice") {
            if (command == "shot") {
                pager->settle();
            } else if (command == "boot") {
                pager->renderer.showBoot(pager->controller.owner());
            } else if (command == "reboot") {
                pager->renderer.showRebooting();
            } else if (command == "poweroff") {
                pager->renderer.showPoweringOff();
            } else {
                pager->renderer.showNotice(f[2].c_str(), f[3].c_str());
            }
            if (!pager->save(f[1])) {
                std::cerr << "Cannot write " << f[1] << "\n";
                return 1;
            }
            const ui::Controller& c = pager->controller;
            std::cout << screenName(c.screen()) << (c.displayOn() ? "" : " off")
                      << (c.unlockPrompt() ? " unlock" : "") << "\n";
        } else {
            std::cerr << "Unknown command: " << command << "\n";
            return 1;
        }
    }
    return 0;
}
