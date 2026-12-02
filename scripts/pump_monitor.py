#!/usr/bin/env python3
"""Monitor pump_b and set its clock after a reset."""

import argparse
from datetime import datetime
from pathlib import Path
from queue import Empty, SimpleQueue
import re
import sys
from threading import Thread
from time import monotonic, sleep


BAUD = 115200
DEFAULT_PORT = "/dev/ttyACM0"
SYNC_RETRY_SECONDS = 3
PUMP_LINE = re.compile(r"^\[up=\d+s time=(UNKNOWN|\d{2}:\d{2}:\d{2})\] (.*)$")
PUMP_STATUS = re.compile(r"^STATUS (?:WAIT|ARMED|STOPPED) reason=")
TIME_COMMAND = re.compile(r"t(?:[01]\d|2[0-3]):[0-5]\d:[0-5]\d", re.ASCII)


def read_commands(commands):
    for line in sys.stdin:
        command = line.strip()
        if command:
            commands.put(command)


def monitor(port, commands, report):
    pending = b""
    next_sync = 0.0
    while True:
        data = port.read(min(port.in_waiting or 1, 4096))
        *lines, pending = (pending + data).split(b"\n")
        needs_clock = False
        for raw_line in lines:
            line = raw_line.rstrip(b"\r").decode("utf-8", errors="replace")
            report(line)
            match = PUMP_LINE.fullmatch(line)
            if match is None:
                continue
            clock, event = match.groups()
            if event.startswith("BOOT auto recovery;"):
                next_sync = 0.0
                needs_clock = True
            elif PUMP_STATUS.match(event):
                needs_clock = clock == "UNKNOWN"
            elif event.startswith("WAIT clock unset;"):
                needs_clock = True
            elif event.startswith("CLOCK time set;"):
                needs_clock = False
        if len(pending) > 4096:
            report("[monitor] discarded an overlong incomplete serial line")
            pending = b""

        while True:
            try:
                command = commands.get_nowait()
            except Empty:
                break
            if command in ("x", "a", "?") or TIME_COMMAND.fullmatch(command):
                port.write((command + "\n").encode("ascii"))
                report(f"[monitor] sent {command}")
                if command.startswith("t"):
                    next_sync = monotonic() + SYNC_RETRY_SECONDS
            else:
                report("[monitor] commands: x, a, ?, tHH:MM:SS")

        if needs_clock and monotonic() >= next_sync:
            command = datetime.now().strftime("t%H:%M:%S")
            port.write((command + "\n").encode("ascii"))
            report(f"[monitor] sent {command} (PC local time)")
            next_sync = monotonic() + SYNC_RETRY_SECONDS


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", nargs="?", default=DEFAULT_PORT,
                        help="pump_b serial port (default: %(default)s)")
    parser.add_argument("--log", type=Path, help="log file (default: logs/pump-monitor-*.log)")
    args = parser.parse_args()
    try:
        import serial
    except ImportError:
        parser.exit(1, "pySerial is required. Install it with python3 -m pip install pyserial\n")

    stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    log_path = args.log or Path("logs") / f"pump-monitor-{stamp}.log"
    log_path.parent.mkdir(parents=True, exist_ok=True)
    commands = SimpleQueue()
    Thread(target=read_commands, args=(commands,), daemon=True).start()

    with log_path.open("a", encoding="utf-8", buffering=1) as log:
        def report(line):
            timestamp = datetime.now().isoformat(sep=" ", timespec="milliseconds")
            entry = f"{timestamp} > {line}"
            print(entry, flush=True)
            print(entry, file=log)

        try:
            report(f"[monitor] logging to {log_path}")
            port = serial.Serial(baudrate=BAUD, timeout=0.1, write_timeout=1, exclusive=True)
            port.port = args.port
            port.dtr = False
            while True:
                try:
                    port.open()
                    try:
                        while not commands.empty():
                            commands.get_nowait()
                            report("[monitor] discarded a command entered before connection")
                        report(f"[monitor] connected to {port.port} at {BAUD} baud (Ctrl+C to exit)")
                        monitor(port, commands, report)
                    finally:
                        port.close()
                except serial.SerialException as error:
                    report(f"[monitor] {error}. Reconnecting in 2 seconds")
                    sleep(2)
        except KeyboardInterrupt:
            report("[monitor] stopped")


if __name__ == "__main__":
    main()
