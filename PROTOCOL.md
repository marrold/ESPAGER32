# ESPAGER32 serial protocol

Version 1. The web flasher and any other tool configure an ESPAGER32 pager with
these commands over its USB serial port.

## Connection

- The port is the ESP32-S3's built-in USB serial (vendor ID `303a`). The baud
  rate setting has no effect; use 115200.
- Do not toggle DTR and RTS the way flashing tools do, as that can reset the
  chip.
- The pager sleeps when its screen is off and no computer is attached, and may
  be slow to notice a new connection. If `hello` gets no answer, ask the user to
  press a button on the pager, then try again.

## Framing

- Send one command per line, ending in `\n`. A `\r` is ignored. The limit is
  8192 characters.
- Send one command and wait for its reply before sending the next.
- A reply is zero or more data lines starting with `= `, then a line that is
  either `OK` or `ERR <reason>`.
- **Ignore every other line.** The pager writes log messages to the same port.
- Command words and setting values are not case sensitive. Blank lines get no
  reply.
- Reason texts are for people and may change. Only rely on `OK` and `ERR`.

## Handshake

Send `hello` with a fresh random nonce of up to 32 letters, digits, `-` or `_`:

```text
hello 7f3a91
= {"device":"ESPAGER32","protocol":1,"nonce":"7f3a91","firmware":"0.5.1","board":"t-embed-cc1101","features":[]}
OK
```

Accept the device only if `device` is `ESPAGER32`, `protocol` is a version you
support, and `nonce` matches the one just sent. Repeat the command about once a
second for several seconds, since the pager may still be starting. This
identifies the firmware; it does not authenticate it. Firmware before 0.8.2,
when the project was called ESPAGE32, gives `ESPAGE32`; accept that too to
recognise older pagers.

`features` contains `all-rics` in builds that can receive unlisted RICs, and
`eventlog` when the event log commands are available.

## Commands

