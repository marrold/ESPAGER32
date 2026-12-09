# ESPAGER32 Plan

## Goal

Build an independent firmware for the LilyGo T-Embed CC1101 that receives
512-baud POCSAG pages, presents them through a simple encoder-driven UI, stores
pages and settings, and ultimately minimizes battery use while remaining able
to wake for radio traffic.

The Bruce source under `firmware/` is primarily a hardware reference. The
display library patches and proven panel-startup sequence are reused under
Bruce's GNU AGPLv3 license, with attribution retained. The receiver, POCSAG
decoder, UI, storage, and power logic are written independently and tested
with synthetic inputs.

## Technical direction

- PlatformIO project targeting the ESP32-S3.
- Arduino framework for board and display library compatibility.
- ESP-IDF APIs where useful for interrupts, RMT, sleep, wake sources, and power
  management.
- Platform-independent C++ POCSAG decoder with native host tests.
- Explicit state machines for the UI, receiver, and power modes.
- CC1101 and display access serialized because they share an SPI bus.
- No Wi-Fi, Bluetooth, NFC, SD, audio, microphone, or RGB LED initialization
  unless a later feature explicitly needs it.

## Relevant hardware map

These values come from the LilyGo/Bruce board support and must be checked on
the physical board during Stage 1.

| Function | GPIO | Notes |
|---|---:|---|
| SPI MOSI | 9 | Shared by TFT, CC1101, SD, and optional nRF24 |
| SPI MISO | 10 | Shared bus |
| SPI SCK | 11 | Shared bus |
| TFT CS | 41 | Active low |
| TFT DC | 16 | |
| TFT backlight | 21 | AW9364 pulse-controlled brightness |
| CC1101 CS | 12 | Active low |
| CC1101 GDO0 | 3 | Raw receive data/interrupt and proposed wake source |
| CC1101 GDO2 | 38 | Additional radio signal |
| RF switch SW1 | 47 | Antenna-band selection |
| RF switch SW0 | 48 | Antenna-band selection |
| Shared peripheral power | 15 | Powers CC1101, RGB LEDs, and speaker amplifier |
| Encoder A | 4 | |
| Encoder B | 5 | |
| Encoder push | 0 | Active low; also a boot strapping pin |
| Back/user button | 6 | Active low; initial deep-sleep wake source |

RF switch settings:

| Band | SW1 | SW0 |
|---|---|---|
| 315 MHz | High | Low |
| 434 MHz | High | High |
| 868/915 MHz | Low | High |

The TFT has no reset GPIO configured. GPIO40, which Bruce's target lists as TFT
reset, is also its speaker word-select line, and this firmware uses it for the
speaker (BCLK 46, word select 40, data 7).

## Proposed source layout

```text
platformio.ini
src/
  main.cpp
  board/
    pins.h
    board.cpp
  ui/
    input.cpp
    display.cpp
    screens.cpp
  radio/
    cc1101.cpp
    pocsag_capture.cpp
  pocsag/
    bit_sync.cpp
    decoder.cpp
    bch.cpp
    message.cpp
  storage/
    settings.cpp
    page_store.cpp
  power/
    power_manager.cpp
test/
  test_pocsag_decoder/
```

The exact split can evolve, but board-specific code, protocol code, and UI code
should remain separate.

## Stage 1: board bring-up and basic UI

### Scope

- Initialize the 170 x 320 ST7789 display.
- Read encoder rotation, encoder push, and the back button.
- Implement input debounce without blocking delays.
- Implement a small screen-state machine.
- Show these initial menu items:
  - Receive
  - Messages
  - Settings
  - Power
- Stub items should open a placeholder screen and return with Back.
- Power should offer `Deep sleep` and `Cancel`.
- Print reset and wake reasons over USB serial.

### Initial deep-sleep sequence

1. Turn off the backlight.
2. Turn off the RGB LEDs and speaker path.
3. Put the TFT into sleep mode.
4. Drive shared peripheral power GPIO15 low.
5. Wait until the wake button is released.
6. Configure active-low wake on GPIO6.
7. Enter ESP32-S3 deep sleep.

### Acceptance criteria

- One physical encoder detent produces one navigation step.
- Encoder push and Back do not double-trigger.
- All stub screens are reachable and can return to the main menu.
- Deep sleep and wake from GPIO6 work ten consecutive times.
- The wake cause is shown in serial diagnostics.
- Only the attributed TFT_eSPI display dependency is reused from Bruce; pager
  application and protocol code remain independent.

