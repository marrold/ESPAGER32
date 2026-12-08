#!/usr/bin/env python3
"""Render every ESPAGER32 screen with example pages, and a navigation tree.

The pictures come from the firmware's own controller and renderer, compiled for
this computer with a stand-in for the display library (tools/screens/). Each
screen is reached by replaying wheel and button input, and the script fails if
the controller does not end up where expected.

Needs g++, Pillow, and the TFT_eSPI checkout used by the firmware build.

    tools/render_screens.py [--out DIR] [--scale N]
"""

import argparse
import calendar
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SHIM = ROOT / "tools" / "screens"
LIBRARY = ROOT / "firmware" / "lib" / "TFT_eSPI"
SOURCES = [
    "audio/ringtones.cpp",
    "clock/time_page.cpp",
    "clock/time_zone.cpp",
    "config/ric_table.cpp",
    "config/rubrics.cpp",
    "storage/message_log.cpp",
    "ui/controller.cpp",
    "ui/renderer.cpp",
    "ui/text_layout.cpp",
]


def at(day, hour, minute):
    return calendar.timegm((2026, 11, day, hour, minute, 0))


# Example configuration: (RIC, type, notify, repeat, name).
RICS = [
    (88, "personal", 1, 1, "Alex"),
    (1234, "personal", 1, 0, "Workshop"),
    (1000, "group", 1, 0, "Weather"),
    (2000, "group", 1, 1, "Fire team"),
    (3000, "group", 0, 0, "News"),
    (4000, "group", 1, 0, "Maintenance crew"),
]

# Example receptions, newest first: (RIC, RSSI, kind, clock, seconds ago, and
# for a transmitter ident its name). Kinds: 0 stored, 1 repeat ignored, 2 not
# configured, 3 clock, 4 rubric, 5 transmitter ident.
RECEPTIONS = [
    (88, -71, 0, at(28, 14, 4) + 12, 48),
    (8, -79, 5, at(28, 14, 4) + 3, 57, "db0abc"),
    (224, -74, 3, at(28, 14, 4), 60),
    (8, -102, 5, 0, 300, "dl-sbg-zentral"),
    (1000, -83, 1, at(28, 13, 58) + 40, 400),
    (77, -96, 2, at(28, 13, 51) + 5, 830),
    (2000, -88, 0, 0, 3700),
]

# Example stored pages, oldest first: (RIC, function, time, read, text).
PAGES = [
    (1000, 3, at(27, 18, 0), 1, "Tonight: dry and clear, low of 2C. Light frost inland."),
    (88, 3, at(27, 19, 42), 1, "Dinner is at 8. Can you bring some bread?"),
    (3000, 3, at(28, 8, 0), 0, "Headlines: new cycle path opens on the riverside today."),
    (1234, 3, at(28, 9, 15), 1,
     "The parts you ordered have arrived. Collect them from the front desk before "
     "5pm today, or on Monday morning after 8:30. Please bring the order number "
     "4471 and a bag, as there are three boxes."),
    (2000, 3, at(28, 11, 30), 0, "Drill moved to 19:00 Tuesday. Reply to confirm."),
    (1000, 3, at(28, 12, 0), 0, "Yellow warning: strong winds from 18:00 until midnight."),
    (88, 3, at(28, 13, 48), 0, "Running 10 minutes late, see you at the station."),
]

NEW_PAGE = (88, 3, at(28, 14, 5), "Train is on time. Platform 2.")
SECOND_PAGE = (2000, 3, at(28, 14, 6), "URGENT: all available crew to the station.")


def command(*fields):
    return "\t".join(str(field) for field in fields)


def setup(rics=RICS, pages=PAGES):
    lines = ["reset", command("clock", at(28, 14, 5))]
    lines += [command("ric", *ric) for ric in rics]
    lines += [command("page", *page) for page in pages]
    return lines


def incoming(page):
    return command("incoming", *page)


def turn(steps):
    return command("turn", steps)


class Screen:
    def __init__(self, key, title, expect, steps=(), parent=None, action="",
                 base=None, finish="shot"):
        self.key = key
        self.title = title
        self.expect = expect          # What the controller should report.
        self.steps = list(steps)      # Input after the parent's.
        self.parent = parent          # None keeps it out of the tree.
        self.action = action          # Label on the line from the parent.
        self.base = base              # Starting state, if not the parent's.
        self.finish = finish          # "shot", or a full-screen message.


