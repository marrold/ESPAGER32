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

The current image is `artifacts/stage4f-merged.bin`. Flash it with the helper,
which skips the settings (NVS) partition so saved settings survive:

```sh
tools/flash.py artifacts/stage4f-merged.bin /dev/ttyACM0
```

Writing the merged image directly at offset 0 also works but erases saved
settings. Stored messages survive either way. The serial port may differ.

## Controls

| Control | Action |
|---|---|
| Turn the wheel | Slide between menu items and messages; scroll long text vertically; choose options |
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

The screen turns off through `Screen off`, or after `Timeout` (30 seconds by
default). Reception continues. With key lock off, a wheel or Back press turns it
on. With key lock on (the default), a first press turns the screen on, a second
press starts unlocking, and the wheel must then move the dot to one end and the
other within six seconds. The wheel is then ignored until it pauses briefly. A new page lights the screen and is shown; untouched,
it turns off again after ten seconds when locked or woken by that page.

## Message details

Each message shows its reception date and time once the clock has been set. Press
the wheel and choose `Info` for the full timestamp, RIC, function, length, status,
reception errors, and message number.

## Repeating alert

A page is acknowledged by marking it read, deleting it, or pressing Back or
choosing Cancel after it has been on screen unlocked. Until then the sound and
LEDs repeat every `Remind` interval (15 minutes by default, or off). A screen
timeout does not acknowledge. `Brightness` sets the backlight, 1 to 8 (default 5). The processor runs at
80 MHz, and the unused NFC controller is held in reset.

## Battery saver

| Level | Behaviour with the screen off |
|---|---|
| Off | Processor keeps running; the radio receives continuously |
| Low (default) | Processor light sleeps; the radio receives continuously and wakes it on a sync word |
| High (experimental) | The radio also sleeps, checking for a preamble about every 300 ms |

In High, a transmission whose preamble is missed is probably lost. Neither sleep
level applies while connected to a computer over USB (a charger is intended not
to count). Diagnostics shows sleep and wake counts. Wi-Fi and Bluetooth are
never started.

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
