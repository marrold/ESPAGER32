#!/usr/bin/env python3
"""Set the pager's clock, then page each configured RIC, using an RP2350DVTest station.

This transmits. The frequency and RICs come from a file saved by config.py.
Needs only the standard library, on Linux (including WSL) or macOS.
"""
import argparse
import json
import pathlib
import sys
import termios
import time

from config import Failed, Pager as SerialLines

UTC_TIME_RIC = 216  # AlphaPoc UTC time page.
RUBRIC_NAME_RIC = 4512  # DAPNET rubric names.
RUBRIC_NEWS_RIC = 4520  # DAPNET rubric news.
IDENT_RIC = 8  # DAPNET transmitter idents.
PICO_VENDOR = "2e8a"


class Station(SerialLines):
    def __init__(self, port):
        super().__init__(port)
        self.next_id = 1
        self.events = []

    def receive(self, deadline):
        """Read one line, keeping any event. Returns None at the deadline."""
        line = self.read_line(deadline)
        if line is not None and line.startswith("EV "):
            try:
                self.events.append(json.loads(line[3:]))
            except ValueError:
                pass
        return line

    def command(self, text, timeout=5):
        number = str(self.next_id)
        self.next_id += 1
        self.send(f"{number} {text}")
        deadline = time.monotonic() + timeout
        while True:
            line = self.receive(deadline)
            if line is None:
                raise Failed(f"no reply from the transmitter to {text.split()[0]}")
            parts = line.split(" ", 2)
            if len(parts) == 3 and parts[1] == number:
                if parts[0] == "OK":
                    return json.loads(parts[2])
                if parts[0] == "ERR":
                    raise Failed(f"{text.split()[0]}: {parts[2]}")

    def page(self, freq, ric, message):
        self.events.clear()
        quoted = message.replace("\\", "\\\\").replace('"', '\\"')
        reply = self.command(f'PAGE freq={freq} ric={ric} type=alpha func=3 msg="{quoted}"')
        deadline = time.monotonic() + reply["tx_ms"] / 1000 + 10
        while True:
            for event in self.events:
                if (event.get("ev") == "page" and event.get("state") == "end"
                        and event.get("job") == reply["job"]):
                    if event.get("how") != "sent":
                        raise Failed(f"page to {ric} ended: {event.get('how')}")
                    return
            if self.receive(deadline) is None:
                raise Failed(f"page to {ric} did not finish")

    def wait(self, seconds):
        """Pause, pinging so that the station's host watchdog stays fed."""
        end = time.monotonic() + seconds
        while True:
            remaining = end - time.monotonic()
            if remaining <= 0:
                return
            time.sleep(min(remaining, 3))
            self.command("PING")


def find_port():
    ports = []
    for tty in sorted(pathlib.Path("/sys/class/tty").glob("ttyACM*")):
        try:
            if (tty / "device/../idVendor").read_text().strip() == PICO_VENDOR:
                ports.append("/dev/" + tty.name)
        except OSError:
            pass
    if len(ports) != 1:
        found = ", ".join(ports) if ports else "none"
        raise Failed(f"expected one RP2350 serial port, found {found}. Use --port")
    return ports[0]


def time_message():
    # A second ahead, to allow for the time on air.
    return "YYYYMMDDHHMMSS" + time.strftime("%y%m%d%H%M%S", time.gmtime(time.time() + 1))


def load(path):
    config = json.loads(path.read_text())
    try:
        freq = int(config["settings"]["frequency_hz"])
        rics = [(int(entry["ric"]), str(entry["name"])) for entry in config["rics"]]
    except (KeyError, TypeError) as error:
        raise Failed(f"{path} lacks {error}")
    if not rics:
        raise Failed(f"{path} has no RICs")
    return freq, rics


def shifted(text):
    return "".join(chr(ord(c) + 1) for c in text)


