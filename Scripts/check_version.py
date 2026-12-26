#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check that every file that carries FEPLib's version carries the same one.

    python3 Scripts/check_version.py              # the files agree
    python3 Scripts/check_version.py --tag v2.0.0 # ...and match this release tag

The version lives in four places:
- Source/FEPLib/include/feplib.h: FEPLIB_VERSION_MAJOR/MINOR/PATCH and FEPLIB_VERSION_STRING;
- Source/FEPLib/CMakeLists.txt: project(feplib VERSION ...);
- Source/FEPLib/library.json: "version" (PlatformIO).

The zephyr-vX.Y.Z examples in README.md and Documentation/Integration.md must name the same
version, so a release cannot leave them pointing at the previous one.

A release tag is vMAJOR.MINOR.PATCH. Prints the version and exits with 0, or lists every
mismatch and exits with 1.
"""

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "Source" / "FEPLib"
DOCS = (ROOT / "README.md", ROOT / "Documentation" / "Integration.md")


def header_versions(path):
    text = path.read_text(encoding="utf-8")
    found = {}
    for part in ("MAJOR", "MINOR", "PATCH"):
        m = re.search(rf"^#define\s+FEPLIB_VERSION_{part}\s+(\d+)", text, re.M)
        found[part] = m.group(1) if m else None
    m = re.search(r'^#define\s+FEPLIB_VERSION_STRING\s+"([^"]*)"', text, re.M)
    numbers = (None if None in found.values()
               else f"{found['MAJOR']}.{found['MINOR']}.{found['PATCH']}")
    return numbers, (m.group(1) if m else None)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--tag", help="release tag the version must match, e.g. v2.0.0")
    args = ap.parse_args()

    numbers, string = header_versions(LIB / "include" / "feplib.h")
    m = re.search(r"project\(\s*feplib\s+VERSION\s+([0-9.]+)",
                  (LIB / "CMakeLists.txt").read_text(encoding="utf-8"))
    cmake = m.group(1) if m else None
    pio = json.loads((LIB / "library.json").read_text(encoding="utf-8")).get("version")

    sources = {
        "feplib.h FEPLIB_VERSION_MAJOR/MINOR/PATCH": numbers,
        "feplib.h FEPLIB_VERSION_STRING": string,
        "CMakeLists.txt project(VERSION)": cmake,
        "library.json version": pio,
    }
    for doc in DOCS:
        for n, line in enumerate(doc.read_text(encoding="utf-8").splitlines(), 1):
            for m in re.finditer(r"zephyr-v(\d+\.\d+\.\d+)", line):
                sources[f"{doc.relative_to(ROOT).as_posix()}:{n} zephyr-v"] = m.group(1)
    if args.tag is not None:
        tm = re.fullmatch(r"v(\d+\.\d+\.\d+)", args.tag)
        if not tm:
            print(f"tag {args.tag!r} is not vMAJOR.MINOR.PATCH", file=sys.stderr)
            return 1
        sources[f"tag {args.tag}"] = tm.group(1)

    values = set(sources.values())
    if len(values) == 1 and None not in values:
        print(values.pop())
        return 0
    print("FEPLib version mismatch:", file=sys.stderr)
    for where, value in sources.items():
        print(f"  {where}: {value if value is not None else 'not found'}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
