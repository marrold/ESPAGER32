# Battery saving ideas

Ideas for saving more power beyond battery saver High. None of these are
implemented. Written 2026-11-30 for firmware 0.8.1; measurements added
2026-12-05.

Battery saver High is reliable: no missed pages seen. The pager wakes about
every 10 minutes for transmissions that are not addressed to it.

## Measured so far

2026-12-05, firmware 0.8.2 in High: almost 6 days from a full charge. The
battery is 1300 mAh, so the average was about 9 mA. That is far more than the
radio estimate below (about 2 mA), so most of the current is probably the rest
of the board while asleep: the ESP32-S3 and PSRAM in light sleep, the 8 WS2812
LEDs (each can draw up to about 1 mA when dark, and they share the GPIO15
rail with the radio), and the amplifier.

Firmware 0.8.3 adds **Sleep current** to Diagnostics: the fuel gauge's average
current, sampled at the 60-second timer wakes after at least two quiet ones,
averaged since the battery saver level last changed. Its resolution is 1 mA
per sample, so it needs an hour or so of samples. Comparing Low with High
splits the current into radio and the rest:

- Low keeps the receiver on, High keeps it on 12.5% of the time.
- Receiver current ≈ (Low − High) / 0.875.
- Radio share in High ≈ 0.125 × receiver current; the rest of High is the
  board.

Firmware 0.8.4 and 0.8.5 run a rail test at boot (from 0.8.6 only in builds
with `-DESPAGER32_RAIL_TEST=1`) (`src/board/rail_test.cpp`),
shown in Diagnostics as **Radio on rail** and **Rail current**, and on serial:

- It writes a marker to a CC1101 register, turns GPIO15 off for a moment with
  every pin to the radio driven low, and reads the register back. Marker kept:
  the radio has its own supply, so the rail can be turned off while asleep.
  Power-on value back: the radio shares the rail with the LEDs.
- On battery it also measures the board with the rail on and off, about 3.5 s
  each, so boot is about 7 s slower. The difference is what the rail draws with
  the radio idle (about 1.7 mA of it is the radio), the LEDs dark and the
  amplifier quiet. Each phase averages three 1 mA gauge readings, so expect
  about ±1 mA.

**Result, 2026-12-05 (0.8.5):** the radio shares the rail (it came back with
its power-on SYNC1 value). Rail current was 8.7 mA, booted on battery from a
Reboot after the screen had been on. A first try, booted from deep sleep, read
0 mA: the gauge was in its own sleep mode and both phases read the same stale
value. Take away about 1.7 mA for the idle radio and the LEDs and amplifier
draw about 7 mA, about 0.9 mA per LED if it is all LEDs. With the radio's
~2 mA in High, the rail is nearly all of the ~9 mA average: the ESP32-S3's own
sleep current is small.

**Schematic** (LilyGO `hardware/T-Embed-CC1101 V1.0 24-07-29.pdf`): two
ME6217 3.3 V LDOs run from VSYS. U12 is always on and makes VDD3V3 (ESP32-S3,
display, gauge pull-ups, SD, NFC through a ferrite). U2 has its EN on GPIO15
(PWR_EN) and makes VCC3V3, which feeds:

- the 8 WS2812C-2020 LEDs, directly;
- the CC1101 module (U6), through FB2 (600 Ω ferrite). An unfitted (NC)
  footprint next to it would feed it from VDD3V3 instead;
- the MAX98357A amplifier (SPK_VDD), through FB3. An NC footprint (FB5) would
  feed it from VDD3V3. Its SD_MODE is only pulled up through R43 (1 MΩ), so
  no GPIO can shut it down;
- the IR LED, through R39 (0 Ω).

So moving the CC1101's supply from FB2 to the NC footprint (VDD3V3) would let
the firmware turn GPIO15 off while asleep, cutting the LEDs and amplifier and
keeping the radio listening.

