#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""OpenEPT probe emulator: stands in for the Energy Profiler Probe on a serial port.

Connect the UART that FEPLib uses to the PC (a debugger's virtual COM port, or any
USB-UART adapter at the target's logic level) and run:

    python Scripts/probe_emulator.py COM7
    python Scripts/probe_emulator.py /dev/ttyACM0 --sync cts

The emulator answers START/STOP with "OK\\r" like the probe firmware and prints every
energy point and info message. With --sync, wire the target's SYNC pin to the adapter's
CTS (or DSR / RI / CD) input: SYNC edges are counted and compared with the number of
energy-point names (polled, so edges closer together than ~1 ms can be missed).

--reply silent / err lets you check how the target handles a missing or wrong answer.

Requires pyserial:  pip install pyserial
(Scripts/linux_pty_test.py imports ProbeEmulator from here and does not need it.)
"""

import argparse
import sys
import threading
import time

MAX_PAYLOAD = 97          # probe receive buffer is 100 bytes: "<type>:" + payload + "\r"
TYPE_NAMES = {"0": "CTRL", "1": "EP", "2": "INFO"}


class SyncWatcher(threading.Thread):
    """Polls one modem-status input of the serial port and counts its edges."""

    def __init__(self, ser, line, interval_s):
        super().__init__(daemon=True)
        self._ser = ser
        self._line = line
        self._interval = interval_s
        self._lock = threading.Lock()
        self._edges = 0
        self._stop = threading.Event()

    def _level(self):
        return bool(getattr(self._ser, self._line))

    def run(self):
        last = self._level()
        while not self._stop.is_set():
            level = self._level()
            if level != last:
                with self._lock:
                    self._edges += 1
                last = level
            time.sleep(self._interval)

    def edges(self):
        with self._lock:
            return self._edges

    def reset(self):
        with self._lock:
            self._edges = 0

    def stop(self):
        self._stop.set()


class ProbeEmulator:
    def __init__(self, ser, reply, sync, quiet):
        self.ser = ser
        self.reply = reply
        self.sync = sync
        self.quiet = quiet
        self.buf = bytearray()
        self.overflow = False
        self.t0 = time.monotonic()
        self.reset_stats()

    def reset_stats(self):
        self.stats = {"EP": 0, "INFO": 0, "CTRL": 0, "malformed": 0}
        self.t0 = time.monotonic()
        if self.sync:
            self.sync.reset()

    def log(self, text):
        print(f"[{time.monotonic() - self.t0:9.3f} s] {text}", flush=True)

    def feed(self, data):
        for b in data:
            if b == 0x0D:
                self.frame(bytes(self.buf), self.overflow)
                self.buf.clear()
                self.overflow = False
            elif len(self.buf) < MAX_PAYLOAD + 2:
                self.buf.append(b)
            else:
                self.overflow = True

    def frame(self, raw, overflow):
        text = raw.decode("utf-8", errors="replace")
        if overflow or len(raw) < 3 or raw[1:2] != b":" or chr(raw[0]) not in TYPE_NAMES:
            self.stats["malformed"] += 1
            self.log(f"MALFORMED {text!r}{' (too long)' if overflow else ''}")
            return

        kind = TYPE_NAMES[chr(raw[0])]
        payload = text[2:]

        if kind == "CTRL":
            if payload == "START":
                self.reset_stats()
            self.stats["CTRL"] += 1
            answer = {"ok": b"OK\r", "err": b"ERR\r", "silent": b""}[self.reply]
            if answer:
                self.ser.write(answer)
            self.log(f"CTRL  {payload:<10} -> {answer.decode().strip() or '(no reply)'}")
            if payload == "STOP":
                self.summary()
            return

        self.stats[kind] += 1
        if self.quiet:
            return
        if kind == "EP":
            line = f"EP    #{self.stats['EP']:<5} {payload}"
            if self.sync:
                edges = self.sync.edges()
                flag = "" if edges >= self.stats["EP"] else "   <-- fewer SYNC edges than names"
                line += f"   (SYNC edges: {edges}){flag}"
            self.log(line)
        else:
            self.log(f"INFO  {payload}")

    def summary(self):
        s = self.stats
        line = (f"summary: {s['EP']} energy points, {s['INFO']} info, {s['CTRL']} control, "
                f"{s['malformed']} malformed")
        if self.sync:
            line += f", {self.sync.edges()} SYNC edges"
        self.log(line)


def main():
    ap = argparse.ArgumentParser(description="Emulate an OpenEPT probe on a serial port.")
    ap.add_argument("port", help="serial port, e.g. COM7 or /dev/ttyACM0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--reply", choices=("ok", "silent", "err"), default="ok",
                    help="answer to START/STOP (default: ok)")
    ap.add_argument("--sync", choices=("cts", "dsr", "ri", "cd"),
                    help="modem-status input wired to the target's SYNC pin")
    ap.add_argument("--quiet", action="store_true", help="print control frames and summaries only")
    args = ap.parse_args()

    try:
        import serial
    except ImportError:
        sys.exit("pyserial is required: pip install pyserial")

    ser = serial.Serial(args.port, args.baud, timeout=0.05)
    # Some debug probes reset the target when DTR/RTS toggle; keep them still.
    ser.dtr = False
    ser.rts = False

    sync = None
    if args.sync:
        sync = SyncWatcher(ser, args.sync, 0.0005)
        sync.start()

    emu = ProbeEmulator(ser, args.reply, sync, args.quiet)
    print(f"Probe emulator on {args.port} @ {args.baud} (reply: {args.reply}"
          f"{', SYNC on ' + args.sync.upper() if sync else ''}). Ctrl+C to quit.", flush=True)
    try:
        while True:
            data = ser.read(ser.in_waiting or 1)
            if data:
                emu.feed(data)
    except KeyboardInterrupt:
        emu.summary()
    finally:
        if sync:
            sync.stop()
        ser.close()


if __name__ == "__main__":
    main()
