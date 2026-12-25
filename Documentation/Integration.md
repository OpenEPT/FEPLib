# Integration guide

FEPLib has three layers. You pick one item from each:

| Layer | What it does | Options |
|-------|--------------|---------|
| **Core** (`src/feplib.c`) | Protocol, SYNC state, argument checks | Always the same, plain C99 |
| **Port** (`port/<name>`) | UART write/read + SYNC GPIO | `stm32_hal`, `arduino`, `zephyr`, `linux`, `template` (your own) |
| **OS layer** (optional) | Mutex for multi-threaded use | none (bare-metal), `freertos`, `zephyr`, `linux` (pthread) |

```
 application ──► feplib.h API ──► core ──► feplib_port_t ──► UART + SYNC GPIO
                                     └───► feplib_os_t (lock/unlock, optional)
```

The port and OS layer are `const` tables of function pointers. Their state (UART handle, file descriptor, mutex) lives in a context object that you own. No dynamic memory is used anywhere.

| Environment | Port | OS layer | Example |
|-------------|------|----------|---------|
| Bare-metal STM32 (any family) | `stm32_hal` | — | [Source/Examples/BareMetal](../Source/Examples/BareMetal) |
| FreeRTOS on STM32 | `stm32_hal` | `freertos` | FreeRTOS section below |
| Arduino / ESP8266 / AVR | `arduino` | — | [Source/Examples/Arduino](../Source/Examples/Arduino) |
| Arduino-ESP32 (FreeRTOS underneath) | `arduino` | `freertos` if several tasks use FEPLib | — |
| Zephyr | `zephyr` | `zephyr` | [Source/Examples/Zephyr](../Source/Examples/Zephyr) |
| Linux (SBC or PC) | `linux` | `linux` (pthread) | [Source/Examples/Linux](../Source/Examples/Linux) |
| Anything else | copy `template` | none, or your own | [Porting.md](Porting.md) |

---

## API in one minute

```c
#include "feplib.h"

static feplib_t fep;                         /* one instance per probe link */

feplib_init(&fep, &cfg);                     /* port init, SYNC low */
feplib_start(&fep);                          /* "0:START" -> waits for "OK" */

feplib_ep(&fep, "tx_begin");                 /* SYNC edge + name */
radio_send();
feplib_ep(&fep, "tx_end");

feplib_ep_mark(&fep);                        /* edge only: ISR-safe, one GPIO write */
feplib_ep_name(&fep, "irq", 3);              /* ...its name, later */

feplib_info(&fep, "battery low");            /* text shown in the GUI log */
feplib_stop(&fep);
```

Every function returns `feplib_status_t` (`FEPLIB_OK` = 0, errors are negative). `feplib_strerror()` turns a status into text.

**Thread safety.** With an OS layer, every call except `feplib_ep_mark()` takes the mutex, so names cannot interleave and SYNC edges stay paired with their names. `feplib_ep_mark()` takes no lock so it can run in an ISR. Do not call it at the same time as `feplib_ep()` on the same instance (the SYNC level would race).

---

## Bare-metal

Add `src/feplib.c` and one port to your build, plus `include/` and the port folder to the include path.

**STM32 (CubeMX / STM32CubeIDE).** Initialize the UART and SYNC pin with CubeMX as usual, then:

```c
#include "feplib.h"
#include "feplib_port_stm32_hal.h"     /* includes "main.h" -> your family's HAL */

static const feplib_stm32_hal_t fep_hw  = { &huart2, GPIOA, GPIO_PIN_5, 100 /* tx timeout ms */ };
static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw, NULL, NULL };
static feplib_t                 fep;

feplib_init(&fep, &fep_cfg);
```

In STM32CubeIDE you can link the files instead of copying them (see the CM7 project in [Source/Examples/BareMetal](../Source/Examples/BareMetal)): add `feplib.c` and `feplib_port_stm32_hal.c` as linked resources, and add `Source/FEPLib/include` and `Source/FEPLib/port/stm32_hal` to the include paths.