| Command | Effect |
|---|---|
| `hello [nonce]` | Identify the pager |
| `help` | List the commands |
| `ric list` | One line per RIC: `= <ric> <type> notify=<on\|off> remind=<on\|off> muted=<on\|off> priority=<on\|off> <name>` |
| `ric add <ric> personal\|group <name>` | Add a RIC, or change its type or name |
| `ric notify <ric> on\|off` | Off stores pages silently, without lighting the screen |
| `ric remind <ric> on\|off` | Repeat the alert until the page is acknowledged |
| `ric mute <ric> on\|off` | On alerts without sound |
| `ric priority <ric> on\|off` | On always alerts with sound |
| `ric remove <ric>` | Remove a RIC |
| `rubric list` | Rubrics heard or chosen: `= <number> shown\|hidden show\|hide\|default [name]` |
| `rubric show\|hide\|default <number>` | Show or hide a rubric (1 to 95); `default` forgets the choice, which hides it. Needs the PIN |
| `rubric name <number> [name]` | Name a rubric, or with no name list it unnamed; up to 16 characters. A name heard from DAPNET replaces it. Needs the PIN |
| `rubric forget <number>` | Drop a rubric's name, choice and stored news. It returns if heard again. Needs the PIN |
| `timezones` | The time zones `timezone` accepts, with their standard offset: `= Europe/London UTC`, `= Asia/Kolkata UTC+5:30` |
| `freq <MHz>` | Receive frequency, for example `freq 439.9875` |
| `get [setting]` | One line per setting: `= <setting> <value>` |
| `set <setting> <value>` | Change a setting |
| `config export` | The whole configuration as one line of JSON |
| `config import <json>` | Apply a configuration, given on one line |
| `messages export` | One line of JSON per stored message, oldest first |
| `messages begin` | Start collecting messages to restore |
| `messages add <json>` | Collect one message |
| `messages commit` | Replace all stored messages with those collected |
| `unlock <pin>` | Allow the protected changes (see [PIN](#pin)) on this connection |
| `lock` | End that permission |
| `pin set <pin>` | Set or change the PIN, 4 to 8 digits |
| `pin clear` | Remove the PIN |
| `log export` | The event log, oldest first: `= 2026-11-29T22:29:00Z Booted (Power on)` |
| `log clear` | Delete the event log |
| `reboot` | Reply `OK`, then restart. The clock is kept |

Changes take effect and are saved immediately. `ERR could not save` means
nothing was changed.

A RIC is 1 to 2097151. A name is 1 to 16 printable ASCII characters, without
leading or trailing spaces. Up to 32 RICs can be configured.

A new personal RIC has `notify` and `remind` on. A new group has `notify` on and
`remind` off. Re-adding a RIC keeps both unless its type changes. A silent RIC
never repeats, whatever `remind` says. Repeats use the `reminder` setting, so
`reminder off` stops them all.

`muted` and `priority` start off. A `muted` RIC lights the screen and LEDs
without sound. A `priority` RIC always alerts with sound: it overrides `muted`,
the `mute` setting and `notify off`, and sounds at full volume if the volume is
`0`.

Firmware before 0.5.7 called `notify` `alert`, and a config using `alert` is
still accepted.

## Settings

| Setting | Values | Default |
|---|---|---|
| `volume` | `0` to `10` | `10` |
| `ringtone` | `Nokia SMS`, `Nokia Tone`, `Motorola`, `Beep` | `Beep` |
| `led` | `Off`, `Green`, `Yellow-green`, `Yellow`, `Red`, `Blue`, `Cyan`, `Purple`, `White` | `Green` |
| `reminder` | `off`, `1m`, `5m`, `15m`, `30m`, `1h` | `15m` |
| `brightness` | `1` to `8` | `5` |
| `timeout` | `off`, `15s`, `30s`, `1m`, `5m` | `30s` |
| `keylock` | `on`, `off` | `on` |
| `saver` | `off`, `low`, `high` | `low` |
| `frequency` | `300` to `348`, `387` to `464` or `779` to `928` (MHz) | `438.800` |
| `showall` | `on`, `off`; only with the `all-rics` feature | `off` |
| `mute` | `on`, `off`: no alert sounds, except from priority RICs | `off` |
| `chargelights` | `on`, `off`: show the battery level on the LEDs while on USB power | `on` |
| `theme` | `Blue`, `Cyan`, `Green`, `Lime`, `Yellow`, `Orange`, `Red`, `Pink`, `Purple`, `White`: the screen's accent colour | `Blue` |
| `owner` | Up to 24 printable characters, shown at start-up and in Settings; empty to clear | empty |
| `eventlog` | `on`, `off`: keep the event log (see below) | `off` |
| `german` | `on`, `off`: show DIN 66003 stand-ins `[ \ ] { \| } ~` as Ae Oe Ue ae oe ue ss | `off` |
| `baud` | `512`, `1200`, `2400`: the one POCSAG speed received. Not on the pager's menu | `1200` |
| `rubrics` | `on`, `off`: receive DAPNET rubrics (Skyper news channels) as groups | `off` |
| `rubricric` | The RIC rubric news arrives on, 1 to 2097151 but not `rubricnameric`. Needs the PIN | `4520` |
| `rubricnameric` | The RIC rubric names arrive on, 1 to 2097151 but not `rubricric`. Needs the PIN | `4512` |
| `rubricselect` | Rubrics are hidden until chosen. `open`: the owner can also choose on the pager. `locked`: only `rubric` commands or `rubric_choices` can. Needs the PIN | `open` |
| `timezone` | Local time, as an IANA name such as `Europe/London`, ignoring case. `timezones` lists the choices; summer time follows each zone's rules | `UTC` |
| `dst` | Summer time: `auto` follows the zone's rules, `off` never applies it, and `+0:30`, `+1` or `+2` add that much all year | `auto` |
| `dedupe` | `off`, `1m`, `5m`, `15m`, `30m`, `1h`: how long repeats of a page are ignored | `30m` |

If the saved frequency is invalid, the pager shows an error and does not start.
It still answers these commands, but refuses any change until the frequency is
valid. Setting a valid one lets it start.

## Configuration JSON

`config export` returns this on a single line:

```json
{
  "version": 1,
  "settings": {
    "volume": 10, "ringtone": "Beep", "led": "Green", "reminder": "15m",
    "brightness": 5, "timeout": "30s", "keylock": true, "saver": "low",
    "frequency_hz": 438800000, "dedupe": "30m", "mute": false,
    "chargelights": true, "theme": "Blue", "german": false, "eventlog": false,
    "baud": 1200, "rubrics": true, "rubric_ric": 4520, "rubric_name_ric": 4512,
    "rubric_select": "open", "timezone": "Europe/London", "dst": "auto", "owner": ""
  },
  "rics": [
    {"ric": 88, "type": "personal", "name": "Alex", "notify": true, "remind": true,
     "muted": false, "priority": true},
    {"ric": 1000, "type": "group", "name": "Weather", "notify": true, "remind": false}
  ],
  "rubric_choices": {"shown": [28], "hidden": []},
  "rubric_names": {"28": "Ham news"}
}
```

`settings` holds every setting in the table above. `showall` is there only in
builds with the `all-rics` feature.

On import:

- `version` is required. `settings`, `rics`, `rubric_choices` and
  `rubric_names` are each optional.
- `rubric_names` is `{"28": "Ham news", "5": ""}`: every known rubric, named or
  not, and replaces them all. A rubric left out is forgotten, and its stored
  news deleted.
- `rubric_choices` is `{"shown": [3, 31], "hidden": [7]}` and replaces every
  rubric choice; rubrics in neither list are hidden. The settings
  `rubricric`, `rubricnameric` and `rubricselect` are spelt `rubric_ric`,
  `rubric_name_ric` and `rubric_select` in the JSON.
- Settings left out keep their current values.
- A `rics` list **replaces** the whole list; `[]` removes every RIC. `notify` and
  `remind` may be left out to take the defaults for the type, and `muted` and
  `priority` to leave them `false`.
- The frequency is `frequency_hz`, in hertz. `keylock` and `showall` are
  `true` or `false`.
- Any invalid value, or an unknown setting, rejects the whole import.
- `showall: true` is rejected by builds without the `all-rics` feature.

## PIN

A pager with a PIN refuses to change its RICs, rubric RICs, rubric names,
rubric choices and choice mode, frequency, baud rate or owner until `unlock` is
given the PIN. That covers the `ric` commands except `list`, `freq`, the
matching `set` commands, the `rubric` commands except `list`, and any
`config import` that would change any of them. In `open` mode the owner can
still show and hide rubrics on the pager itself. They reply
`ERR locked: unlock <pin> first` and change nothing. Other settings, messages
and reading are not protected.

- `hello` lists `pin` in `features` and reports `"pin": true` if one is set.
- `unlock` lasts until `lock`, a restart, or 5 minutes without a command.
  Changing or clearing the PIN needs it unlocked first.
- After three wrong PINs each attempt waits longer, doubling from 1 second to 5
  minutes: `ERR wait <n> s`. The count survives a restart.
- Only a salted SHA-256 hash is stored. The PIN cannot be shown or cleared on
  the pager. Erasing the pager removes it, along with everything else; an
  upgrade keeps it.

## Messages

Pagers that support the `messages` commands list `messages` in `features`. Each
message is one JSON object:

```json
{"ric":88,"function":3,"received":"2026-11-28T14:05:12","read":false,
 "acknowledged":false,"rssi":-72,"corrected_bits":0,"lost_codewords":0,
 "text":"Dinner is at 8"}
```

- `ric`, `function` (0 to 3) and `text` (up to 1024 bytes) are required.
- `received` is the pager's local time (from `timezone` and `dst`) when it was
  stored, or `null` if the clock was not set.
- Rubric news uses made-up RICs above the real range: `2097152` plus the rubric
  number (1 to 95). It also has `"slot"`, the news number, which a newer item
  with the same number replaces.
- `read` defaults to `false` and `acknowledged` to `true`. An unacknowledged
  message can repeat its alert.
- `rssi`, `corrected_bits` and `lost_codewords` are left out if not recorded.

Nothing changes until `messages commit`. It takes up to 250 messages, and an
empty collection removes them all. Allow 30 seconds for `messages export` and
`messages commit`.

## Backup file

The web flasher saves one JSON object:

```json
{"format": "espager32-backup", "version": 2, "created": "2026-11-28T14:10:00.000Z",
 "firmware": "0.5.5", "config": {"version": 1}, "messages": []}
```

`config` is as returned by `config export`, and `messages` holds the objects
above. Backups made before 0.8.2 have the format `espage32-backup` and are
still accepted.

## Updating firmware

Settings, RICs and rubric names are held in the NVS partition, **0x9000 to
0xE000**. Messages and the event log are in a separate LittleFS partition.

An updater must not erase the whole chip, and must not write over NVS. The
merged image covers that range with blank data, so either write it in two parts,
as `tools/flash.py` does (`0x0` to `0x9000`, then from `0xE000`), or export the
configuration first and import it afterwards.

## Event log

With `eventlog on` the pager keeps a short text log in flash, `/events.log`,
one line per event with a UTC time. Nothing is logged until the clock is set.
Then it logs the boot time (the clock less the time since start-up), the
battery level, and afterwards:

- `Battery 80%` on battery at 100, 90, 80 ... 10 and 5%, going down.
- `Battery 60% (charging)` on charge at the same levels, going up.
- `On charge, battery 23%` and `Off charge, battery 100%` when a charger comes
  or goes, seen twice running two seconds apart.

Each level is logged once per direction, so a reading wavering across one is not
logged again. While the screen is off the battery is read once a minute. Past
16 KB the older half is dropped. Nothing is shown on the pager.