def rubric_pages(news_ric=RUBRIC_NEWS_RIC, name_ric=RUBRIC_NAME_RIC):
    """DAPNET rubric names (RIC 4512) and news (RIC 4520), coded as DAPNET Core's
    SkyperProtocol.java does."""
    now = time.strftime("%H:%M:%S")
    pages = []
    for number, name in ((1, "Test news"), (2, "Weather")):
        pages.append((name_ric, "1" + chr(number + 0x1F) + "*" + shifted(name),
                      f"rubric {number} is named {name}"))
    for number, slot, text in ((1, 1, f"First test news at {now}"),
                               (1, 2, f"Second test news at {now}"),
                               (2, 1, f"Sunny, sent at {now}")):
        pages.append((news_ric, chr(number + 0x1F) + chr(slot + 0x20) + shifted(text),
                      f"rubric {number} news {slot}: {text}"))
    return pages


def run(station, freq, rics, args):
    station.command("PING")
    settings = station.command("GET freq_hz my")
    if args.callsign:
        station.command(f"SET my={args.callsign}")  # Not saved to the station.
    elif not settings.get("my"):
        raise Failed("the station has no callsign: use --callsign")
    # Arming names the stored frequency; each page then gives its own.
    station.command(f"ARM freq={settings['freq_hz']}")
    try:
        print(f"Setting the clock (RIC {UTC_TIME_RIC})")
        station.page(freq, UTC_TIME_RIC, time_message())
        for ric, name in rics:
            station.wait(args.delay)
            message = f"Test page for {name} at {time.strftime('%H:%M:%S')}"
            print(f"Paging {ric} ({name}): {message}")
            station.page(freq, ric, message)
        if args.ident:
            station.wait(args.delay)
            print(f"Paging {IDENT_RIC}: transmitter ident {args.ident}")
            station.page(freq, IDENT_RIC, args.ident)
        if args.rubrics:
            for ric, message, label in rubric_pages(args.news_ric, args.name_ric):
                station.wait(args.delay)
                print(f"Paging {ric}: {label}")
                station.page(freq, ric, message)
        print("Done")
    finally:
        station.command("DISARM")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("file", nargs="?", type=pathlib.Path, default=pathlib.Path("pager.json"))
    parser.add_argument("--port", help="the transmitter's serial port (found automatically)")
    parser.add_argument("--delay", type=float, default=10, help="seconds between pages")
    parser.add_argument("--callsign", help="needed if the station has none stored")
    parser.add_argument("--dry-run", action="store_true", help="list the pages without sending")
    parser.add_argument("--rubrics", action="store_true",
                        help="also send two DAPNET rubric names and news (needs rubrics on)")
    parser.add_argument("--ident", nargs="?", const="db0tst", metavar="NAME",
                        help="also send a DAPNET transmitter ident to RIC 8 (default db0tst)")
    args = parser.parse_args()
    if args.callsign and not all(c.isalnum() or c == "/" for c in args.callsign):
        parser.error("a callsign is letters, digits and /")

    try:
        freq, rics = load(args.file)
        settings = json.loads(args.file.read_text()).get("settings", {})
        args.news_ric = int(settings.get("rubric_ric", RUBRIC_NEWS_RIC))
        args.name_ric = int(settings.get("rubric_name_ric", RUBRIC_NAME_RIC))
        if args.dry_run:
            print(f"{freq / 1e6:.4f} MHz, {args.delay:g} s apart")
            print(f"RIC {UTC_TIME_RIC}: {time_message()}")
            for ric, name in rics:
                print(f"RIC {ric}: Test page for {name}")
            if args.ident:
                print(f"RIC {IDENT_RIC}: transmitter ident {args.ident}")
            if args.rubrics:
                for ric, message, label in rubric_pages(args.news_ric, args.name_ric):
                    print(f"RIC {ric}: {label} ({message!r})")
            return
        station = Station(args.port or find_port())
        try:
            run(station, freq, rics, args)
        finally:
            station.close()
    except KeyboardInterrupt:
        sys.exit("Stopped")
    except (Failed, OSError, ValueError, termios.error) as error:
        sys.exit(f"Error: {error}")


if __name__ == "__main__":
    main()
