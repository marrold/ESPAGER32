# Development notes

How to build, flash, release and test ESPAGER32, and how the firmware behaves.
[PROTOCOL.md](PROTOCOL.md) covers the serial protocol, [PLAN.md](PLAN.md) the
roadmap, [PROGRESS.md](PROGRESS.md) test status, [POWER.md](POWER.md) battery
measurements and ideas, and [HARDWARE.md](HARDWARE.md) board research.

## Build

The display library comes from a Bruce checkout in `firmware/`, which is not
part of this repository. Fetch the tested revision first:

```sh
git clone https://github.com/BruceDevices/firmware.git firmware
git -C firmware checkout 2b6ba4d490bfcf94ce2574c6154537dbd5838c3d
```

Then, with PlatformIO Core installed:

```sh
pio run                # firmware, environment t-embed-cc1101
pio test -e native     # unit tests, on this computer
```

- The platform is pioarduino 55.03.39 with Bruce's Arduino-ESP32 library
  package, matching Bruce's display runtime. Stock TFT_eSPI on Arduino-ESP32
  2.0.17 showed diagonal tearing on this panel.
- TFT_eSPI 2.5.43 is linked from `firmware/lib/TFT_eSPI`, Bruce's patched copy.
- The receiver, decoder, UI, storage and power code are independent of Bruce.
- `-DESPAGER32_ALL_RICS=1` (commented out in `platformio.ini`) builds a test
  variant with a `Show all RICs` setting. Unlisted pages then appear in the
  Inbox, alert once without reminders, and have their own limit of 50.
- The Arduino loop task has a 16 KB stack (`SET_LOOP_TASK_STACK_SIZE` in
  `main.cpp`). Handling a serial command copies `config::Config` several times
  on the stack, so keep large tables in it heap-allocated (as
  `RubricNames::name` is). In 0.7.8 to 0.8.0 a fixed array there overflowed
  the old 8 KB stack and the pager restarted on every serial command.

## Versions and releases

- The version is `kFirmwareVersion` in `src/version.h`.
- To release, set it, commit, and push a matching tag such as `v0.5.10`. A tag
  with a suffix, such as `v0.6.0-beta.1`, is a beta. The release workflow checks
  the tag against `src/version.h`, runs the unit tests, builds, and publishes a
  GitHub release with the merged image, the ELF and a `.sha256` file.
- Every pull request and push to `main` runs the unit tests and builds the
  firmware (`ci.yml`). The image, ELF and checksums are kept as the run's
  `firmware` artifact. Both workflows use the steps in `build.yml`.
- To block merging until CI passes, make **CI passed** a required status check
  for `main` (Settings, Branches, branch protection rule).
- The Pages workflow builds the web flasher with the firmware attached to every
  GitHub release. Set the repository's Pages source to GitHub Actions.

## Flashing

| Method | Command | Keeps settings (NVS) | Keeps messages |
|---|---|---|---|
| PlatformIO | `pio run --target upload` | Yes | Yes |
| Helper | `tools/flash.py artifacts/espager32-<version>-merged.bin /dev/ttyACM0` | Yes | Yes |
| Merged image at 0x0 | `esptool.py write_flash 0x0 <merged.bin>` | No | Yes |

- The merged image covers NVS (0x9000 to 0xE000) with blank data. The helper
  writes around it.
- Messages live in their own partition beyond the image.
- GPIO0 is both the wheel button and a boot-strapping pin. Holding it while
  resetting or plugging in enters the bootloader; avoid it otherwise.
- The board also has BOOT and RST buttons, but they are under the case: only
  the wheel and Back can be pressed with it closed. To restart without opening
  it, use Reboot in Settings or the `reboot` serial command.
- A sleeping pager may not respond to the flasher. Wake it with a button, or
  unplug and reconnect it, or enter the bootloader as above.
- Serial logs start-up details and each received page:
  `pio device monitor --baud 115200`.

## Web flasher

`web/` is a static page for desktop Chrome or Edge. It installs, upgrades,
configures, backs up, restores and erases a pager.

```sh
tools/build_site.py      # copies web/ and every artifacts/*-merged.bin into _site/
python3 -m http.server --directory _site --bind localhost 8000
```

- Under WSL, detach the pager from WSL (`usbipd detach`) so that Windows has the
  serial port.