def screens():
    S = Screen
    storage = command("notice", "{}", "Hibernating", "To wake, connect USB")
    unplug = command("notice", "{}", "Unplug USB first", "Then choose Hibernate again")
    stayed = command("notice", "{}", "Hibernate failed", "The power stayed on")
    to_settings = [turn(2), "press"]
    empty = setup(pages=[])
    unconfigured = setup(rics=[], pages=[])
    yes = [turn(-1), "press"]     # "No" is selected at first.
    RUBRICS = setup() + [
        command("rubric", 1, "DAPNET news"), command("rubric", 2, "Sport"),
        command("news", 1, 1, at(28, 13, 40), 0, "Transmitter DB0ABC back on air after maintenance"),
        command("news", 1, 2, at(28, 9, 15), 1, "Contest this weekend on 70 cm"),
        command("news", 2, 1, at(28, 12, 0), 0, "Results from the weekend fox hunt are online"),
    ]
    all_read = setup(pages=[(r, f, t, 1, x) for r, f, t, _, x in PAGES])

    return [
        # The navigation tree.
        S("boot", "Start-up", "Home", parent="", base=setup(), finish="boot"),
        S("home", "Home: Inbox", "Home", parent="boot", action="after start-up"),

        S("inbox", "Inbox", "List", ["press"], "home", "press"),
        S("inbox-long", "Long message", "List", [turn(1)], "inbox", "turn"),
        S("inbox-scrolled", "Long message, scrolled", "List", [turn(2)],
          "inbox-long", "turn again"),
        S("message-menu", "Message options", "Menu", ["press"], "inbox", "press"),
        S("message-info", "Info", "Info", [turn(2), "press"], "message-menu", "Info"),
        S("list-menu", "List options", "Menu", ["hold"], "inbox", "hold"),
        S("unread-only", "Unread only", "List", ["press"], "list-menu", "Unread only"),
        S("confirm-read", "Confirm: delete read", "Confirm", [turn(2), "press"],
          "list-menu", "Delete all read"),
        S("confirm-all", "Confirm: delete inbox", "Confirm", [turn(3), "press"],
          "list-menu", "Delete all"),

        S("home-groups", "Home: Groups", "Home", [turn(1)], "home", "turn"),
        S("groups", "Groups", "Groups", ["press"], "home-groups", "press"),
        S("group", "Group messages", "List", ["press"], "groups", "press"),
        S("group-menu", "Group list options", "Menu", ["hold"], "group", "hold"),
        S("confirm-group", "Confirm: delete group", "Confirm", [turn(4), "press"],
          "group-menu", "Delete all"),

        S("home-settings", "Home: Settings", "Home", [turn(2)], "home", "turn x2"),
        S("settings", "Settings", "SettingsHome", ["press"], "home-settings", "press"),
        S("settings-general", "Settings: General", "Settings", ["press"], "settings",
          "General"),
        S("timezone", "Time zone", "TimeZone", ["press"], "settings-general", "Time zone"),
        S("timezone-london", "Time zone, Europe/London", "TimeZone", [turn(51)], "timezone",
          "turn"),
        S("settings-sound", "Settings: Sound", "Settings", [turn(1), "press"], "settings",
          "Sound"),
        S("volume", "Volume", "Volume", ["press"], "settings-sound", "Volume"),
        S("ringtone", "Ringtone", "Ringtone", [turn(2), "press"], "settings-sound", "Ringtone"),
        S("settings-display", "Settings: Display", "Settings", [turn(2), "press"], "settings",
          "Display"),
        S("brightness", "Brightness", "Brightness", ["press"], "settings-display", "Brightness"),
        S("settings-alerts", "Settings: Alerts", "Settings", [turn(3), "press"], "settings",
          "Alerts"),
        S("led", "LED colour", "Led", ["press"], "settings-alerts", "LED colour"),
        S("settings-power", "Settings: Power", "Settings", [turn(4), "press"], "settings",
          "Power"),
        S("confirm-reboot", "Confirm: reboot", "Confirm", [turn(2), "press"], "settings-power",
          "Reboot"),
        S("settings-info", "Settings: Info", "Settings", [turn(5), "press"], "settings",
          "Info"),
        S("rics", "RICs", "Rics", [turn(2), "press"], "settings-info", "RICs"),
        S("rics-next", "RICs, next", "Rics", [turn(1)], "rics", "turn"),
        S("rics-end", "RICs, last", "Rics", [turn(5)], "rics", "turn to end"),
        S("receptions", "Rx list", "Receptions",
          to_settings + [turn(5), "press", turn(3), "press"], "settings-info",
          "Rx list",
          base=setup() + [command("reception", *r) for r in RECEPTIONS]),
        S("diagnostics", "Diagnostics", "Diagnostics", [turn(4), "press"], "settings-info",
          "Diagnostics"),
        S("diagnostics-2", "Diagnostics, page 2", "Diagnostics", [turn(5)],
          "diagnostics", "turn"),
        S("diagnostics-3", "Diagnostics, page 3", "Diagnostics", [turn(5)],
          "diagnostics-2", "turn"),
        S("diagnostics-4", "Diagnostics, page 4", "Diagnostics", [turn(5)],
          "diagnostics-3", "turn"),
        S("diagnostics-5", "Diagnostics, page 5", "Diagnostics", [turn(5)],
          "diagnostics-4", "turn"),
        S("diagnostics-end", "Diagnostics, scrolled", "Diagnostics", [turn(3)],
          "diagnostics-5", "turn"),
        S("rebooting", "Rebooting", "Settings", yes, "confirm-reboot", "Yes",
          finish="reboot"),
        S("confirm-storage", "Confirm: hibernate", "Confirm", [turn(3), "press"],
          "settings-power", "Hibernate"),
        S("storage", "Hibernating", "Settings", yes, "confirm-storage",
          "Yes, on battery", finish=storage),
        S("storage-usb", "Hibernate refused", "Settings", yes, "confirm-storage",
          "Yes, on USB", finish=unplug),

        S("home-screen-off", "Home: Screen off", "Home", [turn(3)], "home", "turn x3"),
        S("unlock", "Locked: wake", "Home unlock", ["press", "press"], "home-screen-off",
          "press, then any button"),
        S("unlock-slide", "Unlocking", "Home unlock", ["press"], "unlock", "press"),
        S("unlock-other", "Unlocking: other end", "Home unlock", [turn(-3)],
          "unlock-slide", "turn to one end"),

        S("home-power", "Home: Power off", "Home", [turn(4)], "home", "turn x4"),
        S("confirm-power", "Confirm: power off", "Confirm", ["press"], "home-power", "press"),
        S("powering-off", "Powering off", "Home", yes, "confirm-power", "Yes",
          finish="poweroff"),

        S("new-page", "New page", "NewPage", [incoming(NEW_PAGE)], "home", "page arrives"),
        S("new-page-menu", "New page options", "Menu", ["press"], "new-page", "press"),
        S("new-pages", "Two new pages", "NewPage", [incoming(SECOND_PAGE)], "new-page",
          "another arrives"),
        S("locked-page", "Page while locked", "NewPage",
          [turn(3), "press", incoming(NEW_PAGE)], "home", "page arrives while off"),
        S("banner", "Page while busy", "SettingsHome", to_settings + [incoming(NEW_PAGE)],
          "home", "page arrives in a menu"),

        # Other states, on the contact sheet only.
        S("empty-inbox", "Empty inbox", "List", ["press"], base=empty),
        S("no-unread", "No unread messages", "List", ["press", "hold", "press"],
          base=all_read),
        S("no-rics-home", "Home: no RICs", "Home", base=unconfigured),
        S("boot-owner", "Start-up, with owner and theme", "Home", finish="boot",
          base=setup() + [command("theme", 4), command("owner", "Matthew Harrold")]),
        S("settings-theme", "Display settings, Yellow theme", "Settings",
          to_settings + [turn(2), "press", turn(1)],
          base=setup() + [command("theme", 4), command("owner", "Matthew Harrold")]),
        S("rubric-groups", "Groups, with DAPNET rubrics", "Groups",
          [turn(1), "press", turn(4)], base=RUBRICS),
        S("rubric-news", "Rubric news", "List", [turn(1), "press", turn(4), "press"],
          base=RUBRICS),
        S("rubric-info", "Rubric news, info", "Info",
          [turn(1), "press", turn(4), "press", "press", turn(2), "press"], base=RUBRICS),
        S("settings-rubrics", "Settings: Rubrics", "SettingsHome", to_settings + [turn(3)],
          base=RUBRICS),
        S("rubric-choice", "Rubrics, choosing", "Rubrics",
          to_settings + [turn(3), "press", turn(1), "press"], base=RUBRICS),
        S("no-groups", "No groups", "Groups", [turn(1), "press"], base=unconfigured),
        S("no-rics", "RIC list, empty", "Rics",
          to_settings + [turn(5), "press", turn(2), "press"],
          base=unconfigured),
        S("muted", "Muted", "Home", base=setup() + [command("mute", 1)]),
        S("charging", "Charging", "Home", base=setup() + [command("battery", 64, 1)]),
        S("low-battery", "Low battery", "Home", base=setup() + [command("battery", 9, 0)]),
        S("radio-error", "Radio not found", "Home",
          base=setup() + [command("radio", 0)]),
        S("settings-all-rics", "Settings (all-RICs build)", "Settings",
          to_settings + [turn(5), "press", turn(4)], base=setup() + [command("showall", 0)]),
        S("storage-failed", "Hibernate failed", "Home", base=setup(), finish=stayed),
    ]