If your HAL is not reachable through `main.h`, build with `-DFEPLIB_STM32_HAL_HEADER=\"stm32l4xx_hal.h\"`.

**CMake** (e.g. a project like OpenEPT-Firmware):

```cmake
add_subdirectory(path/to/FEPLib/Source/FEPLib feplib)
target_link_libraries(my_firmware PRIVATE feplib feplib::port_stm32_hal)
```

The `feplib::port_*` and `feplib::os_*` targets are CMake INTERFACE libraries. Their sources compile inside your target, with your HAL and FreeRTOS include paths and compile flags.

---

## FreeRTOS

Keep the hardware port and add the FreeRTOS OS layer. It creates a mutex in `feplib_init()`: static if `configSUPPORT_STATIC_ALLOCATION == 1`, dynamic otherwise.

```c
#include "feplib.h"
#include "feplib_port_stm32_hal.h"
#include "feplib_os_freertos.h"

static const feplib_stm32_hal_t fep_hw = { &huart2, GPIOA, GPIO_PIN_5, 100 };
static feplib_freertos_t        fep_os;                     /* zero-initialized */
static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw,
                                            &feplib_os_freertos,    &fep_os };
static feplib_t                 fep;

int main(void)
{
    HAL_Init(); SystemClock_Config(); MX_GPIO_Init(); MX_USART2_UART_Init();
    feplib_init(&fep, &fep_cfg);              /* allowed before the scheduler starts */
    xTaskCreate(app_task, "app", 512, NULL, 2, NULL);
    vTaskStartScheduler();
}

static void app_task(void *arg)
{
    feplib_start(&fep);
    for (;;) {
        feplib_ep(&fep, "work_start");
        do_work();
        feplib_ep(&fep, "work_end");
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
```

Requirements in `FreeRTOSConfig.h`: `configUSE_MUTEXES 1` and `INCLUDE_xTaskGetSchedulerState 1`.

A complete, runnable version for the NUCLEO-L476RG, with a probe-less build, is in [Source/Examples/FreeRTOS/feplib_freertos_nucleo_l476rg](../Source/Examples/FreeRTOS/feplib_freertos_nucleo_l476rg/README.md).

The STM32 HAL port uses blocking (polling) transfers, so the calling task occupies the CPU for the frame time (about 87 µs per byte at 115200 baud). If that matters, write a port whose `write()` hands the frame to a DMA/interrupt driver.

---

## Zephyr

FEPLib is a Zephyr module. The `zephyr` branch carries it on its own: the library, the Zephyr port, the samples and the ztest suite, without the other ports and examples. Add it to your `west.yml`:

```yaml
manifest:
  projects:
    - name: feplib
      url: https://github.com/OpenEPT/FEPLib
      revision: zephyr        # or a commit of the branch, to pin a version
      path: modules/lib/feplib
```

The `zephyr` branch is generated: CI exports it from `master` with [Scripts/export_zephyr_module.py](../Scripts/export_zephyr_module.py) after every push that passes, and adds one commit per change, never rewriting history, so a pinned commit stays valid. Each commit names its `master` commit in a `Source-Commit:` trailer. Send changes to `master`.

The whole repository works as a module too (`zephyr/module.yml` at its root): use `revision: master`, or point `ZEPHYR_EXTRA_MODULES` at a checkout, as the examples do. Then:

`prj.conf`
```
CONFIG_SERIAL=y
CONFIG_GPIO=y
CONFIG_FEPLIB=y
```

devicetree overlay
```dts
/ {
    zephyr,user {
        feplib-uart = <&usart2>;
        feplib-sync-gpios = <&gpioa 5 GPIO_ACTIVE_HIGH>;
    };
};
```

code
```c
#include "feplib.h"
#include "feplib_port_zephyr.h"

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr,   &fep_os };
```

