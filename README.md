# FEPLib for Zephyr

The OpenEPT Firmware Energy Profiling Library as a Zephyr module: mark energy points on an
OpenEPT Energy Profiler Probe from application code (a SYNC GPIO edge plus the point's name
over UART), and see them on the probe's current and voltage graphs. It can also mark every
power state entry and exit by itself.

> **This branch is generated.** Every change to [feature/restructure-multi-os](https://github.com/OpenEPT/FEPLib/tree/feature/restructure-multi-os) that passes CI is
> exported here by the `zephyr-branch` job of `.github/workflows/feplib-ci.yml`. Open issues
> and pull requests against `feature/restructure-multi-os`, not this branch. Each commit names the main-repository
> commit it was made from in its `Source-Commit:` trailer.

## Add it to a west workspace

Either add a project to your manifest (`west.yml`):

```yaml
manifest:
  projects:
    - name: feplib
      url: https://github.com/OpenEPT/FEPLib
      revision: zephyr
      path: modules/lib/feplib
```

or, in a workspace whose manifest is the zephyr repository itself (the usual
`west init` workspace), drop the same `manifest:` block into
`zephyr/submanifests/feplib.yaml`. Then:

```
west update feplib
```

The build system finds the module through west; nothing else is needed. To pin a release,
use its tag as `revision`: each FEPLib release `vX.Y.Z` is tagged on this branch as
`zephyr-vX.Y.Z` (for example `revision: zephyr-v2.0.0`). Any commit of the branch works too:
the branch only moves forward, so a pinned commit stays valid. Without west, add the checkout to `ZEPHYR_EXTRA_MODULES` instead.

## Use it in an application

`prj.conf`:

```
CONFIG_SERIAL=y
CONFIG_GPIO=y
CONFIG_FEPLIB=y
```

Devicetree overlay, naming the UART wired to the probe and the SYNC pin:

```dts
/ {
    zephyr,user {
        feplib-uart = <&usart1>;
        feplib-sync-gpios = <&gpioa 8 GPIO_ACTIVE_HIGH>;
    };
};
```

Code:

```c
#include "feplib.h"
#include "feplib_port_zephyr.h"

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr,   &fep_os };
static feplib_t              fep;

feplib_init(&fep, &fep_cfg);
feplib_start(&fep);              /* waits for the probe's "OK" */
feplib_ep(&fep, "radio_on");     /* SYNC edge + name */
```

Kconfig options: `CONFIG_FEPLIB_MAX_PAYLOAD_LEN`, `CONFIG_FEPLIB_RESPONSE_TIMEOUT_MS`,
`CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS`, `CONFIG_FEPLIB_TX_BUFFER`, `CONFIG_FEPLIB_ARG_CHECKS`,
`CONFIG_FEPLIB_LEGACY_API`, and `CONFIG_FEPLIB_ZEPHYR_PORT` (disable it to supply your own
port).

## Power management

The PM policy, not the application, decides when a Zephyr system sleeps. The power state
markers put what the kernel did on the probe's current graph: which state it chose, when it
entered and left it, and every wake-up in between. This shows whether an idle period really
reaches the expected deep state, and where unexpected wake-ups come from. Runtime PM on the
probe UART keeps the measuring link from holding the chip awake.

- **Energy points at power state transitions** (`CONFIG_FEPLIB_PM_STATE_MARKERS`, needs
  `CONFIG_PM`). After `feplib_zephyr_pm_markers_enable(&fep)`, a PM notifier toggles SYNC at
  every power state entry and exit, and the names (`PM suspend-to-idle/3 enter`, `... exit`)
  follow from the system work queue after the wake-up. Each STOP mode, for example, then
  shows on the probe's graph at its exact start and end. Sending a name costs about 2.5 ms
  of CPU and UART time per transition at 115200 baud: about 87 us per character plus 3
  bytes of framing, so shorter energy point names mean a smaller current overhead. Timing
  is unaffected: the SYNC edge carries the timestamp.
- **UART runtime PM** (`CONFIG_FEPLIB_PM_DEVICE_RUNTIME`, on with
  `CONFIG_PM_DEVICE_RUNTIME`). The port resumes the UART for each transfer and lets it
  suspend `CONFIG_FEPLIB_PM_UART_SUSPEND_DELAY_MS` after the last one. Enable runtime PM on
  the UART node with `zephyr,pm-device-runtime-auto;`, and give its TX pin a pull-up so the
  probe's RX line stays idle while the UART is suspended.

`samples/feplib_power_phases` has a build with both (`pm.conf`, `pm.overlay`).

## What is here

| Path | Content |
|------|---------|
| `zephyr/module.yml` | Module definition: build, Kconfig, samples and tests |
| `include/`, `src/`, `compat/` | The library (`compat/`: the FEPLib 1.x `OpenEPT_ED_*` API) |
| `port/zephyr/` | Zephyr UART/GPIO port, `k_mutex` OS layer and power state markers |
| `samples/feplib_power_phases/` | On-chip workloads with distinct current draw, marked with energy points |
| `samples/feplib_zephyr_example/` | Energy points from two threads, sent to an OpenEPT probe |
| `tests/port/` | ztest suite: the port against a probe emulator on an emulated UART and GPIO, no hardware needed; `pm.conf`: the power state markers on native_sim |
| `Scripts/probe_emulator.py` | Stands in for the probe on a PC serial port |

## Build the samples and run the tests

From the workspace:

```
west build -b nucleo_l476rg modules/lib/feplib/samples/feplib_power_phases
west twister -T modules/lib/feplib/tests -T modules/lib/feplib/samples -p native_sim/native/64
```

The tests run on `native_sim` (Linux) without hardware; the samples are built for their
boards.

## Documentation

[Integration](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Integration.md#zephyr) ·
[Protocol](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Protocol.md) ·
[Porting](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Porting.md) ·
[Testing](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Testing.md)

Licensed under the Apache License 2.0: see `LICENSE` and `NOTICE`.
