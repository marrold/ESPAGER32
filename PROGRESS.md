# ESPAGER32 Progress

Last updated: 2026-12-09

## Current status

**Phase:** Stages 1 to 3 complete, validated on the hardware and in daily use
(the source is at firmware 0.8.6). Stage 3 still lists function filtering
and radio settings. Stage 4 has started: battery life in
saver High and the GPIO15 rail have been measured (see POWER.md). Weak-signal
range testing is deferred.

The firmware receives and stores pages for personal and group RICs, sets its
clock from DAPNET, receives DAPNET rubrics, and is configured over serial or the
web flasher. 142 native tests cover the decoder, storage, controller, settings,
protocol, time zones, rubrics and event log. Recent builds and tests ran on
throwaway Debian 12 VMs with PlatformIO Core 6.1.19, pioarduino 55.03.39,
Arduino-ESP32 3.3.9, and Bruce's patched TFT_eSPI 2.5.43 implementation. GitHub
Actions workflows that test, build and release the firmware are written but have
not yet run.

## Overall milestones

- [x] Define project goal and four-stage roadmap.
- [x] Identify the main board pins from the reference firmware.
- [x] Identify shared SPI and shared peripheral-power constraints.
- [x] Outline the POCSAG capture and decoding pipeline.
- [x] Identify CC1101/ESP32 wake-up as the main Stage 4 technical risk.
- [x] Prepare a remote PlatformIO/Docker build worker.
- [x] Stage 1: code complete and validated on hardware.
- [x] Stage 2: receiver path implemented and validated on air.
- [x] Stage 3: pager UI, filtering, and persistence.
- [ ] Stage 4: measured power optimization and radio wake.

## Stage 1 checklist

- [x] Create an independent PlatformIO project.
- [x] Add the board pin map.
- [x] Initialize USB serial logging.
- [x] Initialize shared SPI with all inactive CS pins high.
- [x] Bring up the ST7789 display.
- [x] Use TFT reset GPIO40 to match Bruce's T-Embed-CC1101 target. (Later
  dropped: the panel needs no reset pin, and GPIO40 is the speaker's.)
- [x] Read encoder GPIO4/5 reliably.
- [x] Read encoder push GPIO0 with debounce.
- [x] Read Back GPIO6 with debounce.
- [x] Implement the screen-state machine.
- [x] Add Receive, Messages, Settings, and Power menu entries.
- [x] Add placeholder screens for non-power entries.
- [x] Put the display and peripherals into a safe state before sleeping.
- [x] Enter deep sleep from the Power menu.
- [x] Wake from GPIO6.
- [x] Complete ten consecutive sleep/wake cycles.

## Stage 2 checklist

- [x] Choose the initial authorized test frequency: 438.800 MHz.
- [x] Implement minimal CC1101 SPI register access.
- [x] Verify the CC1101 identity/status registers.
- [x] Select the 434 MHz antenna path for 438.800 MHz.
- [x] Configure 2-FSK, 512 baud, deviation, and receive bandwidth.
- [x] Route raw receive data to GDO0/GPIO3.
- [x] Implement non-blocking edge-duration capture.
- [x] Create the native POCSAG test target.
- [x] Implement bit-clock recovery from GDO0 edge durations.
- [x] Implement automatic polarity detection.
- [x] Detect preamble and `0x7CD215D8` sync.
- [x] Frame 32-bit codewords and track batch frame numbers.
- [x] Implement parity and BCH validation/correction.
- [x] Decode RIC and function bits.
- [x] Decode numeric payloads.
- [x] Decode alphanumeric payloads.
- [x] Add a RAM page ring buffer. (Superseded by the stored message log.)
- [x] Display the newest received page.
- [x] Validate with controlled RF test transmissions.

## Stage 3 checklist

Boxes are ticked once built and covered by native tests or a firmware build;
hardware validation is the last item.

- [x] Page record: reception order only, no clock yet.
- [x] Home carousel with Material Symbols icons.
- [x] Message screens, new-page screen, and banner.
- [x] Mark read and unread.
- [x] Delete and delete-all confirmation.
- [x] Archive: dropped; the Read list serves this purpose.
- [x] Keep messages, one checksummed LittleFS file each: 50 personal, 20 per
  group, 250 in all.
- [x] Ignore identical pages repeated within a configurable window (30 minutes
  by default).
