# FEPLib for Zephyr

The OpenEPT Firmware Energy Profiling Library as a Zephyr module: mark energy points on an
OpenEPT Energy Profiler Probe from application code (a SYNC GPIO edge plus the point's name
over UART), and see them on the probe's current and voltage graphs.

> **This branch is generated.** Every change to [feature/restructure-multi-os](https://github.com/OpenEPT/FEPLib/tree/feature/restructure-multi-os) that passes CI is
> exported here by the `zephyr-branch` job of `.github/workflows/feplib-ci.yml`. Open issues
> and pull requests against `feature/restructure-multi-os`, not this branch. Each commit names the main-repository
> commit it was made from in its `Source-Commit:` trailer.

## Add it to your workspace

`west.yml`:

```yaml
manifest:
  projects:
    - name: feplib
      url: https://github.com/OpenEPT/FEPLib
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
/ {
    zephyr,user {
        feplib-uart = <&usart2>;
        feplib-sync-gpios = <&gpioa 5 GPIO_ACTIVE_HIGH>;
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

## What is here

| Path | Content |
|------|---------|
| `zephyr/module.yml` | Module definition: build, Kconfig, samples and tests |
| `include/`, `src/`, `compat/` | The library (`compat/`: the FEPLib 1.x `OpenEPT_ED_*` API) |
| `port/zephyr/` | Zephyr UART/GPIO port and `k_mutex` OS layer |
| `samples/feplib_power_phases/` | On-chip workloads with distinct current draw, marked with energy points |
| `samples/feplib_zephyr_example/` | Energy points from two threads, sent to an OpenEPT probe |
| `tests/port/` | ztest suite: the port against a probe emulator on an emulated UART and GPIO, no hardware needed |
| `Scripts/probe_emulator.py` | Stands in for the probe on a PC serial port |

Run the tests and build the samples with twister, from the workspace:

```
west twister -T modules/lib/feplib/tests -T modules/lib/feplib/samples -p native_sim/native/64
```

## Documentation

[Integration](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Integration.md#zephyr) ·
[Protocol](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Protocol.md) ·
[Porting](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Porting.md) ·
[Testing](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Testing.md)

Licensed under the Apache License 2.0: see `LICENSE` and `NOTICE`.
