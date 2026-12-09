

# <img src="web/logo.svg" alt="" height="30"> ESPAGER32

The ESPAGER32 firmware turns a [LilyGo T-Embed CC1101](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101) into a POCSAG pager, for use with [DAPNET](https://hampager.de/) or other networks.

Install it, set it up and read the user guide at **<https://marrold.github.io/ESPAGER32/>**.

<p align="center">
  <img src="web/screens/device-home.webp" width="66%"
    alt="A T-Embed CC1101 running ESPAGER32, showing the home screen with one new message in the Inbox">
</p>

## Features

- Personal and group RICs, with an inbox and a list per group
- Alerts with sound, LEDs and reminders; mute, silent and priority RICs
- Messages kept in flash, with reception time and signal strength
- Clock set from DAPNET time pages, with time zone and daylight savings time
- DAPNET rubrics
- Screen lock, battery saver and charging lights
-  Receives on 300–348, 387–464 or 779–928 MHz - Check with your local regulations before using a frequency.
-  Supports 512, 1200 or 2400 baud
- Optional PIN to protect the configuration
- Web flasher for installing, configuring and backing up
- Battery lasts ~5 days with UK levels of traffic* 

## Flashing

The easiest way is the web flasher, in desktop Chrome or Edge:
<https://marrold.github.io/ESPAGER32/#programming>

Or download `espager32-<version>-merged.bin` from
[Releases](https://github.com/marrold/ESPAGER32/releases) and flash it yourself:

```sh
esptool.py --chip esp32s3 write_flash 0x0 espager32-<version>-merged.bin
```

That erases saved settings, because the image covers their area with blank
data. To upgrade and keep them, use
`tools/flash.py espager32-<version>-merged.bin /dev/ttyACM0` from this
repository, which writes the same image but skips that area. Stored messages
are kept either way.

Each release also has the ELF file, for debugging, and a `.sha256` file with
the checksums.

## Configuring

Connect the pager to the [web flasher](https://marrold.github.io/ESPAGER32/#programming)
to set its RICs, frequency and other settings, back it up or restore it.

Or use the serial commands in [PROTOCOL.md](PROTOCOL.md) over the USB port at
115200 baud, for example:

```text
ric add 88 personal Alex
freq 438.800
```

## Battery Life

The current battery life is approximately 5 days with UK levels of DAPNET traffic. This  is adequate, but not exceptional.  

The main parasitic load is the addressable RGB LEDs on the unit. These pull around 7mA even when "off", and whilst the 3.3v rail they're on can be switched off, its shared with the CC1101 radio which doesn't help us.

The [schematics](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/tree/master/hardware) imply that it might be possible to swap the CC1101 onto the permanent feed by moving a single component to some empty pads, but the location of these are unconfirmed - an [issue](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/issues/87) has been opened on the LilyGo repo to request more information.

The alternative is to either remove the RGB LEDs entirely, or study the schematics and come up with a better idea. 

## Licence

GNU Affero General Public License v3.0 or later ([LICENSE](LICENSE)). The
firmware uses Bruce's modified TFT_eSPI, under the same licence, and Google's
Material Symbols icons (Apache 2.0). The web flasher includes esptool-js
(Apache 2.0), pako (MIT) and GitHub Corners (MIT).

Developer notes are in [DEVELOPMENT.md](DEVELOPMENT.md).