Kconfig options: `CONFIG_FEPLIB_MAX_PAYLOAD_LEN`, `CONFIG_FEPLIB_RESPONSE_TIMEOUT_MS`, `CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS`, `CONFIG_FEPLIB_TX_BUFFER`, `CONFIG_FEPLIB_ARG_CHECKS`, `CONFIG_FEPLIB_LEGACY_API`, and `CONFIG_FEPLIB_ZEPHYR_PORT` (disable it to supply your own port).

The Zephyr port uses the UART polling API, so it works with every UART driver. While waiting for the probe's reply, `read()` busy-polls with `k_yield()`. That only happens during `feplib_start()` / `feplib_stop()`.

Ready-made overlays for the AD-APARD32690-SL (`apard32690/max32690/m4`), NUCLEO-H755ZI-Q (`nucleo_h755zi_q/stm32h755xx/m7`) and NUCLEO-L476RG (`nucleo_l476rg`) are in [Source/Examples/Zephyr/feplib_zephyr_example](../Source/Examples/Zephyr/feplib_zephyr_example/README.md). That folder also has a probe-less build for the APARD32690 and the NUCLEO-L476RG (`-DFILE_SUFFIX=emulator`). To test without a probe, see [Testing.md](Testing.md).

---

## Linux

```c
#include "feplib.h"
#include "feplib_port_linux.h"

static feplib_linux_t     fep_hw = { "/dev/ttyUSB0", 115200, FEPLIB_LINUX_SYNC_RTS, NULL, 0 };
static feplib_posix_os_t  fep_os;
static const feplib_cfg_t fep_cfg = { &feplib_port_linux, &fep_hw, &feplib_os_posix, &fep_os };
```

| `sync_mode` | SYNC source | Typical use |
|-------------|-------------|-------------|
| `FEPLIB_LINUX_SYNC_GPIO` | GPIO line `gpio_line` of `gpiochip` (character device, kernel ≥ 5.10, no libgpiod needed) | Raspberry Pi, BeagleBone, i.MX... |
| `FEPLIB_LINUX_SYNC_RTS` / `_DTR` | Modem-control line of the tty | PC + USB-UART adapter |
| `FEPLIB_LINUX_SYNC_NONE` | — | Info messages / link control only |

RTS and DTR are inverted on most adapters. That does not matter, because the probe triggers on both edges. Call `feplib_port_linux_close()` when you are done. With CMake, link `feplib::port_linux`.

The probe link uses a dedicated serial port. Under Linux, energy points measure the whole system, including other processes.

---

## Arduino / PlatformIO

`Source/FEPLib` contains a PlatformIO `library.json`:

```ini
lib_deps =
    FEPLib=symlink://path/to/FEPLib/Source/FEPLib
```

```cpp
#include "feplib.h"
#include "feplib_port_arduino.h"

static feplib_arduino_t   fep_hw  = { &Serial, 5 /* SYNC pin */ };
static const feplib_cfg_t fep_cfg = { &feplib_port_arduino, &fep_hw, NULL, NULL };
static feplib_t           fep;

void setup() {
    Serial.begin(115200);
    feplib_init(&fep, &fep_cfg);
    feplib_start(&fep);
}
```

Any `Stream` works (HardwareSerial, SoftwareSerial, `Serial1`...). Do not print debug text on the stream used for the probe.

---

## Connecting the probe

Four wires between the DUT and the OpenEPT probe:

| DUT | Probe | Note |
|-----|-------|------|
| UART TX | RX | Crossed over. With TX and RX swapped, `feplib_start()` returns "probe did not respond". |
| UART RX | TX | |
| SYNC GPIO | SYNC | |
| GND | GND | **Required.** Without a common ground, the UART is unreliable and the probe's voltage reading floats (between about 1.1 V and 5.5 V on a NUCLEO-L476RG). |

