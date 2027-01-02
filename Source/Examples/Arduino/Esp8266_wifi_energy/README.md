# ESP8266 WiFi energy test

Measures how much current an ESP-12E (ESP8266) draws with different WiFi settings. The
board connects to your access point with one configuration after another and does the
same work each time. FEPLib marks the start and end of every step, so the OpenEPT GUI
can show the energy of each one.

One run takes about 5 minutes. For results from a real run, see
[WiFi_Energy_Report.md](WiFi_Energy_Report.md).

## What you need

- An ESP-12E board, such as a NodeMCU
- An OpenEPT probe. **The test does not start until a probe answers:** the program waits
  at boot. To try it without a probe, see [Without a probe](#without-a-probe).
- A 2.4 GHz access point with WPA2 (AES) that allows 802.11b, g and n. Stages that cannot
  connect are skipped.
- [PlatformIO](https://platformio.org/) (VS Code extension or command line)

## Wiring

| ESP-12E | OpenEPT probe (J9) |
|---|---|
| TX (GPIO1) | RX |
| RX (GPIO3) | TX |
| GPIO5 (D1 on NodeMCU) | SYNC |
| GND | GND |

To measure current, the board must also be powered through the probe.

Power the board before the probe, and turn the probe off first. Otherwise the probe can
power the board through its UART pin.

## Build and flash

1. Clone the whole FEPLib repository. The example uses the library from `Source/FEPLib`,
   so this folder does not build on its own.
2. Copy `include/secrets.h.example` to `include/secrets.h` and enter your WiFi name and
   password. Git ignores `secrets.h`.
3. Open this folder (`Source/Examples/Arduino/Esp8266_wifi_energy`) in PlatformIO.
4. Click **Upload**, or run:

   ```
   pio run -t upload
   ```

The probe uses the same serial pins as flashing. If the upload fails, disconnect the
probe's TX and RX wires, upload, then connect them again.

Start the recording in the OpenEPT GUI, then reset the board to run the test.

## Without a probe

`Scripts/probe_emulator.py` can answer in place of the probe over the board's USB serial
port. It prints the energy points and log messages, but does not measure current. Flash
the board, close any serial monitor, then run from the repository root:

```
pip install pyserial
python Scripts/probe_emulator.py COM7
```

Replace `COM7` with your board's port (`/dev/ttyUSB0` or similar on Linux). See
[Testing without a probe](../../../../Documentation/Testing.md) for more.

## What the test does

Each stage uses one WiFi configuration:

| Stage | WiFi mode | TX power limit | Sleep |
|---|---|---|---|
| S1 | 802.11b, 1 Mbps | 20.5 dBm | none |
| S2 | 802.11b, 11 Mbps | 20.5 dBm | none |
| S3 | 802.11g, 6 Mbps | 20.5 dBm | none |
| S4 | 802.11g, 54 Mbps | 20.5 dBm | none |
| S5 | 802.11n, MCS0 (6.5 Mbps)* | 20.5 dBm | none |
| S6 | 802.11n, MCS7 (65 Mbps) | 20.5 dBm | none |
| S7 | 802.11n, MCS7 (65 Mbps) | 10 dBm | none |
| S8 | 802.11n, MCS7 (65 Mbps) | 0 dBm | none |
| S9 | 802.11n, MCS7 (65 Mbps) | 20.5 dBm | modem sleep |
| S10 | 802.11n, MCS7 (65 Mbps) | 20.5 dBm | light sleep |
| S11 | WiFi off, CPU running | - | - |

\* MCS0 is set with `wifi_set_user_fixed_rate()`, because the SDK ignored the rate limit that
the other stages use. To check that it works on your board, look at the `S5 burst` line in
the GUI log: the speed must be below 6.5 Mbps.

S1 to S10 each go through the same steps:

| Step | What happens | Duration |
|---|---|---|
| `Connect` | Connect to the access point | up to 20 s |
| `Idle` | Stay connected, send nothing | 6 s (15 s in S9 and S10) |
| `Paced` | Send one 1400-byte UDP packet every 40 ms | 5 s |
| `Burst` | Send 1400-byte UDP packets as fast as possible | 3 s |

S11 has no steps: it is a single 6 s segment, `WiFi off`. The board then goes into deep sleep. Press reset to run
the test again.

The packets go to the router's discard port (UDP 9), so no server is needed.

## Reading the results

Every segment has a `<name> Start` and a `<name> End` energy point. The OpenEPT Data
Analyzer nests them by time and shows a tree:

```
Program
  802.11b 1 Mbps              S1
    Connect
    Idle
    Paced
    Burst
  802.11b 11 Mbps             S2
    ...
  802.11g 6 Mbps              S3
  802.11g 54 Mbps             S4
  802.11n MCS0 6.5 Mbps       S5
  802.11n MCS7 65 Mbps        S6
  802.11n MCS7 max 10 dBm     S7
  802.11n MCS7 max 0 dBm      S8
  802.11n MCS7 modem sleep    S9
  802.11n MCS7 light sleep    S10
  WiFi off                    S11
```

To compare WiFi modes, compare the same step in different stages, not the stage totals. A
stage total also includes the pauses between steps and the connection time, which varies
from run to run, and S9 and S10 run longer than the others.

The GUI log uses the stage numbers. It shows each stage's settings, signal strength, number of packets queued,
any skipped stage, and why the board last restarted.

Serial is used for the probe link. If you change the code, print with `logInfo()`, not
`Serial.print()`.
