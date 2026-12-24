#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""End-to-end test of the Linux port without hardware (Linux only).

Runs feplib_linux_example against the probe emulator over a pseudo-terminal pair: the
example opens the pty's slave side as its serial port, the emulator answers on the master
side. Checks that the handshake, energy points and info messages arrive intact, that a lost
reply is retried, and that a probe that never answers "OK" makes feplib_start() fail.

    python3 Scripts/linux_pty_test.py build/linux_pty/feplib_linux_example

Build the example with a finite handshake, so the failing scenarios end:

    cmake -S Source/Examples/Linux/feplib_linux_example -B build/linux_pty \\
          -DCMAKE_C_FLAGS="-DFEPLIB_CFG_HANDSHAKE_ATTEMPTS=3 -DFEPLIB_CFG_RESPONSE_TIMEOUT_MS=200"

A pty has no modem lines, so the example runs with SYNC "none": SYNC is not tested here.
"""

import os
import select
import subprocess
import sys
import threading
import tty
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from probe_emulator import ProbeEmulator  # noqa: E402

ATTEMPTS = 3          # must match -DFEPLIB_CFG_HANDSHAKE_ATTEMPTS of the build
RUN_TIMEOUT_S = 30

EXPECTED_EPS = Counter({"compute_start": 5, "compute_end": 5,
                        **{f"worker_io_{i}": 1 for i in range(5)}})
EXPECTED_INFO = ["Linux example started"]


class PtyMaster:
    """The emulator only needs write() from its serial port."""

    def __init__(self, fd):
        self.fd = fd

    def write(self, data):
        os.write(self.fd, data)


class RecordingEmulator(ProbeEmulator):
    """Records every frame; leaves the first @p drop_starts START frames unanswered."""

    def __init__(self, ser, reply, drop_starts):
        super().__init__(ser, reply, None, quiet=False)
        self.frames = []
        self.drop_starts = drop_starts

    def frame(self, raw, overflow):
        self.frames.append(raw.decode("utf-8", errors="replace"))
        if raw == b"0:START" and self.drop_starts > 0:
            self.drop_starts -= 1
            self.log("CTRL  START      -> (dropped by the test)")
            return
        super().frame(raw, overflow)


def run(example, reply="ok", drop_starts=0):
    """Run the example once against the emulator; return (exit code, stderr, frames)."""
    master, slave = os.openpty()
    tty.setraw(slave)      # no echo or line editing before the example sets raw mode itself
    emu = RecordingEmulator(PtyMaster(master), reply, drop_starts)
    done = threading.Event()

    def pump():
        # Keep reading after the example exits until the pty has been quiet for 200 ms.
        while True:
            ready, _, _ = select.select([master], [], [], 0.2)
            if ready:
                emu.feed(os.read(master, 4096))
            elif done.is_set():
                return

    reader = threading.Thread(target=pump, daemon=True)
    reader.start()
    try:
        proc = subprocess.run([example, os.ttyname(slave), "none"], capture_output=True,
                              text=True, timeout=RUN_TIMEOUT_S)
        rc, stderr = proc.returncode, proc.stderr
        sys.stdout.write(proc.stdout)
    except subprocess.TimeoutExpired:
        rc, stderr = None, f"did not finish within {RUN_TIMEOUT_S} s"
    finally:
        done.set()
        reader.join()
        os.close(master)
        os.close(slave)
    return rc, stderr, emu.frames


def payloads(frames, kind):
    return [f[2:] for f in frames if f.startswith(kind + ":")]


def check(cond, what, failures):
    print(f"  {'ok  ' if cond else 'FAIL'} {what}")
    if not cond:
        failures.append(what)


def scenario_ok(example, failures):
    print("\n== probe answers OK ==")
    rc, stderr, frames = run(example)
    ctrl, eps = payloads(frames, "0"), payloads(frames, "1")
    check(rc == 0, f"example exits with 0 (got {rc}{"; " + stderr.strip() if stderr.strip() else ""})", failures)
    check(ctrl == ["START", "STOP"], f"control frames are START, STOP (got {ctrl})", failures)
    check(Counter(eps) == EXPECTED_EPS, f"all {sum(EXPECTED_EPS.values())} energy points arrive once",
          failures)
    check(payloads(frames, "2") == EXPECTED_INFO, "the info message arrives", failures)
    check(all(f[:2] in ("0:", "1:", "2:") for f in frames), "no malformed frames", failures)
    main_eps = [e for e in eps if e.startswith("compute_")]
    check(main_eps == ["compute_start", "compute_end"] * 5,
          "main thread's points keep their order between the worker's", failures)
    check(frames[:1] == ["0:START"] and frames[-1:] == ["0:STOP"],
          "nothing is sent before START or after STOP", failures)


def scenario_retry(example, failures):
    print("\n== first START reply lost ==")
    rc, stderr, frames = run(example, drop_starts=1)
    ctrl = payloads(frames, "0")
    check(rc == 0, f"example exits with 0 (got {rc}{"; " + stderr.strip() if stderr.strip() else ""})", failures)
    check(ctrl == ["START", "START", "STOP"], f"START is sent again (got {ctrl})", failures)
    check(Counter(payloads(frames, "1")) == EXPECTED_EPS, "all energy points arrive once", failures)


def scenario_fail(example, reply, failures):
    print(f"\n== probe replies {'nothing' if reply == 'silent' else 'ERR'} ==")
    rc, stderr, frames = run(example, reply=reply)
    ctrl = payloads(frames, "0")
    check(rc == 1, f"example exits with 1 (got {rc})", failures)
    check("feplib_start" in stderr, f"feplib_start() reports the error ({stderr.strip()})", failures)
    check(ctrl == ["START"] * ATTEMPTS, f"START is sent {ATTEMPTS} times (got {ctrl})", failures)
    check(not payloads(frames, "1") and not payloads(frames, "2"),
          "no energy points or info after a failed start", failures)


def main():
    if len(sys.argv) != 2:
        sys.exit(f"usage: {sys.argv[0]} <path to feplib_linux_example>")
    example = os.path.abspath(sys.argv[1])

    failures = []
    scenario_ok(example, failures)
    scenario_retry(example, failures)
    scenario_fail(example, "silent", failures)
    scenario_fail(example, "err", failures)

    print()
    if failures:
        print(f"{len(failures)} check(s) failed:")
        for f in failures:
            print(f"  - {f}")
        sys.exit(1)
    print("all checks passed")


if __name__ == "__main__":
    main()