- [x] Battery percentage and charging indicator.
- [x] Receive on core 0; UI and storage on core 1.
- [x] Diagnostics screen under Settings.
- [x] Larger message text and horizontal sliding between messages.
- [x] Yes/No confirmation for power off and delete all.
- [x] Set the clock from AlphaPoc time pages and show reception times.
- [x] Beep volume setting, saved to flash.
- [x] Louder alerts and selectable ring tones.
- [x] Clock in a larger menu bar, `--:--` until a time page arrives.
- [x] Equal-height home icons.
- [x] LED ring animation for new pages.
- [x] Replace the approximate Motorola tone using a recording or note list.
  (2026-12-09: transcribed from a recording of a Motorola radio's start-up
  sound; approved from a rendered preview.)
- [x] Screen off and key lock, with a setting.
- [x] Auto lock after configurable inactivity; two-press, both-ends unlock.
- [x] Repeat the alert until acknowledged, with a configurable interval.
- [x] Brightness and screen timeout settings.
- [x] Battery saver levels Off, Low, and High (High not validated).
- [x] Reception date on messages and an Info view.
- [x] Vertical scrolling with a scroll bar for long messages.
- [x] Ignore the wheel after unlocking until it pauses.
- [x] Run at 80 MHz, hold the NFC controller in reset, default brightness 5.
- [x] Boot screen with a placeholder start-up sound.
- [x] LED alert setting with colour choice.
- [x] Softer, pitch-trimmed ring tones (balance to be judged by ear).
- [x] Diagnostics: time since clock set and since the last page.
- [x] Name the project ESPAGER32.
- [x] RIC names and configuration over serial, saved to flash.
- [x] Personal and group RICs, with Inbox and Groups screens.
- [x] Per-RIC alert and reminder choices; per-category message limits.
- [x] Discard unlisted RICs; optional all-RICs build flag.
- [x] Serial protocol with handshake and config import/export.
- [x] Reboot from Settings and serial, keeping the clock.
- [x] Pages received and stored on hardware with RIC setup and groups.
- [x] Web flasher: install, upgrade, configure, back up, restore, erase, PIN.
- [x] PIN protecting RICs, rubric settings, frequency, baud rate and owner.
- [x] Mute, per-group mute and priority RICs; themes; owner; German text.
- [x] Signal strength per message; Rx list with DAPNET transmitter idents.
- [x] Baud rate 512, 1200 or 2400.
- [x] Skyper and Swissphone time pages; UTC clock with time zone and DST.
- [x] DAPNET rubrics: names, news, selection modes, editing on the web page.
- [x] Event log of boots, battery levels and charging (off by default).
- [x] Validate on hardware: rubric names on air, the rubric number shown,
  time zones, the event log, serial commands, and baud rates other than 1200.
- [x] Storage mode (charger shipping mode) in Settings, version 0.5.1.
- [x] Validate storage mode: enter on battery, wake with USB, and refusal while
  on USB. (2026-12-05: entering works; no button wakes it, only USB. The
  screen said to hold PWR, which the board does not have; fixed after 0.8.4.)
- [ ] Add function filtering.
- [ ] Radio settings and validation. (Frequency is configurable.)
- [x] Validate on hardware, including persistence across power loss.

## Stage 4 checklist

- [ ] Establish current-measurement equipment and procedure.
- [ ] Record active-screen receive current.
- [ ] Record screen-off continuous receive current.
- [ ] Disable unused ESP32 and board peripherals.
- [x] Implement light sleep with continuous CC1101 RX. (Built; not yet validated on hardware.)
- [ ] Measure light-sleep current and missed-page rate.
- [x] Prototype CC1101 sync/FIFO wake signaling on GDO0. (Built; not yet validated on hardware.)
- [ ] Prototype GPIO3 deep-sleep wake.
- [ ] Preserve GPIO15 and RF-switch state through sleep.
- [ ] Measure ESP32 wake-to-FIFO-drain latency.
- [ ] Configure and evaluate CC1101 Wake-on-Radio. (Built as battery saver High; evaluation pending.)
- [ ] Test false wakes in RF noise.
- [ ] Complete a controlled 12-24 hour reception test.
- [ ] Compare reception reliability for active, light-sleep, and WOR modes.
- [ ] Estimate battery life from measured current.
- [ ] Select and document the default power mode.

## Open decisions

