# T-Embed CC1101 POCSAG Receiver

Independent firmware for a LilyGo T-Embed CC1101 POCSAG receiver. The project
is at Stage 2: it receives and displays 1200-baud pages, beeps for each one, and
supports manual deep sleep. Messages and Settings are still placeholders.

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

The current receiver image is `artifacts/stage2-clean-merged.bin`, which contains the
bootloader, partition table, Arduino boot application, and firmware at their
correct offsets:

```sh
esptool.py --chip esp32s3 --port /dev/ttyACM0 write_flash 0x0 artifacts/stage2-clean-merged.bin
```

Alternatively, flash the individual images of the earlier Stage 2 build:

```text
0x0000   stage2-bootloader.bin
0x8000   stage2-partitions.bin
0xe000   stage2-boot_app0.bin
0x10000  stage2-firmware.bin
```

The correct serial port may differ from `/dev/ttyACM0`.

## Alerts

The speaker beeps once for each received page.

## Controls

- Rotate the encoder: move the selection.
- Press the encoder: open or activate the selection.
- Press Back: return to the main menu.
- Select `Power` then `Deep sleep`: shut down the display and shared peripheral
  rail and enter deep sleep.
- Press Back to wake from deep sleep.

GPIO0 is both the encoder button and a boot-strapping input. Do not hold the
encoder button while resetting or powering on the board.

## Stage 2 receiver

The current build continuously listens for 1200-baud POCSAG (the rate MMDVM transmits) at 438.800 MHz on
the 434 MHz antenna path. Open `Receive` to see CC1101 identity/status. A valid
page automatically opens that screen and displays its RIC, function and
payload. USB serial also logs the CC1101 identity and each completed page.

The Receive screen refreshes RSSI, GDO0 edges per second, sync count, buffer
overflows, and the CC1101 state (`0D` is receive) every second.