**Power order.** Power the DUT before the probe, and power the probe down first. A powered probe connected to an unpowered DUT powers it through the UART pin: the probe's TX idles high. The MCU then keeps running with its own supply removed, and its debugger may fail to reset or flash it.

**Start recording before the DUT starts.** The probe answers START whether or not it is recording, so `feplib_start()` succeeding does not mean energy points are being captured: the probe drops energy points that arrive while acquisition is stopped. In the OpenEPT GUI, add the device, select the stream interface (this also creates the energy-point link), enable EP and start acquisition. Then reset the DUT.

---

## Configuration

Set options with `-D...`, with a header named in `FEPLIB_USER_CONFIG_FILE` (CMake cache variable of the same name), or with Kconfig on Zephyr.

| Option | Default | Description |
|--------|---------|-------------|
| `FEPLIB_CFG_MAX_PAYLOAD_LEN` | 97 | Longest name/info message. 97 is the probe's limit. Lower it to shrink `feplib_t`. |
| `FEPLIB_CFG_RESPONSE_TIMEOUT_MS` | 1000 | Wait per reply byte for START/STOP |
| `FEPLIB_CFG_HANDSHAKE_ATTEMPTS` | 0 | START/STOP sends before giving up with `FEPLIB_ERR_TIMEOUT` (no reply) or `FEPLIB_ERR_NACK` (a line other than `OK`). 0 = until the probe answers `OK` (1.x behaviour). |
| `FEPLIB_CFG_MAX_RESPONSE_LEN` | 32 | Longest accepted reply line |
| `FEPLIB_CFG_TX_BUFFER` | 1 | 1: build each frame in `feplib_t` and send it with **one** `write()`. 0: three writes, no buffer. |
| `FEPLIB_CFG_ARG_CHECKS` | 1 | Validate pointers, lengths, and carriage returns in payloads |

Footprint of the core (arm-none-eabi-gcc 10, Cortex-M0+, `-Os`): about 0.9 KB of flash with all features, 0.8 KB with `TX_BUFFER=0` and `ARG_CHECKS=0`. Static RAM: 0 bytes. `feplib_t` is 108 bytes with `TX_BUFFER=1`, 8 bytes without. With `-ffunction-sections -Wl,--gc-sections`, unused API functions are dropped.

---

## Migrating from FEPLib 1.x

Code using `OpenEPT_ED_*` keeps working through the compatibility layer in `compat/`. Add `compat/openept_ed.c` (CMake: `feplib::legacy`; Zephyr: `CONFIG_FEPLIB_LEGACY_API`) and include `openept_ed.h` instead of the old `feplib.h`. Your `OpenEPT_ED_Platform_*` functions stay as they are. `OpenEPT_ED_Platform_SyncToogle()` is no longer needed: the library tracks the SYNC level and calls `SyncUp()` / `SyncDown()`.

To move to the 2.x API:

| 1.x | 2.x |
|-----|-----|
| `OpenEPT_ED_Platform_Xxx()` functions implemented by you | a port from `port/`, or your own `feplib_port_t` |
| `OpenEPT_ED_Init()` | `feplib_init(&fep, &cfg)` |
| `OpenEPT_ED_Start()` / `Stop()` | `feplib_start(&fep)` / `feplib_stop(&fep)` |
| `OpenEPT_ED_SetEPFast(name, len)` | `feplib_ep(&fep, name)` or `feplib_ep_n(&fep, name, len)` |
| `OpenEPT_ED_Record()` | `feplib_ep_mark(&fep)` |
| `OpenEPT_ED_SendEPName(name, len)` | `feplib_ep_name(&fep, name, len)` |
| `OpenEPT_ED_SendInfo(msg)` | `feplib_info(&fep, msg)` |
| `OPEN_EPT_STATUS_OK` / `_ERROR` | `FEPLIB_OK` / negative `feplib_status_t` |
