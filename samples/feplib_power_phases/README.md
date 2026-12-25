# FEPLib power phases (NUCLEO-L476RG)

On-chip workloads, each with a different current draw, so the probe's current graph shows clear steps and spikes. It needs no external parts: only the NUCLEO-L476RG and the OpenEPT probe measuring across JP6.

| Phase | What runs | Expected on the current graph |
|-------|-----------|-------------------------------|
| Deep sleep STOP2 | Deep sleep (STOP2); the LPTIM wakes the chip | The lowest level of the cycle |
| Sleep mode WFI | `k_msleep()`: the CPU waits for an interrupt, clocks keep running | A low level, well above STOP2 |
| LED LD2 on | As Sleep mode WFI, with the green LED LD2 on, off and on again (3 × 500 ms) | Up, down and up again by the LED current |
| CPU integer loop | Integer loop on the CPU at 80 MHz | The highest steady level |
| CPU FPU loop | Floating-point loop | Below the integer loop: the divides stall the pipeline |
| Flash erase and write | Erase and program two 2 KB pages of the flash `storage` partition | Roughly 90 ms of flash work |
| CPU bursts 10x5ms | Ten 5 ms busy spikes, 45 ms apart | A row of spikes on the sleep level |

Each phase lasts 500 ms (`CONFIG_APP_PHASE_MS`), except the LED phase (three steps of that length) and the flash phase (as long as the flash work takes). The program runs 10 cycles (`CONFIG_APP_CYCLES`), then stays in deep sleep until reset.

## Markers

Every segment is framed by a `<name> Start` and a `<name> End` energy point:

```
Program Start
  Cycle 1 Start
    Deep sleep STOP2 Start ... Deep sleep STOP2 End
    Sleep mode WFI Start ... Sleep mode WFI End
    ...
    CPU bursts 10x5ms Start ... CPU bursts 10x5ms End
  Cycle 1 End
  Cycle 2 Start
  ...
Program End
```

The GUI's consumption analysis pairs each `Start` with the next `End` of the same name and nests the segments: Program, then the cycles, then the phases. Each segment's consumption and statistics are listed there. The analysis works on a saved recording: set the consumption profile name and tick Save to file before you start the acquisition.

Each marker takes about 2 ms of UART traffic at 115200 baud, so a small bump at every phase boundary is expected.

## Build and flash

```sh
west build -b nucleo_l476rg samples/feplib_power_phases
west flash
```

Wiring is the same as in [feplib_zephyr_example](../feplib_zephyr_example/README.md):

| NUCLEO-L476RG | Probe |
|---------------|-------|
| Arduino D8 (PA9, USART1 TX) | RX |
| Arduino D2 (PA10, USART1 RX) | TX |
| Arduino D7 (PA8) | SYNC |
| GND | GND |

Remove jumper JP6 (IDD) and connect the probe's current input across its two pins. Flash with JP6 fitted: without it the STM32 is not powered. See [Connecting the probe](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Integration.md#connecting-the-probe) for the power order and when to start recording.

If flashing fails because the chip is in STOP2, hold the board's RESET button while `west flash` connects, or copy `build/zephyr/zephyr.bin` to the `NOD_L476RG` USB drive.

## Notes

- **Deep sleep.** `CONFIG_PM` lets Zephyr enter STOP0-2 when idle. `main.c` holds a lock that prevents this except in the deep sleep phase and after Program End, because the STOP modes stop the UART that FEPLib uses.
- **Flash wear.** Each flash page survives about 10,000 erases. Every cycle erases 2 pages (`CONFIG_APP_FLASH_PAGES`), moving through all 16 pages of the 32 KB `storage` partition, so a run of 10 cycles erases each page about once. The partition is overwritten, so don't use this app on a board whose `storage` partition holds data you need.
- **Debugging.** STOP2 stops the debug connection (`CONFIG_STM32_ENABLE_DEBUG_SLEEP_STOP` is off so the debug logic adds no current). A debugger can leave debug in low-power modes on, and only a power-on reset clears it, so `main.c` switches it off at boot. Turn the option on to debug, and expect a higher STOP2 current while it is on.
- **Low currents.** In the first recording STOP2 read 0-1 mA, the same as the probe's reading before the board started. The STM32 draws a few µA in STOP2, so this level is most likely the probe's floor, not the chip.
- **The LED is part of the measurement.** LD2 is powered from the STM32's PA5 pin, so its current flows through JP6. This is why the other examples don't use it for SYNC, and why it serves as a known load here.
