# FEPLib power phases on FreeRTOS (NUCLEO-L476RG)

The FreeRTOS version of the Zephyr example [`feplib_power_phases`](../../Zephyr/feplib_power_phases): the same cycles, phases, lengths and marker names, so the two recordings can be compared phase by phase. It needs only the board and the OpenEPT probe.

| Phase | What the chip does | Length |
|-------|--------------------|--------|
| Deep sleep STOP2 | STOP2, woken by LPTIM1 on the LSI oscillator | 500 ms |
| Sleep mode WFI | `vTaskDelay()`: the idle task sleeps with WFI, clocks keep running | 500 ms |
| LED LD2 on | Like sleep, with LD2 on, off and on again | 3 × 500 ms |
| CPU integer loop | Integer arithmetic at 80 MHz | 500 ms |
| CPU FPU loop | Floating-point arithmetic | 500 ms |
| Flash erase and write | Erase and program 2 pages at the end of flash bank 2 | about 90 ms |
| CPU bursts 10x5ms | 5 ms of CPU work every 50 ms | 500 ms |

Each phase is framed by `<name> Start` and `<name> End`, inside `Cycle N Start` / `Cycle N End`, inside `Program Start` / `Program End`. The GUI's consumption analysis shows them as a tree. Ten cycles take about 41 s; after `Program End` the board stays in STOP2 until reset.

## Build and flash

```sh
cmake -G Ninja -S Source/Examples/FreeRTOS/feplib_power_phases_nucleo_l476rg -B build/freertos_power
cmake --build build/freertos_power
STM32_Programmer_CLI -c port=SWD mode=UR reset=HWrst -w build/freertos_power/feplib_power_phases.elf -v -rst
```

The requirements, wiring and JP6 setup are the same as for [`feplib_freertos_nucleo_l476rg`](../feplib_freertos_nucleo_l476rg/README.md), which also provides this example's toolchain file, linker script, `FreeRTOSConfig.h` and `stm32l4xx_hal_conf.h`. Connect under reset (`mode=UR`): once the program ends, the chip is in STOP2 and the ST-LINK cannot reach it otherwise.

`-DAPP_CYCLES=`, `-DAPP_PHASE_MS=` and `-DAPP_FLASH_PAGES=` change the defaults (10, 500 and 2).

To record a run, start acquisition in the GUI (profile name and Save to file set first), then press the black RESET button. The ST-LINK COM port prints `FEPLib link up` when the probe has answered, and `Program End: STOP2 until reset` at the end.

## Differences from the Zephyr version

- **STOP2:** FreeRTOS has no power management here, so `board_stop2_ms()` does it directly: it suspends the scheduler, starts LPTIM1, enters STOP2 and restores the 80 MHz clock after waking. SysTick is stopped meanwhile, so the RTOS tick does not count the time spent in STOP2.
- **Sleep phases:** the FreeRTOS tick (SysTick, 1 kHz) wakes the core every millisecond, whereas Zephyr on this board runs tickless on LPTIM1. On its own that would make the sleep, LED and burst phases read slightly higher, but on our board every active phase read lower than with Zephyr (about 23% less energy per cycle). Zephyr's clock and flash settings and the peripherals it enables differ from this example's and are the likely cause.
- **Flash:** the flash phase uses the last 32 KB of bank 2 (0x080F8000 to 0x080FFFFF), the area that Zephyr calls `storage_partition`. The program image is about 26 KB, far below it.