The LEDs and amplifier, about 7 mA, are most of the ~9 mA. Options 1 to 3
below only reduce the radio's ~2 mA, so they cannot add more than a day or so.
The big saving needs the radio off the GPIO15 rail, or the LEDs removed, so the
rail can be turned off while asleep.

## Measure first

Only the average (about 9 mA in High) and the rail (8.7 mA) have been
measured; the radio's share below is an estimate. The wakes every 10 minutes
probably cost less than they seem. A rough estimate: a 3-second
transmission every 10 minutes at about 40 mA averages about 0.2 mA. Between
wakes, the radio's wake-on-radio cycle (on 12.5% of the time at about 15 mA,
so about 2 mA) plus the board's sleep current likely cost more.

So the ideas below are ranked by likely savings, not by whether they deal with
the wakes.

## 1. Let the radio give up early on a quiet channel

Probably the biggest win.

In High, `MCSM2 = 0x08` (`beginSleepListen` in
`src/radio/pocsag_receiver.cpp`) keeps the receiver on for the full window,
37 ms every 300 ms at 1200 baud, even with nothing on air.

Change:

- Set `RX_TIME_RSSI` in `MCSM2` (`0x18`).
- Set a carrier-sense threshold in `AGCCTRL1`.

The CC1101 then goes back to sleep within about a millisecond when there is no
carrier. Most windows are empty, so the radio's average current could fall
several-fold.

Risk: weak signals. If the threshold is too high, distant pages are missed.
Range-test against the transmitter.

## 2. Sleep the ESP32 while a transmission is received

Probably the safest change, and the smallest.

When a sync word wakes the pager, `PocsagReceiver::listen()` checks the radio
every 5 ms with the CPU awake for the whole transmission.

Change:

- Set GDO0 to the RX FIFO threshold signal (`IOCFG0 = 0x00`).
- Set `FIFOTHR` to around 48 bytes.
- Light-sleep between FIFO reads, waking on GDO0 (about every 320 ms at
  1200 baud).

This cuts the cost of every wake, including the ones every 10 minutes, by
probably 80–90%.

## 3. Listen only to our own frame

This deals with the wakes directly; it is how commercial pagers save power.

A RIC can only appear in frame `RIC & 7` of each batch. Batches come every
544 bits (453 ms at 1200 baud). After the first sync, the pager only needs to
be awake for:

- each batch's sync word
- its own frame
- the frames that follow while a message to it is still running

Both chips could sleep for about 80% of a long transmission.

It is harder to get right:

- Timing has to stay accurate from batch to batch.
- Every RIC watched adds frames: groups, rubrics (4512, 4520), the time page,
  priority RICs.
- Mistakes lose pages silently.

Only worth doing after 1 and 2, and if measurements show the wakes still
matter.

## Smaller options

- **Longer wake-on-radio period.** Currently half the preamble
  (`src/radio/baud.h`). About 75% would still catch every preamble, but saves
  only about a third of the radio's on-time and leaves less margin. Option 1
  saves more.
- **The GPIO15 rail.** Not small: the LEDs and amplifier on it draw about
  7 mA, more than everything above. See the schematic notes and step 1 of the
  suggested order.
- **The 60-second timer wake** (`kSleepCheckMs` in `src/main.cpp`) costs
  almost nothing.

## Suggested order

1. Get the radio off the GPIO15 rail: move its supply from FB2 to the unfitted
   VDD3V3 footprint, once its location is confirmed (LilyGO issue
   [#87](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/issues/87)), or remove
   the LEDs. Then have the firmware turn GPIO15 off while asleep. This saves
   about 7 mA, most of the ~9 mA average.
2. Compare **Sleep current** in Low and High to split the remaining current
   into radio and board.
3. Check the diagnostics wake counters (`radioWakes`, `falseWakes`,
   `preambleWakes`) to see how often the pager wakes and why. The wakes every
   10 minutes are probably DAPNET's regular broadcasts, such as the RIC 8
   transmitter ident or time messages.
4. Do option 2.
5. Do option 1, with a range test.
6. Consider option 3 only if measurements still justify it.