## Stage 2: basic 512-baud POCSAG reception

### User-visible scope

- Promiscuously receive pages for every valid RIC.
- Display the RIC, function bits, received payload, and basic signal/debug
  status.
- Automatically show the newest page.
- Keep only a small RAM ring buffer.
- Do not save, delete, filter, or persist pages.
- Do not perform receive-mode power optimization.

The initial receive frequency is 438.800 MHz. It is fixed for the first live
receiver validation and will become configurable in the later settings UI.
POCSAG baud rate does not identify the radio channel, and the channel varies
by region and network.

### Initial CC1101 profile

- 2-FSK modulation.
- 512 baud data rate.
- Configurable frequency.
- Configurable frequency deviation, initially around +/-4.5 kHz.
- Configurable receive bandwidth, initially tested in the 25-58 kHz range.
- Asynchronous serial receive output on GDO0/GPIO3.
- Correct antenna switch selection for the configured band.
- Continuous receive for the whole stage.

The final deviation and bandwidth must be tuned from authorized test signals;
they are not protocol constants for every POCSAG network.

### Capture and decoder pipeline

```text
GDO0 edges
  -> RMT or minimal ISR-backed duration capture
  -> 512-baud clock and phase recovery
  -> automatic polarity detection
  -> alternating preamble detection
  -> 0x7CD215D8 batch-sync detection
  -> 32-bit codeword framing
  -> parity and BCH validation/correction
  -> batch/frame tracking
  -> RIC and function extraction
  -> numeric/alphanumeric message assembly
  -> UI event queue
```

Key protocol values:

- Bit period: 1953.125 microseconds.
- Nominal preamble: 576 alternating bits.
- Batch sync word: `0x7CD215D8`.
- Idle codeword: `0x7A89C197`.
- Eight frames per batch, with two 32-bit codewords in each frame.
- Address codewords contain an 18-bit address field and two function bits.
- The RIC combines the address field with the current frame number.
- Message codewords contain 20 payload bits.

### Implementation increments

1. Decode synthetic perfect streams and display RIC/function/raw codewords.
2. Add BCH validation and single-bit correction.
3. Decode numeric payloads.
4. Decode 7-bit alphanumeric payloads.
5. Improve resynchronization following noise, overruns, or damaged batches.
6. Connect the tested decoder to live GDO capture.

### Acceptance criteria

- Native tests decode known synthetic batches.
- Both normal and inverted input polarity work.
- Single-bit codeword errors are corrected.
- Uncorrectable codewords are rejected or visibly marked.
- Noise and idle data do not generate phantom pages.
- Multiple RICs in one transmission are assigned to the correct frames.
- Numeric and alphanumeric test messages decode correctly.
- Display activity does not cause capture loss or corrupt shared SPI traffic.
- Repeated authorized RF test transmissions decode without a reboot.

## Stage 3: pager UI and persistence

### Page model

The page record should contain at least:

```cpp
struct Page {
    uint32_t ric;
    uint8_t function;
    uint64_t received_at;
    MessageEncoding encoding;
    std::string text;
    bool unread;
    bool archived;
    int16_t rssi;
};
```

The timestamp representation may change depending on whether a reliable clock
is available. Reception order must still be retained without wall-clock time.

### Features

- Inbox list and page-detail screens.
- Unread indicator and unread count.
- Mark read or unread.
- Delete a page, with confirmation where appropriate.
- Archive/save a page.
- Delete-all confirmation.
- Monitor-all mode or a configured RIC list.
- Optional filtering by function bits.
- Settings for frequency, deviation, bandwidth, and polarity mode.
- Battery status and receiver/sync indicators.

### Storage

- Use NVS for small configuration values and RIC filters.
- Use LittleFS for archived/saved pages.
- Prefer an append-only or journaled record format so interrupted writes do not
  corrupt the whole page store.
- Do not write transient counters or receiver state continuously to flash.
- Define a storage limit and visible behavior when the store is full.

### Acceptance criteria

- Settings and saved pages survive reset and deep sleep.
- An interrupted or malformed record does not make other pages unreadable.
- Invalid RIC and radio settings are rejected.
- Monitor-all and filtered modes behave distinctly.
- Delete, archive, read, and unread operations remain correct after restart.
- Full-storage behavior is deterministic and explained in the UI.

### Personal and group RICs

Implemented. RICs have a name, a type (personal or group), and alert and reminder
choices, configured over serial ([PROTOCOL.md](PROTOCOL.md)). Home shows Inbox
and Groups. Unlisted RICs are discarded unless a build with
`ESPAGER32_ALL_RICS` has `Show all RICs` turned on.

