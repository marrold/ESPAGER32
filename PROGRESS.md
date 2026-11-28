# T-Embed CC1101 POCSAG Receiver Progress

Last updated: 2026-11-28

## Current status

**Phase:** Stage 2 receives and displays live 1200-baud pages from MMDVM and
beeps for each one. Weak-signal range testing and a RAM page buffer are pending.

The independent PlatformIO project now contains board initialization, a basic
encoder-driven UI, placeholder screens, manual deep sleep, and a unit-tested
POCSAG decoding core. The Debian 12 x86-64 build VM at
`/opt/t-embed-pocsag` is the sole build/test worker. It successfully produced
the current artifacts with PlatformIO Core 6.2.0, pioarduino 55.03.39,
Arduino-ESP32 3.3.9, and Bruce's patched TFT_eSPI 2.5.43 implementation.

## Overall milestones

- [x] Define project goal and four-stage roadmap.
- [x] Identify the main board pins from the reference firmware.
- [x] Identify shared SPI and shared peripheral-power constraints.
- [x] Outline the POCSAG capture and decoding pipeline.
- [x] Identify CC1101/ESP32 wake-up as the main Stage 4 technical risk.
- [x] Prepare a remote PlatformIO/Docker build worker.
- [ ] Stage 1: code complete; physical UI and sleep/wake validation pending.
- [ ] Stage 2: receiver path implemented; physical RF validation pending.
- [ ] Stage 3: pager UI, filtering, and persistence.
- [ ] Stage 4: measured power optimization and radio wake.

## Stage 1 checklist

- [x] Create an independent PlatformIO project.
- [x] Add the board pin map.
- [x] Initialize USB serial logging.
- [x] Initialize shared SPI with all inactive CS pins high.
- [x] Bring up the ST7789 display.
- [x] Use TFT reset GPIO40 to match Bruce's T-Embed-CC1101 target.
- [x] Read encoder GPIO4/5 reliably.
- [ ] Read encoder push GPIO0 with debounce.
- [ ] Read Back GPIO6 with debounce.
- [x] Implement the screen-state machine.
- [x] Add Receive, Messages, Settings, and Power menu entries.
- [x] Add placeholder screens for non-power entries.
- [x] Put the display and peripherals into a safe state before sleeping.
- [x] Enter deep sleep from the Power menu.
- [x] Wake from GPIO6.
- [ ] Complete ten consecutive sleep/wake cycles.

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
- [ ] Add a RAM page ring buffer.
- [x] Display the newest received page.
- [x] Validate with controlled RF test transmissions.

## Stage 3 checklist

- [ ] Finalize the page record and timestamp strategy.
- [ ] Add inbox and page-detail screens.
- [ ] Track read/unread state.
- [ ] Add delete and delete-all confirmation.
- [ ] Add archive/save behavior.
- [ ] Store settings in NVS.
- [ ] Implement a journaled page store in LittleFS.
- [ ] Add monitor-all and configured-RIC modes.
- [ ] Add function filtering.
- [ ] Add radio settings UI and validation.
- [ ] Add battery and receiver status indicators.
- [ ] Test interrupted/corrupt storage records.
- [ ] Test full-storage behavior.

## Stage 4 checklist

- [ ] Establish current-measurement equipment and procedure.
- [ ] Record active-screen receive current.
- [ ] Record screen-off continuous receive current.
- [ ] Disable unused ESP32 and board peripherals.
- [ ] Implement light sleep with continuous CC1101 RX.
- [ ] Measure light-sleep current and missed-page rate.
- [ ] Prototype CC1101 sync/FIFO wake signaling on GDO0.
- [ ] Prototype GPIO3 deep-sleep wake.
- [ ] Preserve GPIO15 and RF-switch state through sleep.
- [ ] Measure ESP32 wake-to-FIFO-drain latency.
- [ ] Configure and evaluate CC1101 Wake-on-Radio.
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
| TFT reset wiring | Resolved for POC | GPIO40, matching Bruce's tested target |
| Display library | Resolved for POC | Bruce-patched TFT_eSPI 2.5.43 |
| Saved-page timestamp source | Open | Sequence-only, uptime, RTC, or user-set clock |
| Inbox/archive limits | Open | Choose before Stage 3 storage format is fixed |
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
