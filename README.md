# T-Embed CC1101 POCSAG Receiver

Independent firmware for a LilyGo T-Embed CC1101 POCSAG receiver. The project
is at Stage 3: pager UI and message storage.

See [PLAN.md](PLAN.md) for the roadmap and [PROGRESS.md](PROGRESS.md) for the
current implementation and hardware-test status.

## Build

The display library comes from a local Bruce checkout in `firmware/`, which is
not part of this repository. Fetch the tested revision first:

```sh
git clone https://github.com/BruceDevices/firmware.git firmware
git -C firmware checkout 2b6ba4d490bfcf94ce2574c6154537dbd5838c3d
```

Install PlatformIO Core, then run:

```sh
pio run
```

The pinned environment is `t-embed-cc1101` in `platformio.ini`. PlatformIO
downloads the ESP32 Arduino platform automatically and builds against the
Bruce-patched TFT_eSPI 2.5.43 source retained under `firmware/lib/TFT_eSPI`.
The receiver, POCSAG decoder, UI, storage, and power logic remain independent.

The display dependency and startup sequence are derived from Bruce firmware,
which is distributed under GNU AGPLv3; see `firmware/LICENSE`. TFT_eSPI also
retains its upstream license notices in its source tree.

## Upload with PlatformIO

Connect the board over USB and run:

```sh
pio run --target upload
pio device monitor --baud 115200
```

## Flash a packaged image

The current image is `artifacts/stage4a-merged.bin`. Flash it with the helper,
which skips the settings (NVS) partition so saved settings survive:

```sh
tools/flash.py artifacts/stage4a-merged.bin /dev/ttyACM0
```

Writing the merged image directly at offset 0 also works but erases saved
settings. Stored messages survive either way. The serial port may differ.

## Controls

| Control | Action |
|---|---|
| Turn the wheel | Slide between menu items, messages, and long-text screens; choose options |
| Press the wheel | Open the selection, or a message's options |
| Hold the wheel | List options: mark all read, delete all |
| Back button | Go back; wakes the pager from deep sleep |

The home menu holds Unread, Read, Settings, Screen off, and Power off. Settings
covers volume, ring tone, LED alert colour, key lock, and diagnostics. A page
arriving while the home menu is shown opens immediately and stays unread until
marked read. On other screens it appears as a banner. Each new page plays the ring tone once and
lights the LED ring.

The pager keeps 50 messages in internal flash. When full it removes the oldest
read message first, then the oldest unread one. An identical page to the same RIC
within a minute of the last is ignored.

GPIO0 is both the wheel button and a boot-strapping input. Do not hold it while
resetting or powering on the board.

## Screen off and key lock

The screen turns off through `Screen off`, or after a configurable idle time
(`Auto lock`, 30 seconds by default). Reception continues. With key lock off, a
wheel or Back press turns it on. With key lock on (the default), a first press
turns the screen on, a second press starts unlocking, and the wheel must then
move the dot to one end and the other within six seconds. A new page lights the
screen and is shown; untouched, it turns off again after ten seconds.

## Sleep

With the screen off, the processor light sleeps and the radio listens by itself,
waking it on a sync word or a button press. It does **not** sleep while connected
to a computer over USB (a charger is intended not to count). `Sleep: Off` in
Settings disables it. Diagnostics shows sleep and wake counts.

If flashing fails because the pager is asleep, wake it with a button and retry,
or hold the wheel button while plugging it in to enter the bootloader.

## Clock

The menu bar shows `--:--` until a valid time page has been received.

An AlphaPoc time page sets the clock: function 3, to RIC 224 (local time) or 216
(UTC, used only until local time has been received). The text is
`YYMMDDHHMMSS` (or DAPNET's `YYYYMMDDHHMMSS`) followed by the time as
`yymmddhhmmss`. Time pages are not stored and do not beep. Messages received
once the clock is set show their reception time. The clock survives deep sleep
but not loss of power or a reset by flashing.

## Receiver

The pager continuously listens for 1200-baud POCSAG (the rate MMDVM transmits)
at 438.800 MHz. Capture and decoding run on core 0; the display and storage run
on core 1. `Settings` then `Diagnostics` shows radio, storage, and battery state.
USB serial logs start-up details and each received page.
