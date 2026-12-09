#!/usr/bin/env python3
"""Put rendered pager screens onto LilyGo's photo of the T-Embed CC1101.

Takes the screens from tools/render_screens.py (rendered with --scale 2) and
writes the pictures the web page's Home view uses to web/screens/:
device-<name>.webp, the whole pager with its background cut away, and
closeup-<name>.webp, the screen and the case around it.

    tools/render_screens.py --out /tmp/screens --scale 2
    tools/device_shots.py /tmp/screens/screens

Needs Pillow with WebP support.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
PHOTO = ROOT / "assets" / "photos" / "t-embed-cc1101.png"
OUT = ROOT / "web" / "screens"
DEVICES = ["home", "new-page", "groups", "rubric-news", "settings", "settings-theme", "message-menu"]
CLOSEUPS = ["new-page", "groups", "rubric-news", "settings", "settings-theme", "message-menu"]

# Measured on the photo's front view after turning it to landscape (wheel on
# the right), in its own pixels.
FRONT = (0, 0, 240, 448)          # The front view in the original photo.
SCREEN = (86.5, 67, 273, 167)     # The lit area of the display.
DEVICE = (10, 31, 440, 203)       # The case: a rounded bar, ends fully round.
CLOSEUP = (52, 44, 306, 190)      # The screen and the case around it.
SCALE = 3                         # Upscaling, so the screen keeps its detail.


def scaled(box):
    return tuple(round(v * SCALE) for v in box)


def base_photo():
    front = Image.open(PHOTO).convert("RGB").crop(FRONT).rotate(90, expand=True)
    big = front.resize((front.width * SCALE, front.height * SCALE), Image.Resampling.LANCZOS)
    return big.filter(ImageFilter.UnsharpMask(radius=2, percent=60, threshold=2))


def case_mask(size):
    """The case outline, antialiased by drawing it four times larger."""
    over = 4
    left, top, right, bottom = (v * over for v in scaled(DEVICE))
    mask = Image.new("L", (size[0] * over, size[1] * over), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (left, top, right, bottom), radius=(bottom - top) // 2, fill=255)
    return mask.resize(size, Image.Resampling.LANCZOS)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("screens", type=Path, help="directory of rendered screen PNGs")
    args = parser.parse_args()

    photo = base_photo()
    mask = case_mask(photo.size)
    left, top, right, bottom = scaled(SCREEN)
    OUT.mkdir(parents=True, exist_ok=True)

    def shot(name):
        screen = Image.open(args.screens / f"{name}.png").convert("RGB")
        picture = photo.copy()
        picture.paste(screen.resize((right - left, bottom - top), Image.Resampling.LANCZOS), (left, top))
        return picture

    for name in DEVICES:
        device = shot(name).convert("RGBA")
        device.putalpha(mask)
        device.crop(scaled(DEVICE)).save(OUT / f"device-{name}.webp", quality=88, method=6)
        print(f"device-{name}.webp")
    for name in CLOSEUPS:
        shot(name).crop(scaled(CLOSEUP)).save(OUT / f"closeup-{name}.webp", quality=88, method=6)
        print(f"closeup-{name}.webp")


if __name__ == "__main__":
    main()
