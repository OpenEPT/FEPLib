# FEPLib Zephyr example

Energy points from two threads (`main` and a periodic "sensor" thread). FEPLib's `k_mutex` layer keeps their frames apart. The UART and SYNC pin come from the `zephyr,user` node in the board overlays under `boards/`.

## Boards

| Board | Build target | Probe link | SYNC |
|-------|--------------|------------|------|
| AD-APARD32690-SL (rev. D and E) | `apard32690/max32690/m4` | UART1, Arduino D1 (TX, P2.16) / D0 (RX, P2.14), 3.3 V | Arduino D2 (P2.13), 3.3 V |
| NUCLEO-H755ZI-Q | `nucleo_h755zi_q/stm32h755xx/m7` | USART2, TX = PD5, RX = PA3 | PA5 |

```sh
west build -b apard32690/max32690/m4 Source/Examples/Zephyr/feplib_zephyr_example
west flash
```

For another board, add `boards/<board>.overlay` with a `zephyr,user` node (see the existing ones) and enable the UART you use.

## No probe? (AD-APARD32690-SL)

```sh
west build -b apard32690/max32690/m4 Source/Examples/Zephyr/feplib_zephyr_example -- -DFILE_SUFFIX=emulator
west flash
python Scripts/probe_emulator.py COM7      # the MAX32625PICO's virtual COM port
```

`FILE_SUFFIX=emulator` selects `prj_emulator.conf` and `boards/apard32690_max32690_m4_emulator.overlay`. FEPLib then uses UART0, the UART on the SWD connector P9 (jumpers P55 and P50 set to 2-3), and the console is switched off. The PC script answers START/STOP and prints every energy point. The blue LED blinks on every energy point.

More options, including how to count SYNC edges with a USB-UART adapter, are in [Documentation/Testing.md](../../../../Documentation/Testing.md).