- The page has three views, Home, Programming and Docs, switched by `nav.js` from
  the address's hash (`#home` or none, `#programming`, `#docs`, or
  `#docs-<section>`). Switching never reloads the page, so a connected pager
  stays connected. Docs is the user guide, in `index.html`; update it when the
  firmware's behaviour or settings change.
- `web/screens/` holds the Home view's pictures: screens from
  `tools/render_screens.py --scale 2` put onto LilyGo's photo of the pager
  (`assets/photos/`) by `tools/device_shots.py`. Make them again when the UI
  changes.
- The version list holds every merged image; the newest non-beta is selected.
- The ESP32-S3's USB port resets the chip if RTS is raised while DTR is low.
  Opening and closing a port moves both, so `device.js` lowers RTS straight after
  opening and drops DTR before RTS on closing. Flashing resets it on purpose.
- Config, backup, restore and PIN changes use the running firmware's serial
  protocol and do not restart the pager. Flashing and erasing use the ROM
  bootloader through esptool-js.
- A backup is one JSON object holding the config and every stored message
  (firmware 0.5.5 or later). It contains messages, so keep it private.
- The Rubrics section lists the known rubrics as a table (number, name, shown,
  delete). An unchanged table sends back exactly what was read, so saving
  other settings does not trip the PIN.
- The page starts in dark mode; the theme button's choice is saved in the
  browser.
- `?noserial` on the address stops the page sending any command to the
  firmware: it neither identifies the pager nor reads its config, and Upgrade
  writes without checking. This is for recovering a pager whose firmware
  crashes on serial commands.

## Tools

| Tool | Purpose |
|---|---|
| `tools/config.py export pager.json` | Save the pager's config (`--force` to overwrite) |
| `tools/config.py import pager.json` | Apply a config; asks for the PIN if needed, or `--pin` |
| `tools/send_pages.py` | Set the clock (UTC, RIC 216) and page each RIC in `pager.json` through an RP2350DVTest station |
| `tools/render_screens.py` | Draw every screen without a pager |
| `tools/device_shots.py` | Put rendered screens onto the pager photo for the web page |
| `tools/gen_icons.py` | Convert `assets/icons/` to `src/ui/icons.h` |
| `tools/build_site.py` | Assemble the web flasher |
| `tools/flash.py` | Flash a merged image, keeping NVS |

[examples/pager.json](examples/pager.json) shows every setting and RIC field.
Copy it to `pager.json` in the project root (ignored by git) to use with the
tools, or export your pager's own.

`config.py` and `send_pages.py` use only the standard library. Close any serial
monitor first; use `--port` if the device is not found.

`send_pages.py` **transmits**, on the frequency in `pager.json`. Use
`--dry-run` to list the pages, `--callsign` if the station has none stored, and
`--delay` for the gap in seconds. It arms the station and disarms it afterwards.
`--rubrics` adds two DAPNET rubric names and three news pages, for a pager with
`rubrics` on. `--ident [NAME]` adds a DAPNET transmitter ident to RIC 8
(`db0tst` by default), which shows in the Rx list.

`render_screens.py` compiles the real controller and renderer for this computer
with a stand-in for the display library (`tools/screens/`). It needs `g++`,
Pillow and the `firmware/` checkout, and writes a contact sheet and a
navigation tree to `artifacts/screens/`, with each screen in its `screens/`
folder. Each screen is reached by replaying
input, and the script fails if the controller does not end up where expected.
Adding a menu row shifts the turns needed to reach later screens.

## Build worker

GitHub Actions builds and tests every pull request and release (`build.yml`),
with PlatformIO 6.1.19. pioarduino needs a newer Python than some systems have,
so local builds have run on a throwaway Debian 12 VM instead: sync `src`,
`test` and `platformio.ini`, run `pio test -e native` and `pio run`, then copy
`.pio/build/t-embed-cc1101/firmware.factory.bin` back as
`artifacts/espager32-<version>-merged.bin` and record its SHA-256 in
`artifacts/SHA256SUMS`.

## Receiver

- POCSAG at one of 512, 1200 (default, as MMDVM and DAPNET send) or 2400 baud,
  2-FSK, 438.800 MHz by default. `src/radio/baud.h` holds each speed's CC1101
  data rate and wake-on-radio period (600, 300 and 150 ms: about half the
  576-bit preamble).
