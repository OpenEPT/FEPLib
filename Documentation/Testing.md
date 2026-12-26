# Testing FEPLib without a probe

Three levels, from no hardware at all to real UART and SYNC hardware on the target. None of them needs an OpenEPT Energy Profiler Probe.

| Level | What runs | What it proves | Hardware |
|-------|-----------|----------------|----------|
| 1. Host unit tests | Core library on the PC with a mock port | Frame format, SYNC sequencing, retries, error handling, 1.x compatibility API | None |
| 2. Zephyr port tests | Zephyr port and `k_mutex` layer against a probe emulator on an emulated UART and GPIO | The Zephyr port, thread safety, `feplib_ep_mark()` from an ISR | None (`native_sim`), or any Zephyr board |
| 3. PC probe emulator | The real application on the target, talking to `Scripts/probe_emulator.py` | Pin muxing, baud rate, real UART driver, SYNC pin | The target and a USB link to its UART |

## 1. Host unit tests

```sh
cmake -S Source/FEPLib -B build/tests -DFEPLIB_BUILD_TESTS=ON
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

## 2. Zephyr port tests (`Source/FEPLib/test/zephyr`)

The suite uses the real `feplib_port_zephyr` and `feplib_os_zephyr`. The `app.overlay` points `feplib-uart` at a `zephyr,uart-emul` device and SYNC at a `zephyr,gpio-emul` pin. Every byte FEPLib writes goes straight to a probe emulator in the test. The emulator parses frames the way the probe firmware does, samples SYNC at the start of each frame, and answers START/STOP.

It checks:

- the START/STOP handshake, retries on a silent probe and on a noise line, and NACK after the last attempt;
- SYNC toggles before every energy-point name and never for info messages;
- invalid payloads are rejected without sending anything or toggling SYNC;
- `feplib_ep_mark()` from a timer ISR, followed by `feplib_ep_name()`;
- two threads sending energy points never interleave frames. The emulator forces a context switch after every byte, so this test fails if the mutex layer is broken.

A second scenario, `feplib.zephyr.port.pm` (`pm.conf`, `pm.overlay`, `native_sim` only), runs the same suite with system and device PM enabled and adds the power state markers (`CONFIG_FEPLIB_PM_STATE_MARKERS`). A test policy enters the one power state of `pm.overlay` when a test asks for it, the way Zephyr's own PM tests do. The tests check that:

- a sleep gives two SYNC edges, one before and one after the power state, and the names `PM suspend-to-idle/3 enter` and `... exit`, in order, before the sleeping thread runs again;
- disabled markers send nothing and leave SYNC alone;
- when the names cannot be sent and the queue fills up, the transitions that do not fit are not marked, and every edge that was made still gets its name, in order.

Because the UART and GPIO are emulated, the same build runs anywhere.

On the PC (Linux or WSL, using the host compiler):

```sh
west twister -T Source/FEPLib/test/zephyr -p native_sim/native/64
```

On a board, for example the AD-APARD32690-SL:

```sh
west build -b apard32690/max32690/m4 Source/FEPLib/test/zephyr
west flash
```

The results appear on the board console. On the APARD32690 that is UART0 on the SWD connector P9, at 115200 baud: the virtual COM port of a MAX32625PICO. On the NUCLEO-L476RG it is the ST-LINK virtual COM port.

CI runs the suite on `native_sim` on every push, against both Zephyr `main` and the latest Zephyr release (v4.5.1).

## 3. PC probe emulator (`Scripts/probe_emulator.py`)

The emulator stands in for the probe. It answers START/STOP with `OK\r` like the probe firmware and prints every energy point and info message with a timestamp.

```sh
pip install pyserial
python Scripts/probe_emulator.py COM7                 # Windows
python Scripts/probe_emulator.py /dev/ttyACM0         # Linux
```

```
Probe emulator on COM7 @ 115200 (reply: ok). Ctrl+C to quit.
[    0.000 s] CTRL  START      -> OK
[    0.001 s] INFO  Zephyr example started
[    0.002 s] EP    #1     idle_start
[    0.203 s] EP    #2     idle_end
...
```

Options:

- `--sync cts`: wire the target's SYNC pin to the USB-UART adapter's CTS input (or `dsr`, `ri`, `cd`). SYNC edges are then counted and compared with the number of energy-point names. The input is polled, so two edges less than about 1 ms apart can be counted as none.
- `--reply silent`, `--reply err`: never answer, or answer with something other than OK. Use these to check the target's handshake retries: in both cases it sends START again, up to `FEPLIB_CFG_HANDSHAKE_ATTEMPTS` times, then reports a timeout or NACK.
- `--quiet`: print only control frames and summaries.

Use a USB-UART adapter at the target's logic level. It must not drive 5 V into a 3.3 V or 1.8 V MCU.

### AD-APARD32690-SL with only the debug cable

The Zephyr example has a probe-less build for the APARD32690. FEPLib uses UART0, which is wired to the SWD connector P9. A MAX32625PICO on P9 exposes UART0 as a virtual COM port, so the cable you flash with is the only connection. SYNC drives the blue user LED, which blinks on every energy point.

1. Set jumpers P55 and P50 to 2-3. This routes UART0 to the SWD connector.
2. Build and flash:
   ```sh
   west build -b apard32690/max32690/m4 Source/Examples/Zephyr/feplib_zephyr_example -- -DFILE_SUFFIX=emulator
   west flash
   ```
3. Run the emulator on the MAX32625PICO's COM port:
   ```sh
   python Scripts/probe_emulator.py COM7
   ```

The board keeps sending START until the emulator answers, so you can start the script before or after flashing. The Zephyr console is off in this build because it shares UART0.

To also check SYNC, use the normal build: FEPLib on the Arduino-header UART (D1 = TX, D0 = RX) and SYNC on D2, all at 3.3 V. Connect a 3.3 V USB-UART adapter to D0/D1 and wire D2 to the adapter's CTS input. Then run `probe_emulator.py <port> --sync cts`. A real probe uses the same three pins, plus GND.
