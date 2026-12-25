#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Export FEPLib as a stand-alone Zephyr module: the content of the `zephyr` branch.

    python3 Scripts/export_zephyr_module.py <out_dir> [--ref master]

The module holds only what a Zephyr application needs, laid out the way Zephyr modules
usually are:

    zephyr/module.yml        build, Kconfig, samples and tests for west and twister
    include/ src/ compat/    the library, unchanged
    port/zephyr/             the Zephyr port, its CMakeLists.txt and Kconfig
    samples/<name>/          Source/Examples/Zephyr/<name>
    tests/port/              Source/FEPLib/test/zephyr (ztest suite)
    Scripts/probe_emulator.py, LICENSE, NOTICE, README.md

Sample and test build files and READMEs are rewritten for the new paths; links to the
documentation point to the main repository at --ref. The script fails if a relative link
in the output leads nowhere, so a moved file in the main repository is caught here.

The output depends only on the source tree, not on the commit: when nothing Zephyr-related
changed, it is identical and the publish step skips the commit.

    python3 Scripts/export_zephyr_module.py --sources

prints the paths the module is made from, one per line, for Scripts/publish_zephyr_branch.sh.
"""

import argparse
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO_URL = "https://github.com/OpenEPT/FEPLib"

LIB = ROOT / "Source" / "FEPLib"
COPIES = [  # (source, destination in the module)
    (LIB / "include", "include"),
    (LIB / "src", "src"),
    (LIB / "compat", "compat"),
    (LIB / "port" / "zephyr", "port/zephyr"),
    (LIB / "test" / "zephyr", "tests/port"),
    (ROOT / "Scripts" / "probe_emulator.py", "Scripts/probe_emulator.py"),
    (ROOT / "LICENSE", "LICENSE"),
    (ROOT / "NOTICE", "NOTICE"),
]
SAMPLES = ROOT / "Source" / "Examples" / "Zephyr"

# Applications find the module two levels up instead of four.
APP_MODULE_OLD = "list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)"
APP_MODULE_NEW = "list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../..)"

MODULE_YML = """\
# SPDX-License-Identifier: Apache-2.0
name: feplib
build:
  cmake: port/zephyr
  kconfig: port/zephyr/Kconfig
samples:
  - samples
tests:
  - tests
"""

README = """\
# FEPLib for Zephyr

The OpenEPT Firmware Energy Profiling Library as a Zephyr module: mark energy points on an
OpenEPT Energy Profiler Probe from application code (a SYNC GPIO edge plus the point's name
over UART), and see them on the probe's current and voltage graphs.

> **This branch is generated.** Every change to [{ref}]({url}/tree/{ref}) that passes CI is
> exported here by the `zephyr-branch` job of `.github/workflows/feplib-ci.yml`. Open issues
> and pull requests against `{ref}`, not this branch. Each commit names the main-repository
> commit it was made from in its `Source-Commit:` trailer.

## Add it to your workspace

`west.yml`:

```yaml
manifest:
  projects:
    - name: feplib
      url: {url}
      revision: zephyr        # or a commit of this branch, to pin a version
      path: modules/lib/feplib
```

then `west update`. Without west, add the checkout to `ZEPHYR_EXTRA_MODULES`, as the
samples here do.

`prj.conf`:

```
CONFIG_SERIAL=y
CONFIG_GPIO=y
CONFIG_FEPLIB=y
```

Devicetree overlay, naming the UART wired to the probe and the SYNC pin:

```dts
/ {{
    zephyr,user {{
        feplib-uart = <&usart2>;
        feplib-sync-gpios = <&gpioa 5 GPIO_ACTIVE_HIGH>;
    }};
}};
```

Code:

```c
#include "feplib.h"
#include "feplib_port_zephyr.h"

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = {{ &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr,   &fep_os }};
static feplib_t              fep;

feplib_init(&fep, &fep_cfg);
feplib_start(&fep);              /* waits for the probe's "OK" */
feplib_ep(&fep, "radio_on");     /* SYNC edge + name */
```

Kconfig options: `CONFIG_FEPLIB_MAX_PAYLOAD_LEN`, `CONFIG_FEPLIB_RESPONSE_TIMEOUT_MS`,
`CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS`, `CONFIG_FEPLIB_TX_BUFFER`, `CONFIG_FEPLIB_ARG_CHECKS`,
`CONFIG_FEPLIB_LEGACY_API`, and `CONFIG_FEPLIB_ZEPHYR_PORT` (disable it to supply your own
port).

## What is here