- Capture and decoding run on core 0; the display and storage on core 1.
- While awake, the CC1101 runs in asynchronous mode: GDO0 edges are timestamped
  by an interrupt and recovered into bits by majority vote over each bit
  window, locked to rising edges.
- Up to two sync-word bit errors are accepted. Polarity is detected and saved.
- Frequency ranges: 300-348, 387-464 and 779-928 MHz. GPIO47 (SW1) and GPIO48
  (SW0) select the antenna path: high/low for 315, high/high for 434, low/high
  for 868/915 MHz. `TEST0` and `FSCAL2` change at 322.88, 430.5 and 861 MHz, as
  in Bruce. `FSCTRL0` is not adjusted per band.
- All bands share one antenna, probably tuned for 434 MHz. Only 438.8 MHz has
  been tested.
- An invalid saved frequency stops start-up at an error screen; only the serial
  protocol runs until a valid one is set.
- The signal strength stored with each page is the average RSSI read during the
  transmission (every 20 ms awake, once per FIFO read asleep). It is not
  calibrated.

## Messages

- Personal and unlisted RICs keep 50 messages, each group 20, and 250 in all;
  beyond that the group holding the most loses its oldest. The oldest read
  message in a category goes first, then the oldest unread.
- Messages are stored one file per message in LittleFS, written to a temporary
  file and renamed. The record format is versioned; old versions still load.
- Repeats: a page with the same RIC, function and text as one received within
  the `dedupe` window (30 minutes by default) is ignored. Stored messages are
  compared by reception time, which needs the clock; pages heard since start-up
  are also remembered, even if deleted, and each repeat restarts their window.
- Time pages set the clock, are not stored and do not alert. The clock keeps
  UTC, set only from UTC pages: DAPNET's "local" pages carry German time, so
  they are recognised and ignored. Local time comes from the `timezone`
  setting, one of a table of IANA zones with their summer-time rules
  (`src/clock/time_zone.h`; the web editor has a copy of the names), and is what is shown and stored with messages.
  Changing the zone does not alter times already stored. The formats follow
  DAPNET Core's `SkyperProtocol.java`:
  AlphaPoc (function 3, RIC 216 UTC or 224 local, `YYYYMMDDHHMMSS` then
  `yymmddhhmmss`), Skyper (function 0, RIC 2504, UTC, `hhmmss   ddmmyy`) and
  Swissphone (function 3, RIC 200 UTC or 208 local, `XTIME=hhmmddmmyy`).
- `Settings`, `Info`, `Rx list` lists the last 20 decoded pages since start-up,
  whatever became of them, showing the time and signal strength. The RIC
  and outcome are recorded but not shown. Pages carry no transmitter identity,
  but DAPNET transmitters page their name (such as `db0abc`) to RIC 8 every 10
  minutes, alphanumeric and unshifted (DAPNET Core's
  `Transmitter.createCallSignMessage`). Those rows show the name between the
  time and the signal strength. They are stored as messages only if RIC 8 is
  configured (or Show all RICs is on).
- Rubrics (`rubrics` on): DAPNET's news channels for Skyper pagers, coded as in
  DAPNET Core's `SkyperProtocol.java` (`src/config/rubrics.h`). Names arrive on
  RIC 4512 (`rubricnameric`) and news on RIC 4520 (`rubricric`), both
  broadcast to every pager, so they need no RIC entries. Each rubric heard and
  shown is listed under Groups, named once its name is heard or given over
  serial or the web page (`rubric_names`); a name heard later replaces a given
  one. Known rubrics, named or not, are saved in NVS (`rubricnames`). DAPNET also sends rubric news as plain
  pages to RIC 1000 plus the rubric number, which works as an ordinary group.
- Which rubrics are shown: a newly heard rubric is hidden until chosen. With
  `rubricselect open`, the pager's `Rubrics` settings section (there only while
  rubrics are on) shows or hides them. With `locked`, the pager cannot. Serial
  `rubric` commands and `rubric_choices` in a config always need the PIN, if
  one is set; the web page lists the rubrics as a table. News for a hidden rubric is not
  stored.
