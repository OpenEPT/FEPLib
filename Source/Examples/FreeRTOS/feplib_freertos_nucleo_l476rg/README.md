# FEPLib FreeRTOS example (NUCLEO-L476RG)

Energy points from two FreeRTOS tasks (`app` and a periodic `sensor` task) on the NUCLEO-L476RG. It uses the STM32 HAL port (`port/stm32_hal`) together with the FreeRTOS OS layer (`port/freertos`), whose mutex keeps the two tasks' frames apart. The flow is the same as in the Zephyr example.

FreeRTOS runs with static allocation only (no heap). SysTick drives both the HAL time base and the FreeRTOS tick (`board.c`). The idle hook executes WFI, so the core sleeps during the `idle_start`/`idle_end` window and the probe sees the difference to the `busy` window.

## Requirements

- `arm-none-eabi-gcc` on `PATH` (tested with 10.3-2021.10), CMake 3.20 or newer, Ninja.
- Network access on the first configure. CMake downloads pinned versions of FreeRTOS-Kernel (V11.1.0), CMSIS core (v5.9.0), cmsis-device-l4 (v1.7.5) and the STM32L4 HAL (v1.13.6).

To keep the downloads in one place for all build folders, pass `-DFETCHCONTENT_BASE_DIR=<dir>`. On Windows, keep that path short: the HAL's object paths are long.

## Wiring

| Build | Probe link | SYNC | Status messages |
|-------|------------|------|-----------------|
| default (real probe) | USART1: Arduino D8 (TX, PA9) / D2 (RX, PA10) | Arduino D7 (PA8) | ST-LINK virtual COM port |
| `-DFEPLIB_EMULATOR=ON` | USART2: ST-LINK virtual COM port | green user LED LD2 (PA5) | none |

For current measurement, remove jumper JP6 (IDD) and connect the probe's current input across its two pins. SYNC is not on the user LED in the default build because the LED current would be part of that measurement. With JP6 removed, the STM32 is powered only while the probe passes current across JP6, so flash with JP6 fitted (otherwise the ST-LINK reports that it failed to initialize the target).

Wire GND as well as TX, RX and SYNC, and mind the power order and when to start recording: see [Connecting the probe](../../../../Documentation/Integration.md#connecting-the-probe).

## Build and flash

```sh
cmake -G Ninja -S Source/Examples/FreeRTOS/feplib_freertos_nucleo_l476rg -B build/freertos
cmake --build build/freertos
```

Flash `build/freertos/feplib_freertos.bin` by copying it to the board's `NOD_L476RG` USB drive, or with STM32CubeProgrammer:

```sh
STM32_Programmer_CLI -c port=SWD -w build/freertos/feplib_freertos.elf -rst
```

In the default build, the ST-LINK COM port prints `FEPLib link up` once the probe has answered START.

## No probe?

```sh
cmake -G Ninja -S Source/Examples/FreeRTOS/feplib_freertos_nucleo_l476rg -B build/freertos_emu -DFEPLIB_EMULATOR=ON
cmake --build build/freertos_emu
python Scripts/probe_emulator.py COM3      # the ST-LINK virtual COM port
```

FEPLib then uses the ST-LINK virtual COM port, and the board keeps sending START until the script answers. The script prints every energy point, and LD2 blinks on every energy point. See [Documentation/Testing.md](../../../../Documentation/Testing.md) for the script's options.