def build(directory):
    if not (LIBRARY / "Fonts" / "Font16.c").is_file():
        sys.exit("TFT_eSPI not found at {} (see DEVELOPMENT.md)".format(LIBRARY))
    binary = directory / "harness"
    arguments = ["g++", "-std=gnu++14", "-O1", "-Wall",
                 "-Wno-sign-compare",
                 "-I", str(SHIM), "-I", str(ROOT / "src"), "-I", str(LIBRARY),
                 str(SHIM / "harness.cpp")]
    arguments += [str(ROOT / "src" / source) for source in SOURCES]
    subprocess.run(arguments + ["-o", str(binary)], check=True)
    return binary


def render(binary, all_screens, directory):
    """Replay each screen's input and return {key: image}."""
    by_key = {screen.key: screen for screen in all_screens}

    def history(screen):
        if screen.base is not None:
            return screen.base + screen.steps
        return history(by_key[screen.parent]) + screen.steps

    script = []
    for screen in all_screens:
        path = str(directory / (screen.key + ".ppm"))
        script += history(screen)
        if screen.finish.startswith("notice"):
            script.append(screen.finish.format(path))
        else:
            script.append(command(screen.finish, path))

    result = subprocess.run([str(binary)], input="\n".join(script) + "\n",
                            stdout=subprocess.PIPE, universal_newlines=True, check=True)
    reports = result.stdout.splitlines()
    wrong = ["{}: expected {}, got {}".format(s.key, s.expect, got)
             for s, got in zip(all_screens, reports) if s.expect != got]
    if wrong or len(reports) != len(all_screens):
        sys.exit("Navigation did not match:\n" + "\n".join(wrong))
    images = {}
    for screen in all_screens:
        with Image.open(directory / (screen.key + ".ppm")) as image:
            images[screen.key] = image.convert("RGB")
    return images


