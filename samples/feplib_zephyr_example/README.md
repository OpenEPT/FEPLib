# FEPLib Zephyr example

Energy points from two threads (`main` and a periodic "sensor" thread). FEPLib's `k_mutex` layer keeps their frames apart. The UART and SYNC pin come from the `zephyr,user` node in the board overlays under `boards/`.

## Boards

| Board | Build target | Probe link | SYNC |
|-------|--------------|------------|------|
| AD-APARD32690-SL (rev. D and E) | `apard32690/max32690/m4` | UART1, Arduino D1 (TX, P2.16) / D0 (RX, P2.14), 3.3 V | Arduino D2 (P2.13), 3.3 V |
| NUCLEO-H755ZI-Q | `nucleo_h755zi_q/stm32h755xx/m7` | USART2, TX = PD5, RX = PA3 | PA5 |
| NUCLEO-L476RG | `nucleo_l476rg` | USART1, Arduino D8 (TX, PA9) / D2 (RX, PA10) | Arduino D7 (PA8) |

On the NUCLEO-L476RG, remove jumper JP6 (IDD) and connect the probe's current input across its two pins: the probe then measures the STM32 supply alone. SYNC is not on the user LED because the LED current would be part of that measurement. With JP6 removed, the STM32 is powered only while the probe passes current across JP6, so flash with JP6 fitted (otherwise the ST-LINK reports that it failed to initialize the target).

Wire GND as well as TX, RX and SYNC, and mind the power order and when to start recording: see [Connecting the probe](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Integration.md#connecting-the-probe).

```sh
west build -b apard32690/max32690/m4 samples/feplib_zephyr_example
west flash
```

For another board, add `boards/<board>.overlay` with a `zephyr,user` node (see the existing ones) and enable the UART you use.

## No probe? (AD-APARD32690-SL, NUCLEO-L476RG)

```sh
west build -b apard32690/max32690/m4 samples/feplib_zephyr_example -- -DFILE_SUFFIX=emulator
west flash
python Scripts/probe_emulator.py COM7      # the MAX32625PICO's virtual COM port
```

`FILE_SUFFIX=emulator` selects `prj_emulator.conf` and `boards/<board>_emulator.overlay`. FEPLib then uses the UART behind the debugger's virtual COM port, and the console is switched off. The PC script answers START/STOP and prints every energy point.

| Board | Probe link | SYNC |
|-------|------------|------|
| AD-APARD32690-SL | UART0 on the SWD connector P9 (jumpers P55 and P50 set to 2-3), MAX32625PICO virtual COM port | blue user LED (P2.1) |
| NUCLEO-L476RG | USART2, ST-LINK virtual COM port | green user LED LD2 (PA5) |

For the NUCLEO-L476RG use `-b nucleo_l476rg`. `west flash` needs STM32CubeProgrammer; without it, copy `build/zephyr/zephyr.bin` to the board's `NOD_L476RG` USB drive.

More options, including how to count SYNC edges with a USB-UART adapter, are in [Documentation/Testing.md](https://github.com/OpenEPT/FEPLib/blob/feature/restructure-multi-os/Documentation/Testing.md).
