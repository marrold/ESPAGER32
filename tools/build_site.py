#!/usr/bin/env python3
"""Assemble the web flasher and its firmware into a directory to publish.

Takes merged images named espager32-<version>-merged.bin (or espage32-..., the
project's name before 0.8.2) and offers all of them.
A version with a suffix, such as 0.6.0-beta.1, is a beta. The newest version
that is not a beta is selected by default.
"""
import argparse
import json
import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAME = re.compile(r"espager?32-((\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.]+))?)-merged\.bin")


def order(match):
    release = tuple(int(part) for part in match.group(2, 3, 4))
    suffix = match.group(5)
    if suffix is None:
        return release, (1,)
    # Numbers sort as numbers, and before words.
    parts = tuple((0, int(p)) if p.isdigit() else (1, p) for p in suffix.split("."))
    return release, (0, parts)


def releases(directory):
    """Every merged image in the directory, newest first."""
    found = [(order(match), match, path) for path in directory.glob("*.bin")
             if (match := NAME.fullmatch(path.name))]
    return sorted(found, key=lambda item: item[0], reverse=True)


def check(path):
    data = path.read_bytes()
    if not (len(data) > 0x10000 and data[0] == data[0x10000] == 0xE9
            and set(data[0x9000:0xE000]) == {0xFF}):
        sys.exit(f"Error: {path} is not a merged image with blank settings")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--firmware", type=pathlib.Path, default=ROOT / "artifacts",
                        help="directory of merged images (default: artifacts)")
    parser.add_argument("--output", type=pathlib.Path, default=ROOT / "_site")
    args = parser.parse_args()

    shutil.rmtree(args.output / "firmware", ignore_errors=True)
    shutil.copytree(ROOT / "web", args.output, dirs_exist_ok=True)
    (args.output / "firmware").mkdir()
    offered = []
    for _, match, path in releases(args.firmware):
        check(path)
        shutil.copy(path, args.output / "firmware" / path.name)
        version = match.group(1)
        beta = match.group(5) is not None
        offered.append({"version": version, "file": path.name, "beta": beta})
        print(f"{version}{' (beta)' if beta else ''}")
    if not offered:
        print("No firmware found; the site offers nothing to flash")
    # With only betas, the newest of those.
    default = next((r for r in offered if not r["beta"]), offered[0] if offered else None)
    manifest = {"default": default and default["version"], "releases": offered}
    (args.output / "firmware" / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Built {args.output}")


if __name__ == "__main__":
    main()