| Decision | Status | Notes |
|---|---|---|
| Initial receive frequency | Resolved | 438.800 MHz for initial live testing |
| Board hardware revision | Open | Confirm from PCB/label |
| TFT reset wiring | Resolved | No reset pin (`TFT_RST=-1`); the panel starts reliably without one. GPIO40 is the speaker's word select |
| Display library | Resolved for POC | Bruce-patched TFT_eSPI 2.5.43 |
| Saved-page timestamp source | Resolved | DAPNET UTC time pages, shown in the chosen time zone |
| Inbox/archive limits | Resolved | 50 personal, 20 per group, 250 in all |
| Stage 4 battery target | Open | Needed to judge WOR reliability trade-offs |

## Known risks

| Risk | Impact | Planned mitigation |
|---|---|---|
| Display and CC1101 share SPI | Lost radio data or bus contention | Explicit CS control, serialization, keep capture independent of SPI |
| GPIO15 powers several peripherals | Higher sleep current while radio stays powered | Put LEDs/amplifier into low-power state and measure the rail |
| Asynchronous GDO jitter/noise | Bit errors and false frames | Clock recovery, polarity detection, BCH, and regression fixtures |
| Deep-sleep boot latency | CC1101 FIFO overflow or missed page | Measure latency; wake on sync/FIFO threshold; retain light-sleep fallback |
| WOR polling misses POCSAG | Unacceptable missed-page rate | Controlled long-duration comparison against continuous RX |
| Flash writes during reception | Capture loss or storage corruption | Event queues and journaled storage outside timing-critical capture |

## Test evidence

Add dated results here as implementation proceeds.