- DAPNET's Skyper activation call (function 2 to the pager's own RIC, eight
  characters from `TransmissionSettings.activationCode` plus the RIC's low three
  bits) is recognised and dropped while rubrics are on: every rubric is always
  available, with no expiry. Each news number holds one message: new text replaces it, unread, and
  the same text is ignored. News never alerts. It is stored under made-up RICs
  above the 21-bit range (`0x200000` plus the rubric number), with the news
  number in the record's slot byte; names are saved in NVS. Rubric names and
  news from real DAPNET transmitters have been received, with the right rubric
  numbers.
- `german` spells out the DIN 66003 umlaut stand-ins when displaying, because
  the fonts have no umlauts. Stored text is unchanged.
- The clock survives deep sleep and software reboots, not power loss or
  flashing.

## Settings menu

Settings opens a carousel of sections (`ui::SettingsGroup`): General, Sound,
Display, Rubrics (only while `rubrics` is on), Alerts, Power and Info. Each
holds a list of `ui::SettingsItem`s; the time zone, ringtone and LED colour
open their own pickers. Adding a section shifts the turns
`tools/render_screens.py` and the controller tests use to reach later ones.

## Alerts

- `notify` off stores pages silently. `remind` repeats the alert every
  `reminder` interval until acknowledged; groups default to off.
- Acknowledged means marked read, deleted, or left with Back or Cancel after
  being on screen unlocked. A screen timeout does not acknowledge.
- `mute` (global) and a group's `muted` silence sound only; the screen and LEDs
  still alert. `priority` overrides both mutes and `notify` off, and plays at
  full volume if the volume is 0.
- A repeat alert sounds only if a waiting message is allowed to.

## Power

- Battery saver Low (default): with the screen off the processor light sleeps
  and the CC1101 receives in FIFO mode, waking it on 15 of 16 sync bits. High
  also duty-cycles the radio (wake-on-radio, about every 300 ms) and is
  experimental: a missed preamble loses the transmission.
- A timer wakes the processor every 60 seconds to check the radio is still
  receiving, and sooner for a due reminder.
- After an alerting page wakes the screen, it stays on for 10 seconds; the
  processor sleeps 0.5 s after the screen, sound and LEDs finish.
- External power (charger or computer, read from the BQ25896) stops sleep while
  awake. A sleeping pager does not check for it, so it needs a button press.
- The CPU runs at 240 MHz with the screen on and 80 MHz with it off. Wi-Fi and
  Bluetooth are never started, and the NFC controller is held in reset.
- On USB power the LED ring shows the battery level (red below 25%, yellow below
  75%, green, then steady green above 95%) unless `chargelights` is off.
- `Power off` is deep sleep; Back wakes it. `Hibernate` makes the charger
  disconnect the battery (BATFET off); only connecting USB wakes it (no button
  that can be pressed with the case closed does). It refuses while on USB power.

## Event log

`eventlog` (off by default, set over serial or the web page) appends rare events
to `/events.log` in LittleFS (`src/storage/event_log.h`, `FlashEventFile`):
the boot time once the clock is set, the battery level then, battery
thresholds (`BatteryWatch`) and charger changes. About 10 to 20 lines a day,
capped at 16 KB, so flash wear is negligible. `log export` and `log clear`
read and delete it; the web page downloads it as text.

## Security

- The optional PIN guards RIC, rubric RIC, rubric name, rubric choice and
  mode, frequency, baud rate and owner changes over serial only. Frequency and baud rate cannot be changed on the pager. Only a
  salted SHA-256 hash is stored in NVS, unencrypted, so a flash dump allows an
  offline guess. Wrong guesses back off up to 5 minutes; the count is saved.
- The ROM bootloader cannot be locked without secure boot and flash encryption,
  so anyone with USB access can erase or reflash the pager, which also removes
  the PIN and all data.

## Licence

AGPL-3.0-or-later (`LICENSE`), because the firmware links Bruce's modified
TFT_eSPI. Switching to upstream TFT_eSPI would remove that requirement but needs
a display test. The firmware's icons are Google's Material Symbols
(Apache-2.0, `assets/icons/`). The web flasher bundles esptool-js (Apache-2.0),
pako (MIT) and GitHub Corners (MIT), and shows LilyGo's photo of the board; see
`web/vendor/README.md`.