Ideas not implemented: a ring tone per RIC, and keeping only the latest message
for feeds where old ones are useless.

### Web flasher

Implemented (`web/`, published by the Pages workflow). It installs, upgrades and
erases firmware through the ROM bootloader, and configures, backs up and
restores the pager over serial using [PROTOCOL.md](PROTOCOL.md). It also edits
the rubric list, sets the PIN and downloads the event log, and has a Home page
and a user guide (Docs).

### Later: deep sleep

Not part of the current work. Consider after measuring current in the Low and
High battery saver levels. Waking the processor on preamble detection leaves the
rest of the preamble and the 64-byte FIFO to cover the restart. Also check board
parts left powered, such as the NFC controller, which Bruce powers down.

### Later: AFSK data app

Idea, not part of the current work: an app that sends and receives data as audio
frequency-shift keying, half duplex, over the speaker and microphone.

To confirm before implementing: microphone pins and sharing with the speaker
(Bruce lists the PDM microphone clock on GPIO39 and data on GPIO42), tone pair and
baud rate, framing and error checking, and what data it carries.

### Button lock

Implemented, enabled by default with a setting to disable it. `Screen off`, or a
configurable period of inactivity, turns the display off and locks. A button press
turns the screen on; another starts unlocking, where a dot starting in the middle
of seven must be turned to one end and then the other within six seconds. A new
page still lights the screen and is shown; interacting with it needs unlocking.
Not yet decided: a setting to stop pages being displayed while locked.

### Time from the network

Implemented. The clock keeps UTC, set from DAPNET's UTC time pages: AlphaPoc
(RIC 216), Skyper (RIC 2504) and Swissphone (RIC 200). DAPNET's local time pages
(224 and 208) carry German time and are ignored. Local time comes from the
`timezone` setting (a table of IANA zones with their summer-time rules) and the
`dst` setting. Time pages are not shown in the inbox.

### DAPNET rubrics and transmitter idents

Implemented. Rubric names (RIC 4512) and news (RIC 4520) are decoded as DAPNET
Core's `SkyperProtocol.java` sends them, and shown rubrics appear as groups. The
Skyper activation call is ignored: every rubric is always available. The Rx list
shows transmitter names sent to RIC 8. See [DEVELOPMENT.md](DEVELOPMENT.md).

### Event log

Implemented, off by default: boots, battery levels and charger changes, with UTC
times, appended to a small file in flash and exported over serial or the web
page.

### Later: infrared cloning and configuration

Idea, not part of the current work: use infrared to clone one pager onto another,
or to update a pager's settings. Transfer the RIC configuration and settings only,
not stored messages.

The IR hardware, its speed limit (about 2 kbit/s) and a proposed protocol with
integrity check and accept mode are in [HARDWARE.md](HARDWARE.md).

To confirm before implementing: the protocol timing on real hardware, and whether
the sender is another pager, a separate programmer, or both.

### Optional: ESP-NOW paging

Optional, not part of the current work: deliver pages between ESP32 devices over
ESP-NOW, alongside POCSAG reception.

To decide before implementing:

- Whether the pager only receives, or also sends and acknowledges. Transmitting is
  currently outside the project scope (see Safety and scope).
- Message format, addressing (for example reusing RICs), and how senders are
  authenticated and messages encrypted.
- Power cost. ESP-NOW needs the Wi-Fi radio listening, which conflicts with light
  sleep and the current rule of leaving Wi-Fi off, so it should be off by default.

## Stage 4: aggressive power saving

Power work should be measurement-led. Record current consumption and reception
reliability after every change rather than optimizing only from expected chip
behavior.

### Mode A: reliable low-power receiver

- Keep the CC1101 in continuous RX.
- Turn off the TFT/backlight after an inactivity timeout.
- Keep Wi-Fi, Bluetooth, NFC, SD, microphone, RGB LEDs, and audio disabled.
- Put the ESP32 into light sleep between input/radio events.
- Wake the ESP32 from GDO0 or a user button.

This mode is the dependable fallback. Continuous CC1101 receive current means
it will not achieve the minimum possible battery drain.

### Mode B: experimental duty-cycled receiver

- Keep GPIO15 high so the CC1101 remains powered.
- Hold the antenna switch pins in the required state through sleep.
- Configure CC1101 Wake-on-Radio (WOR).
- Use a sync-detect or FIFO event on GDO0, rather than raw-data transitions.
- Configure GDO0/GPIO3 as an ESP32-S3 deep-sleep wake source.
- On wake, restore the minimum MCU state and drain buffered radio data before
  the FIFO overflows.