| Date | Stage | Build/revision | Test | Result | Notes |
|---|---|---|---|---|---|
| 2026-12-09 | Stages 1-3 | Physical board, in daily use | Hardware validation | Pass | Reported working: wheel and Back, sleep and wake, reception on air, rubric names and numbers, time zones, event log, serial commands, baud rates other than 1200, storage mode, and settings and messages kept across power loss |
| 2026-12-05 | Stage 4 | Physical board, 0.8.5 | GPIO15 rail test | Finding | Radio shares the rail with the LEDs; rail draws 8.7 mA with the radio idle (about 7 mA LEDs and amplifier). See POWER.md |
| 2026-12-05 | Stage 4 | VM (Vultr vx1-g-4c-16g-240s): PlatformIO 6.1.19 | Native tests and release build | Pass | 142/142; `espager32-0.8.4-*`; GPIO15 rail test at boot, not yet tested on hardware |
| 2026-12-05 | Stage 4 | VM (Vultr vx1-g-4c-16g-240s): PlatformIO 6.1.19 | Native tests and release build | Pass | 142/142; `espager32-0.8.3-*`; Sleep current in Diagnostics, not yet tested on hardware |
| 2026-12-05 | Stage 4 | Physical board, 0.8.2 | Battery life, saver High | Reference | Almost 6 days from full on 1300 mAh: about 9 mA average. See POWER.md |
| 2026-11-30 | Stage 3 | Physical board, `espager32-0.8.1` via `tools/flash.py` | Flash and start | Pass | Running and decoding DAPNET pages (local time pages ignored as designed); serial commands not yet retested |
| 2026-11-30 | Stage 3 | Physical board, 0.7.8 to 0.8.0 | Serial over USB | Fail | Restarted whenever serial commands arrived: `Config` copies overflowed the 8 KB loop stack. Fixed in 0.8.1 |
| 2026-11-30 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 142/142; `espager32-0.8.1-*` |
| 2026-11-29 | Stage 3 | Physical board | DAPNET rubric news on air | Partial | News on RIC 4520 received and stored; pager showed rubric 29 where the gateway logged 28; names not yet heard |
| 2026-11-29 | Stage 3 | MMDVM DAPNETGateway log | DAPNET traffic review | Finding | Transmitter ident on RIC 8 is plain alphanumeric (`m9rld`); local time pages carry German time |
| 2026-11-28 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 100/100; 612,378 B flash; `espager32-0.5.0-*`; all-RICs variant also builds; not yet tested on hardware |
| 2026-11-27 | Planning | N/A | Reference inspection | Pass | Pin map, shared bus, and power constraints recorded |
| 2026-11-27 | Infrastructure | N/A | Remote worker setup | Pass | Debian 12; PlatformIO 6.2.0; Docker 29.10.0 |
| 2026-11-27 | Stage 1/2 | PlatformIO 6.1.19 | ESP32-S3 release build | Pass | Sprite UI + decoder: 324,481 B flash; 20,392 B RAM |
| 2026-11-27 | Stage 1/2 | Local artifacts | Merge flash images | Pass | Image is 390,432 B and flashes at offset 0x0 |
| 2026-11-27 | Stage 1 | Physical board | Initial display/UI test | Fail | Shapes visible, labels absent, full-screen redraw tears during navigation |
| 2026-11-27 | Stage 2 | Native PlatformIO | POCSAG decoder tests | Pass | 9/9: BCH/parity, 1/2-bit correction, RIC, numeric, alpha, page assembly |
| 2026-11-28 | Stage 1/2 | VM: pioarduino 55.03.39 | ESP32-S3 release build | Pass | 385,826 B flash; 23,452 B RAM; factory image 451,872 B |
| 2026-11-28 | Stage 2 | VM: PlatformIO 6.2.0 | Native POCSAG tests | Pass | 9/9 in 1.73 seconds |
| 2026-11-28 | Stage 1 | VM artifacts | Package complete flash set | Pass | Factory image plus individual binaries and debugging ELF downloaded to `artifacts/` |
| 2026-11-28 | Stage 2 | VM: PlatformIO 6.2.0 | Stream decoder tests | Pass | 11/11 total; includes normal/inverted sync and 512-baud edge reconstruction |
| 2026-11-28 | Stage 2 | VM: pioarduino 55.03.39 | ESP32-S3 release build | Pass | 393,150 B flash; 32,556 B RAM; factory image packaged |
| 2026-11-28 | Stage 2 | Physical board | Live page reception | Fail | No pages received |
| 2026-11-28 | Stage 2 | VM: PlatformIO 6.2.0 | Native tests after receive fixes | Pass | 15/15; adds glitch, pulse skew, sync error, and batch-end cases |
| 2026-11-28 | Stage 2 | MMDVM source review | Transmitter baud rate | Finding | MMDVM sends POCSAG at 1200 baud; receiver changed from 512 to 1200 |
| 2026-11-28 | Stage 2 | Physical board, `stage2-1200-merged.bin` | Live MMDVM pages, 1200 baud, 438.800 MHz | Pass | 8 syncs, 8 alphanumeric pages decoded to RIC 88; strong signal (-16 to -19 dBm); weak-signal range untested |
| 2026-11-28 | Stage 4 | Physical board, `stage4a-*` | Light-sleep reception (now Low) | Pass | Reported working; page counts and current not recorded |
| 2026-11-28 | Stage 4 | Physical board, `stage4c-*` | NFC power-down, 80 MHz, default brightness | Pass | NFC silent in reset; reported looking good |
| 2026-11-28 | Stage 4 | Physical board | Fuel gauge current, screen on | Reference | About 160 mA before 80 MHz, NFC power-down, and lower brightness; sign and USB state not recorded |
| 2026-11-28 | Stage 4 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 65/65; no Wi-Fi or Bluetooth start functions linked; `stage4b-*`; not yet tested on hardware |
| 2026-11-28 | Stage 4 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 58/58; light sleep and auto lock; `stage4a-*`; not yet tested on hardware |
| 2026-11-28 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 55/55; 556,182 B flash; `stage3d-*`; not yet tested on hardware |
| 2026-11-28 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 47/47; 534,478 B flash; `stage3c-*`; not yet tested on hardware |
| 2026-11-28 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests and release build | Pass | 46/46; 535,898 B flash; `stage3b-*`; not yet tested on hardware |
| 2026-11-28 | Stage 3 | VM: PlatformIO 6.2.0 | Native tests | Pass | 37/37, adding message log, navigation, and text wrapping |
| 2026-11-28 | Stage 3 | VM build | ESP32-S3 release build | Built | 519,746 B flash; `stage3-*`; not yet tested on hardware |
| 2026-11-28 | Stage 1/2 | Physical board | Non-blocking serial, page beep, deep sleep | Pass | UI responsive and overflow count zero with serial unread; beep quiet; sleep and wake fine |
| 2026-11-28 | Stage 2 | VM build | Remove serial diagnostics, raise beep volume | Built | `stage2-clean-*`; not yet tested on hardware |
| 2026-11-28 | Stage 2 | VM: pioarduino 55.03.39 | ESP32-S3 release build | Pass | 394,006 B flash; 32,604 B RAM; `stage2-rxfix-*`; not yet tested on hardware |

## Change log