| Path | Content |
|------|---------|
| `zephyr/module.yml` | Module definition: build, Kconfig, samples and tests |
| `include/`, `src/`, `compat/` | The library (`compat/`: the FEPLib 1.x `OpenEPT_ED_*` API) |
| `port/zephyr/` | Zephyr UART/GPIO port and `k_mutex` OS layer |
{samples}| `tests/port/` | ztest suite: the port against a probe emulator on an emulated UART and GPIO, no hardware needed |
| `Scripts/probe_emulator.py` | Stands in for the probe on a PC serial port |

Run the tests and build the samples with twister, from the workspace:

```
west twister -T modules/lib/feplib/tests -T modules/lib/feplib/samples -p native_sim/native/64
```

## Documentation

[Integration]({url}/blob/{ref}/Documentation/Integration.md#zephyr) ·
[Protocol]({url}/blob/{ref}/Documentation/Protocol.md) ·
[Porting]({url}/blob/{ref}/Documentation/Porting.md) ·
[Testing]({url}/blob/{ref}/Documentation/Testing.md)

Licensed under the Apache License 2.0: see `LICENSE` and `NOTICE`.
"""

LINK = re.compile(r"\]\(([^)\s#]+)(#[^)\s]*)?\)")


def rewrite(text, ref):
    text = text.replace("Source/Examples/Zephyr/", "samples/")
    text = text.replace("Source/FEPLib/test/zephyr", "tests/port")
    text = text.replace("](../../../../Documentation/", f"]({REPO_URL}/blob/{ref}/Documentation/")
    return text


def copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    if src.is_dir():
        shutil.copytree(src, dst, ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build"))
    else:
        shutil.copy2(src, dst)


def sample_summary(sample_dir):
    """First line of the sample's sample.yaml description, for the README table."""
    for line in (sample_dir / "sample.yaml").read_text(encoding="utf-8").splitlines():
        if line.strip().startswith("description:"):
            return line.split(":", 1)[1].strip()
    return ""


def check_links(out):
    """Every relative link in the module's Markdown files must lead to a file in it."""
    broken = []
    for md in out.rglob("*.md"):
        for target, _ in LINK.findall(md.read_text(encoding="utf-8")):
            if re.match(r"[a-z]+:", target):
                continue
            if not (md.parent / target).resolve().exists():
                broken.append(f"{md.relative_to(out)}: {target}")
    return broken


def sources():
    """Paths in the main repository that the module is made from, this script included."""
    paths = [src for src, _ in COPIES] + [SAMPLES, Path(__file__).resolve()]
    return [p.relative_to(ROOT).as_posix() for p in paths]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out", type=Path, nargs="?", help="output directory (must not exist or be empty)")
    ap.add_argument("--ref", default="master",
                    help="main-repository branch the documentation links point to")
    ap.add_argument("--sources", action="store_true",
                    help="print the source paths the module is made from, and exit")
    args = ap.parse_args()
    if args.sources:
        print("\n".join(sources()))
        return
    if args.out is None:
        ap.error("the output directory is required")
    out = args.out.resolve()

    if out.exists() and any(out.iterdir()):
        sys.exit(f"{out} is not empty")
    out.mkdir(parents=True, exist_ok=True)

    for src, dst in COPIES:
        copy(src, out / dst)

    rows = ""
    apps = [out / "tests" / "port"]
    for sample in sorted(p for p in SAMPLES.iterdir() if (p / "sample.yaml").is_file()):
        copy(sample, out / "samples" / sample.name)
        apps.append(out / "samples" / sample.name)
        rows += f"| `samples/{sample.name}/` | {sample_summary(sample)} |\n"

    for app in apps:
        cmake = app / "CMakeLists.txt"
        text = cmake.read_text(encoding="utf-8")
        if text.count(APP_MODULE_OLD) != 1:
            sys.exit(f"{cmake.relative_to(out)}: expected one line '{APP_MODULE_OLD}'")
        cmake.write_text(text.replace(APP_MODULE_OLD, APP_MODULE_NEW), encoding="utf-8")
        for f in [cmake, *app.glob("*.md")]:
            f.write_text(rewrite(f.read_text(encoding="utf-8"), args.ref), encoding="utf-8")

    (out / "zephyr").mkdir()
    (out / "zephyr" / "module.yml").write_text(MODULE_YML, encoding="utf-8")
    (out / "README.md").write_text(README.format(ref=args.ref, url=REPO_URL, samples=rows),
                                   encoding="utf-8")

    broken = check_links(out)
    if broken:
        sys.exit("broken relative links:\n  " + "\n  ".join(broken))

    files = sorted(p.relative_to(out).as_posix() for p in out.rglob("*") if p.is_file())
    print(f"Zephyr module exported to {out} ({len(files)} files):")
    for f in files:
        print(f"  {f}")


if __name__ == "__main__":
    main()
