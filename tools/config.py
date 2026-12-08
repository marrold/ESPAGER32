#!/usr/bin/env python3
"""Export or import a pager's configuration over USB serial. See PROTOCOL.md.

Needs only the standard library, on Linux (including WSL) or macOS.
"""
import argparse
import getpass
import json
import os
import pathlib
import secrets
import select
import sys
import termios
import time
import tty

PROTOCOL = 1
MAX_LINE = 8192


class Failed(Exception):
    pass


class Pager:
    def __init__(self, port):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(self.fd)
        attributes = termios.tcgetattr(self.fd)
        attributes[2] |= termios.CLOCAL
        # Leave DTR and RTS alone on closing, as toggling them can reset the chip.
        attributes[2] &= ~termios.HUPCL
        attributes[4] = attributes[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attributes)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.buffer = b""

    def close(self):
        os.close(self.fd)

    def send(self, line):
        data = (line + "\n").encode("ascii")
        deadline = time.monotonic() + 5
        while data:
            wait = deadline - time.monotonic()
            if wait <= 0 or not select.select([], [self.fd], [], wait)[1]:
                raise Failed("timed out sending to the pager")
            data = data[os.write(self.fd, data):]

    def read_line(self, deadline):
        while b"\n" not in self.buffer:
            wait = deadline - time.monotonic()
            if wait <= 0 or not select.select([self.fd], [], [], wait)[0]:
                return None
            chunk = os.read(self.fd, 4096)
            if not chunk:
                raise Failed("the serial port closed")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return line.decode("utf-8", "replace").rstrip("\r")

    def command(self, line, timeout=5):
        """Send a command and return its data lines. Other output is ignored."""
        self.send(line)
        deadline = time.monotonic() + timeout
        data = []
        while True:
            reply = self.read_line(deadline)
            if reply is None:
                raise Failed("no reply from the pager")
            if reply == "OK":
                return data
            if reply.startswith("ERR "):
                raise Failed(reply[4:])
            if reply.startswith("= "):
                data.append(reply[2:])

    def hello(self):
        for _ in range(6):
            nonce = secrets.token_hex(4)
            try:
                lines = self.command("hello " + nonce, timeout=1)
                for line in lines:
                    device = json.loads(line)
                    # ESPAGE32 is the name firmware before 0.8.2 gives.
                    if (device.get("device") in ("ESPAGER32", "ESPAGE32")
                            and device.get("nonce") == nonce):
                        if device.get("protocol") != PROTOCOL:
                            raise Failed("unsupported protocol version")
                        return device
            except (Failed, ValueError) as error:
                if str(error) == "unsupported protocol version":
                    raise
        raise Failed("no pager answered. Press a button on it to wake it, then retry")


def export_config(pager, path, force):
    if path.exists() and not force:
        raise Failed(f"{path} exists; use --force to replace it")
    lines = pager.command("config export")
    if len(lines) != 1:
        raise Failed("unexpected reply to config export")
    config = json.loads(lines[0])
    path.write_text(json.dumps(config, indent=2) + "\n")
    print(f"Saved {len(config.get('rics', []))} RICs and the settings to {path}")


def import_config(pager, path, pin):
    # One line, with anything outside ASCII escaped.
    line = "config import " + json.dumps(json.loads(path.read_text()), separators=(",", ":"))
    if len(line) > MAX_LINE:
        raise Failed("the configuration is too long to send")
    try:
        pager.command(line)
    except Failed as error:
        if not str(error).startswith("locked"):
            raise
        # Changing the RICs, frequency or owner needs the pager's PIN.
        pager.command("unlock " + (pin or getpass.getpass("PIN: ")))
        try:
            pager.command(line)
        finally:
            pager.command("lock")
    print(f"Imported {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--port", default="/dev/ttyACM0")
    actions = parser.add_subparsers(dest="action", required=True)
    export = actions.add_parser("export", help="save the pager's configuration to a file")
    export.add_argument("file", type=pathlib.Path)
    export.add_argument("--force", action="store_true", help="replace an existing file")
    load = actions.add_parser("import", help="apply a file; its RIC list replaces the pager's")
    load.add_argument("file", type=pathlib.Path)
    load.add_argument("--pin", help="the pager's PIN, if it has one (asked for if needed)")
    args = parser.parse_args()

    try:
        if args.action == "import":
            json.loads(args.file.read_text())  # Fail before touching the pager.
        pager = Pager(args.port)
        try:
            pager.hello()
            if args.action == "export":
                export_config(pager, args.file, args.force)
            else:
                import_config(pager, args.file, args.pin)
        finally:
            pager.close()
    except (Failed, OSError, ValueError, termios.error) as error:
        sys.exit(f"Error: {error}")


if __name__ == "__main__":
    main()