def font(size, bold=False):
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    try:
        return ImageFont.truetype(name, size)
    except OSError:
        return ImageFont.load_default()


PAPER = (244, 244, 241)
INK = (30, 30, 32)
LINE = (125, 125, 130)
ACTION = (0, 92, 175)


def enlarge(image, scale):
    size = (image.width * scale, image.height * scale)
    return image.resize(size, getattr(Image, "Resampling", Image).NEAREST)


def paste_screen(canvas, draw, image, x, y, scale):
    image = enlarge(image, scale)
    draw.rectangle([x - 2 * scale, y - 2 * scale, x + image.width + 2 * scale - 1,
                    y + image.height + 2 * scale - 1], fill=LINE)
    canvas.paste(image, (x, y))


def wrap(draw, text, face, width):
    lines = [""]
    for word in text.split():
        candidate = (lines[-1] + " " + word).strip()
        if lines[-1] and draw.textlength(candidate, font=face) > width:
            lines.append(word)
        else:
            lines[-1] = candidate
    return lines


def draw_tree(all_screens, images, path, scale):
    nodes = [screen for screen in all_screens if screen.parent is not None]
    children = {}
    for screen in nodes:
        children.setdefault(screen.parent, []).append(screen)

    width, height = 320 * scale, 170 * scale
    gap, row, margin, top = 190 * scale, height + 50 * scale, 30 * scale, 70 * scale
    places = {}
    leaves = [0]

    def place(screen, depth):
        below = children.get(screen.key, [])
        ys = [place(child, depth + 1) for child in below]
        if ys:
            y = (ys[0] + ys[-1]) // 2
        else:
            y = top + leaves[0] * row
            leaves[0] += 1
        places[screen.key] = (margin + depth * (width + gap), y)
        return y

    place(children[""][0], 0)
    size = (max(x for x, _ in places.values()) + width + margin,
            top + leaves[0] * row + margin)
    canvas = Image.new("RGB", size, PAPER)
    draw = ImageDraw.Draw(canvas)
    draw.text((margin, 20 * scale), "ESPAGER32 navigation", font=font(28 * scale, True),
              fill=INK)

    label, caption = font(15 * scale), font(16 * scale, True)
    for screen in nodes:
        x, y = places[screen.key]
        if screen.parent:
            px, py = places[screen.parent]
            start = (px + width + 2 * scale, py + height // 2)
            end = (x - 3 * scale, y + height // 2)
            elbow = start[0] + 14 * scale
            draw.line([start, (elbow, start[1]), (elbow, end[1]), end], fill=LINE,
                      width=2 * scale)
            draw.polygon([end, (end[0] - 8 * scale, end[1] - 5 * scale),
                          (end[0] - 8 * scale, end[1] + 5 * scale)], fill=LINE)
            lines = wrap(draw, screen.action, label, end[0] - elbow - 20 * scale)
            for index, text in enumerate(lines):
                draw.text((elbow + 8 * scale, end[1] - 20 * scale * (len(lines) - index)),
                          text, font=label, fill=ACTION)
    for screen in nodes:
        x, y = places[screen.key]
        paste_screen(canvas, draw, images[screen.key], x, y, scale)
        draw.text((x, y + height + 6 * scale), screen.title, font=caption, fill=INK)
    canvas.save(path)


def draw_sheet(all_screens, images, path, scale):
    width, height = 320 * scale, 170 * scale
    columns, margin, top = 4, 30 * scale, 70 * scale
    cell = (width + 30 * scale, height + 46 * scale)
    rows = (len(all_screens) + columns - 1) // columns
    canvas = Image.new("RGB", (2 * margin + columns * cell[0] - 30 * scale,
                               top + rows * cell[1] + margin), PAPER)
    draw = ImageDraw.Draw(canvas)
    draw.text((margin, 20 * scale), "ESPAGER32 screens", font=font(28 * scale, True),
              fill=INK)
    for index, screen in enumerate(all_screens):
        x = margin + (index % columns) * cell[0]
        y = top + (index // columns) * cell[1]
        paste_screen(canvas, draw, images[screen.key], x, y, scale)
        draw.text((x, y + height + 6 * scale), screen.title, font=font(16 * scale, True),
                  fill=INK)
    canvas.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=ROOT / "artifacts" / "screens")
    parser.add_argument("--scale", type=int, default=2,
                        help="enlargement of all the images (default 2)")
    args = parser.parse_args()

    all_screens = screens()
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        images = render(build(directory), all_screens, directory)

    single = args.out / "screens"
    single.mkdir(parents=True, exist_ok=True)
    for key, image in images.items():
        enlarge(image, args.scale).save(single / (key + ".png"))
    draw_tree(all_screens, images, args.out / "tree.png", args.scale)
    draw_sheet(all_screens, images, args.out / "sheet.png", args.scale)
    print("Wrote {} screens, tree.png and sheet.png to {}".format(len(images), args.out))


if __name__ == "__main__":
    main()