- Process the page and return both devices to their low-power states.
- Retain user-button wake as a second wake source.

### Main risks

- Raw asynchronous data can toggle or glitch in noise and cause false wakeups.
- ESP32 deep-sleep boot latency may lose data unless the CC1101 packet engine
  buffers enough of the batch.
- WOR polling must overlap enough of the POCSAG preamble or a later batch sync.
- The 64-byte CC1101 FIFO limits the available wake/boot/drain time.
- GPIO15 powers the radio, LEDs, and amplifier together, so the other devices
  must be placed into their lowest-current state while the rail remains on.
- GPIO and antenna-switch levels must not float or change bands during sleep.
- A packet-engine sync/FIFO configuration may behave differently from the raw
  asynchronous capture used in Stage 2 and needs separate validation.

If duty-cycled deep-sleep reception is not reliable, keep it as an optional
battery-saving mode and retain light sleep plus continuous RX as the normal
pager mode.

### Acceptance criteria

- Measure active-screen, screen-off RX, light-sleep RX, and WOR/deep-sleep
  current.
- Wake correctly from radio and button sources.
- Avoid a false-wake loop in representative RF noise.
- Complete a 12-24 hour controlled reception test.
- Compare known transmissions with received, missed, corrected, invalid, and
  false page counts.
- Retain saved pages and settings across radio-triggered deep-sleep resets.
- Document the chosen default mode and its measured battery-life estimate.

### Current sleep implementation (light sleep)

With the screen off and no external power, the ESP32 light sleeps while the CC1101
receives continuously in FIFO mode. The radio matches the first half of the sync
word (15 of 16 bits), raises GDO0 to wake the processor, and buffers the data.
Deep sleep was not used: restarting takes long enough to risk overflowing the
64-byte FIFO (about 0.4 s of data at 1200 baud), and this has not been measured.
Battery saver High adds Wake-on-Radio, switching the receiver on about every
300 ms at 1200 baud. Battery life in High has been measured ([POWER.md](POWER.md));
the missed-page rate has not.

## Testing strategy

### Native protocol tests

- Generate POCSAG preambles, sync words, addresses, idle words, and messages.
- Test every frame number and representative RIC values.
- Test numeric and alphanumeric messages across codeword boundaries.
- Test polarity inversion.
- Inject zero-, one-, two-, and multi-bit errors.
- Test truncated batches, missing sync, excess idle words, and random noise.
- Save failing input streams as regression fixtures.

### Hardware tests

- Verify the pin map and every chip-select state before radio initialization.
- Check CC1101 identity/status registers over SPI.
- Inspect GDO0 with serial timing logs or a logic analyzer.
- Use an authorized POCSAG generator or controlled transmitter.
- Stress simultaneous reception, display updates, and encoder activity.
- Record firmware revision, radio settings, current, and result for power tests.

## Decisions still needed

- Exact board revision.
- Target battery life and acceptable missed-page rate for Stage 4.

Settled: 438.800 MHz for live testing; Bruce's patched TFT_eSPI; no TFT reset
pin (the panel starts reliably without one); wall-clock
times from DAPNET time pages; 50 personal, 20 per group and 250 messages in all;
unlisted pages (all-RICs builds only) alert once without reminders.

## Reference material

- Local Bruce board environment:
  `firmware/boards/lilygo-t-embed-cc1101/lilygo-t-embed-cc1101.ini`
- Local Bruce hardware interface:
  `firmware/boards/lilygo-t-embed-cc1101/interface.cpp`
- Local Bruce CC1101 reference:
  `firmware/src/modules/rf/rf_utils.cpp`
- LilyGo T-Embed CC1101 repository:
  <https://github.com/Xinyuan-LilyGO/T-Embed-CC1101>
- LilyGo hardware documentation:
  <https://github.com/Xinyuan-LilyGO/LilyGoLib/blob/master/docs/hardware/lilygo-t-embed-plus.md>
- TI CC1101 data sheet:
  <https://www.ti.com/lit/ds/symlink/cc1101.pdf>
- ESP32-S3 sleep-mode documentation:
  <https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/sleep_modes.html>

## Safety and scope

Live testing must use transmissions the operator is authorized to receive,
such as a controlled local test transmitter. The firmware is a receiver; RF
transmission support is outside the project scope.