### 2026-11-27

- Created the project plan.
- Created this progress tracker.
- Recorded the initial hardware assumptions, milestones, open decisions, and
  technical risks.
- Prepared the temporary remote build worker and reserved its project workspace.
- Added the independent PlatformIO ESP32-S3 project and pinned TFT_eSPI.
- Implemented board startup, shared SPI deselection, UI input, stub screens, and
  GPIO6 deep-sleep wake.
- Produced individual flash images, ELF output, and a merged Stage 1 binary.
- Recorded remote first-run framework unpacking as pending recovery; completed
  the verification build locally in an isolated PlatformIO environment.
- Diagnosed the first physical UI test: TFT_eSPI font 2 was not compiled in and
  full-screen menu redraws caused tearing. Enabled font 2 and changed selection
  updates to repaint only the affected rows.
- After diagonal scan-line tearing remained, matched Bruce's 80 MHz TFT clock
  and changed row rendering to an off-screen sprite followed by one contiguous
  transfer per affected row.
- A second physical test still showed diagonal tearing. Identified that the
  project was using stock TFT_eSPI on Arduino-ESP32 2.0.17, not Bruce's actual
  display runtime. Switched the embedded environment to Bruce's pioarduino
  55.03.39 platform, matching Arduino libraries package, and patched local
  TFT_eSPI 2.5.43 source; rebuild and physical validation follow.
- Matched Bruce's repeated ST7789 rotation command for reliable panel startup.
- Added the independent POCSAG BCH/parity, address, payload, and page-assembly
  core with a native PlatformIO test environment and nine passing tests.

### 2026-11-28

- Recovered the Debian build worker and made it the sole build/test host.
- Completed a clean VM build using the same pioarduino platform, Arduino-ESP32
  version, display clock, panel pins, and patched TFT_eSPI implementation used
  by Bruce.
- Matched Bruce's exact panel startup sequence: GPIO40 reset, rotation,
  inversion, then repeated rotation.
- Re-ran all nine POCSAG native tests successfully on the VM.
- Downloaded the VM-built application, complete factory image, component
  images, debugging ELF, and recorded VM-computed SHA-256 checksums.
- Set the initial Stage 2 receive channel to 438.800 MHz and selected the
  board's 434 MHz antenna path.
- Added a minimal shared-SPI CC1101 driver with identity detection and a
  continuous asynchronous 2-FSK receive profile for 512-baud POCSAG.
- Added interrupt-driven GDO0 edge capture, adaptive edge-to-bit recovery,
  preamble/sync detection, automatic polarity detection, and batch framing.
- Connected decoded pages to a live Receive screen that automatically shows
  the latest RIC, function, payload, sync count, and overflow count.
- Replaced edge-run rounding with majority-vote bit windows locked to rising
  edges, because simulated jitter, glitches, and pulse skew broke reception.
- Allowed two sync-word bit errors, limited how long a preamble stays valid,
  and finished pages when no further batch follows.
- Disabled CC1101 sync/carrier-sense qualification in asynchronous mode.
- Added live RSSI, edge rate, sync, overflow, and radio state diagnostics.
- Expanded the VM-native suite to 11 passing tests and packaged a complete
  `stage2-*` flash set.

### 2026-11-29 to 2026-11-30

- Firmware 0.6 to 0.8.1: web flasher restyle, PIN, themes, owner, German text,
  mute and priority, RSSI and the Rx list, baud rates, Skyper and Swissphone
  time pages, DAPNET rubrics, transmitter idents, UTC clock with time zone and
  DST, the General settings section, and the event log.
- Fixed a restart on every serial command (0.7.8 to 0.8.0) by moving rubric
  names to the heap and raising the loop stack to 16 KB.
- Added a `?noserial` recovery mode to the web flasher.
- Renamed the project ESPAGER32 (0.8.2). The firmware reports the new name;
  the web page and `config.py` also accept the old one, and old backups and
  release images still load.

### 2026-12-08 to 2026-12-09

- Web flasher: a Home page with pictures of the pager running ESPAGER32
  (rendered screens on LilyGo's photo), a user guide (Docs), a logo, a GitHub
  link and dark mode by default. The flasher itself is now the Programming page.
- GitHub Actions: every pull request and push to `main` runs the native tests
  and builds the firmware; tagged releases also do, and publish the ELF and
  checksums with the merged image. Not yet run, as the repository is not yet on
  GitHub.
