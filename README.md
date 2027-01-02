OpenEPT is an open-source hardware and software platform designed to help engineers measure, analyze, and optimize energy consumption in battery-powered embedded systems. **FEPLib** (Firmware Energy Profiling Library) is the part that runs on the device under test. It lets firmware mark *energy points* on the OpenEPT Energy Profiler Probe, so the OpenEPT GUI can attribute energy to sections of code: a radio transmission, a sensor read, a sleep period.

[![OpenEPT](Documentation/img/logo.png)](https://openept.net)

Official [youtube](https://www.youtube.com/playlist?list=PLTG-EoxvlLos_3Sex3R0yfDCwpDYyRSOo) channel

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/M4M51XTW8X)

---
# Content
- [Features](#features)
- [Repository Structure](#repository-structure)
- [Quick start](#quick-start)
- [Build and test](#build-and-test)
- [Contributor guide](#contributor-guide)
- [Documentation](#documentation)
- [License](#license)
- [Acknowledgments](#acknowledgments)

---
# Features

```c
feplib_start(&fep);              // open the link to the probe
feplib_ep(&fep, "tx_begin");     // SYNC edge = exact timestamp, then the name over UART
radio_send();
feplib_ep(&fep, "tx_end");
```

* **One library for bare-metal, FreeRTOS, Zephyr, Linux and Arduino.** A portable C99 core with small, swappable port and OS layers.
* **Ready-made ports:** STM32Cube HAL (any STM32 family), Arduino (ESP8266, ESP32, AVR...), Zephyr (devicetree UART + GPIO), and Linux (tty + GPIO character device, or the RTS/DTR line of a USB-UART adapter). A template is provided for anything else.
* **Thread-safe when you need it:** optional FreeRTOS, Zephyr and pthread mutex layers. Bare-metal builds pay nothing for it.
* **Small:** about 0.9 KB of flash on Cortex-M0+, no static RAM, no heap. Each frame goes out in a single driver `write()`.
* **ISR-friendly:** `feplib_ep_mark()` costs one GPIO write; the name can follow later with `feplib_ep_name()`.
* **Low measurement overhead:** the timestamp is the SYNC edge, so the name's UART transfer does not affect timing. Short names keep the awake time small, at about 87 µs per character at 115200 baud ([Integration guide](Documentation/Integration.md#api-in-one-minute)).
* **Zephyr power management:** optional energy points at every power state entry and exit show what the PM policy actually did, and the probe UART can suspend between frames.
* **Drop-in for 1.x:** the `OpenEPT_ED_*` API remains available through `compat/`.
* Integrates through CMake, the Zephyr module system, PlatformIO, or STM32CubeIDE linked files. No copying of sources is needed.

### Wiring

| DUT | Probe (J9, DUT profiling interface) |
|-----|------------------------------------|
| UART TX | RX |
| UART RX | TX |
| GPIO (SYNC) | SYNC |
| GND | GND |

UART: 115200 baud, 8N1. See [Documentation/Protocol.md](Documentation/Protocol.md) for the frame format.

---
# Repository Structure

| Path | Description |
|------|-------------|
| `Source/FEPLib/include` | Public headers: `feplib.h` (API), `feplib_port.h` (port/OS interfaces), `feplib_config.h` (compile-time options) |
| `Source/FEPLib/src` | Portable protocol core |
| `Source/FEPLib/port` | Ports and OS layers (see below) |
| `Source/FEPLib/compat` | FEPLib 1.x `OpenEPT_ED_*` compatibility API |
| `Source/FEPLib/test` | Host unit tests (mock port); `zephyr/`: Zephyr port tests against a probe emulator |
| `Source/FEPLib/CMakeLists.txt`, `library.json` | CMake and PlatformIO integration |
| `Source/Examples` | Example projects, grouped by environment |
| `zephyr/module.yml` | Makes the repository a Zephyr module. The generated `zephyr` branch carries the module on its own, for `west.yml` (see [Integration](Documentation/Integration.md#zephyr)) |
| `Documentation` | Integration, porting and protocol guides, contributor guide, Doxygen configuration |
| `Scripts` | Cross-compile checks and the Linux pty test used by CI; `probe_emulator.py`, a PC stand-in for the probe; the export of the `zephyr` branch |
| `.github/workflows` | CI: unit tests, Linux build and pty test, arm-none-eabi cross-compile, PlatformIO build, Zephyr tests and board builds; publishes the `zephyr` branch |

## Ports (`Source/FEPLib/port`)

| Port | Environment | Provides |
|------|-------------|----------|
| `stm32_hal` | Bare-metal or FreeRTOS, any STM32 with STM32Cube HAL | `feplib_port_stm32_hal` |
| `arduino` | Arduino framework (ESP8266, ESP32, AVR, SAMD, RP2040...) | `feplib_port_arduino` |
| `freertos` | FreeRTOS, combined with any hardware port | `feplib_os_freertos` (mutex) |
| `zephyr` | Zephyr RTOS | `feplib_port_zephyr`, `feplib_os_zephyr` |
| `linux` | Embedded Linux, PC | `feplib_port_linux`, `feplib_os_posix` |
| `template` | Starting point for new hardware | `feplib_port_template` |

## Examples (`Source/Examples`)

| Example | Environment | Build |
|---------|-------------|-------|
| `BareMetal/NucleoH755ziq_Lib_Example` | NUCLEO-H755ZI-Q, STM32 HAL, no RTOS | STM32CubeIDE (import the project folder) |
| `Arduino/Esp12e_udp_example` | ESP-12E (ESP8266), Wi-Fi UDP bursts | PlatformIO: `pio run` |
| `Arduino/Esp8266_wifi_energy` | ESP-12E (ESP8266): current with different Wi-Fi rates, TX power limits and sleep modes, with a measured report | PlatformIO: copy `include/secrets.h.example` to `include/secrets.h`, then `pio run` |
| `FreeRTOS/feplib_freertos_nucleo_l476rg` | NUCLEO-L476RG, STM32 HAL, FreeRTOS, two tasks | CMake: `cmake -G Ninja -S ... -B build` |
| `FreeRTOS/feplib_power_phases_nucleo_l476rg` | FreeRTOS, NUCLEO-L476RG: the same power phases as `Zephyr/feplib_power_phases`, to compare the two | CMake: `cmake -G Ninja -S ... -B build` |
| `Zephyr/feplib_zephyr_example` | Zephyr, two threads (AD-APARD32690-SL, NUCLEO-H755ZI-Q, NUCLEO-L476RG) | `west build -b apard32690/max32690/m4 ...` |
| `Zephyr/feplib_power_phases` | Zephyr, NUCLEO-L476RG: STOP2, sleep, LED, CPU, FPU, flash and burst phases to see on the current graph | `west build -b nucleo_l476rg ...` |
| `Linux/feplib_linux_example` | Linux, two pthreads, SYNC via RTS/DTR/GPIO | CMake |

---
# Quick start

1. Pick a port (and an OS layer if several threads use FEPLib).
2. Add FEPLib to your build:
   * **CMake:** `add_subdirectory(Source/FEPLib)` then link `feplib` and `feplib::port_<name>`.
   * **Zephyr:** add the `zephyr` branch to your west manifest (`revision: zephyr-v2.0.0` pins this release), then set `CONFIG_FEPLIB=y`.
   * **PlatformIO:** `lib_deps = FEPLib=symlink://<path>/Source/FEPLib`.
   * **STM32CubeIDE / other IDEs:** add `src/feplib.c` and the port's `.c` file, plus `include/` and the port folder to the include path.
3. Initialize and mark points:

```c
#include "feplib.h"
#include "feplib_port_stm32_hal.h"

static const feplib_stm32_hal_t fep_hw  = { &huart2, GPIOA, GPIO_PIN_5, 100 };
static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw, NULL, NULL };
static feplib_t                 fep;

feplib_init(&fep, &fep_cfg);
feplib_start(&fep);
feplib_ep(&fep, "sensor_read");
```

The [Integration guide](Documentation/Integration.md) has complete snippets for each environment, all configuration options, and the 1.x → 2.x migration table.

---
# Build and test

```bash
# Unit tests on the host (gcc, clang or MSVC)
cmake -S Source/FEPLib -B build/tests -DFEPLIB_BUILD_TESTS=ON
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure

# Cross-compile checks for Cortex-M (+ FreeRTOS layer if FREERTOS_DIR is set)
Scripts/check_cross_compile.sh

# API reference
cd Documentation/FEPLib/Doxygen && doxygen
```

---
# Contributor guide

Contributions are welcome: new ports, examples, fixes, documentation. The full workflow (fork, branch naming, code rules, tests, pull requests) is in the [Contributor guide](Documentation/ContributorGuide.md).

---
# Documentation

* [Integration guide](Documentation/Integration.md): bare-metal, FreeRTOS, Zephyr, Linux, Arduino; configuration; migrating from 1.x
* [Porting guide](Documentation/Porting.md): supporting new hardware or an RTOS
* [Protocol](Documentation/Protocol.md): the DUT ↔ probe wire format
* [Testing without a probe](Documentation/Testing.md): unit tests, Zephyr port tests on emulated hardware, PC probe emulator
* Platform-wide documentation: [Materials](https://www.openept.net/pages/materials) on the official project website

---
# License

FEPLib is licensed under the [Apache License 2.0](LICENSE) (`SPDX-License-Identifier: Apache-2.0`), the same license as Zephyr and CMSIS. You can link it into proprietary or open-source firmware. Keep the license and [NOTICE](NOTICE) with the source, and mark files you modify.

The STM32 example contains code from STMicroelectronics and Arm (CubeMX-generated files, HAL and CMSIS drivers), which keeps its own licenses as stated in those files. The OpenEPT probe firmware and GUI are separate projects with their own licenses.

---
# Acknowledgments
[![NLNet](https://nlnet.nl/image/logo_nlnet.svg)](https://nlnet.nl/)
