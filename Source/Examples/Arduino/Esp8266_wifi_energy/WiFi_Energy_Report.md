# ESP8266 WiFi modes: current consumption

Measured with an OpenEPT probe on an ESP8266-12E running [src/main.cpp](src/main.cpp).

- Recording: `ESP8266_WiFi_bgn`, 2027-01-02, 13:36:14 to 13:41:14
- Sampling: every 0.1 ms, 300.25 s, no gaps
- Current-sensing shunt: 0.2 Ω
- Supply: about 3.33 V
- Result: all stages ran, 104 energy points, every Start has its End, no restarts

## Summary

- **When the device mostly waits, sleep matters most.** Idle current is about 68 mA in every mode without sleep. Modem sleep lowered it to 19.6 mA and light sleep to 5.7 mA in this run.
- **When the device sends data, the rate matters most.** A 1400-byte packet costs about 8.7 mJ at 1 Mbps and 0.27 mJ at 54 Mbps, roughly 32 times less.
- **At similar rates, g and n cost the same.** 802.11g at 6 Mbps and 802.11n at MCS0 (6.5 Mbps) both take about 1.5 mJ per packet.
- **Long range is what the slow rates buy.** By the datasheet, 1 Mbps works with a signal 23 dB weaker than 54 Mbps needs. Range was not measured here.
- **Lower TX power mainly cuts the peaks**, from 223 mA to 144 mA (10 dBm) and 118 mA (0 dBm). Energy per packet falls only about 16% and 25%.
- **Deep sleep is far below everything else**, but the ESP is then disconnected and off. The probe read about 0.2 mA, which is within its error at such low currents.

## What each energy point marks

Each name has a `Start` and an `End` point. The segments are nested: `Program`, then the stage, then the step.

| Segment | What happens | ESP state | Duration |
|---|---|---|---:|
| `Program` | The whole test, first stage to WiFi off | All of the states below | 285.5 s |
| `802.11...` | One WiFi configuration (S1 to S10), including the pauses between steps | | 22.5 to 53.2 s |
| `Connect` | Joining the access point, from `WiFi.begin()` until an IP address is assigned | CPU awake, radio scanning, joining, waiting for DHCP; in S10 some sleep in between | 5.8 to 15.9 s |
| `Idle` | Connected, sending nothing | CPU awake and radio listening; S9 and S10 sleep between access point beacons | 6 s, 15 s in S9 and S10 |
| `Paced` | One 1400-byte UDP packet every 40 ms (125 packets) | CPU awake, short transmissions, listening in between | 5 s |
| `Burst` | 1400-byte UDP packets as fast as possible | CPU awake, sending as often as the radio allows | 3 s |
| `WiFi off` | WiFi switched off with `WiFi.forceSleepBegin()` (S11) | CPU awake, radio off | 6 s |

### Stages in the recording

Times are seconds from the start of the recording.

| Stage | Energy point name | Start (s) | End (s) | Connect (s) | TX limit (dBm) | Sleep | Stage energy (J) |
|---|---|---:|---:|---:|---:|---|---:|
| S1 | `802.11b 1 Mbps` | 2.05 | 26.48 | 7.7 | 20.5 | none | 7.67 |
| S2 | `802.11b 11 Mbps` | 26.48 | 49.11 | 5.9 | 20.5 | none | 6.01 |
| S3 | `802.11g 6 Mbps` | 49.11 | 71.77 | 5.8 | 20.5 | none | 6.39 |
| S4 | `802.11g 54 Mbps` | 71.77 | 94.35 | 5.8 | 20.5 | none | 5.50 |
| S5 | `802.11n MCS0 6.5 Mbps` | 94.35 | 116.96 | 5.8 | 20.5 | none | 6.44 |
| S6 | `802.11n MCS7 65 Mbps` | 116.97 | 139.50 | 5.8 | 20.5 | none | 5.59 |
| S7 | `802.11n MCS7 max 10 dBm` | 139.50 | 162.08 | 5.8 | 10 | none | 5.42 |
| S8 | `802.11n MCS7 max 0 dBm` | 162.09 | 184.61 | 5.8 | 0 | none | 5.31 |
| S9 | `802.11n MCS7 modem sleep` | 184.62 | 227.71 | 5.8 | 20.5 | modem | 7.10 |
| S10 | `802.11n MCS7 light sleep` | 227.72 | 280.95 | 15.9 | 20.5 | light | 7.59 |
| S11 | `WiFi off` | 281.57 | 287.57 | – | – | – | 0.30 |

Every stage connects at full TX power; its own limit is set afterwards.

**Do not compare stage energies with each other.** They include connecting and pauses, and S9 and S10 run about twice as long. Compare the same step in different stages.

### Periods without a step

| Period | What happens |
|---|---|
| Between `Connect End` and `Idle Start` (1 s; 12.5 s in S9 and S10) | One packet to find the router's address, then the stage's TX power is set. S9 and S10 wait longer because automatic sleep starts only 7 to 8 s after connecting. |
| 0.5 s between Idle, Paced and Burst, and after Burst | Pause, so the steps do not overlap |
| After `Program End` (287.58 s to the end) | **Deep sleep**: CPU and radio off until reset. It begins within about 0.1 s and has no energy point, because a sleeping ESP cannot send one. |

## Comparison of WiFi modes

| Stage | Mode | Sensitivity¹ (dBm) | Idle (mA) | Paced (mA) | Burst (mA) | Burst peak (mA) | Time per packet² (ms) | Speed² (Mbps) | Energy per packet² (mJ) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| S1 | 11b, 1 Mbps | -98 | 67.7 | 115.3 | 194.3 | 217 | 11.91 | 0.8 | 8.67 |
| S2 | 11b, 11 Mbps | -91 | 67.6 | 72.4 | 147.8 | 222 | 1.21 | 5.2 | 1.07 |
| S3 | 11g, 6 Mbps | -93 | 67.6 | 75.0 | 179.6 | 214 | 2.06 | 4.4 | 1.51 |
| S4 | 11g, 54 Mbps | -75 | 67.5 | 68.4 | 104.5 | 222 | 0.27 | 14.5 | 0.27 |
| S5 | 11n, MCS0 (6.5 Mbps) | – | 67.5 | 75.7 | 184.9 | 227 | 1.92 | 4.6 | 1.49 |
| S6 | 11n, MCS7 (65 Mbps) | -72 | 67.7 | 69.1 | 112.3 | 223 | 0.27 | 17.7 | 0.24 |
| S7 | 11n, MCS7 (65 Mbps), 10 dBm | -72 | 67.6 | 68.1 | 97.0 | 144 | 0.25 | 18.1 | 0.20 |
| S8 | 11n, MCS7 (65 Mbps), 0 dBm | -72 | 67.6 | 68.0 | 86.9 | 118 | 0.22 | 18.2 | 0.18 |
| S9 | 11n, MCS7 (65 Mbps), modem sleep | -72 | 19.6 | 68.6 | 113.6 | 226 | 0.27 | 18.0 | 0.24 |
| S10 | 11n, MCS7 (65 Mbps), light sleep | -72 | 5.7 | 68.4 | 113.0 | 227 | 0.27 | 17.7 | 0.24 |

¹ Datasheet value: the weakest signal the ESP can receive at that rate. More negative means longer range.

² Estimated from the current pulses above 100 mA in the burst: their average length and their number. Energy is the total for the burst, including the CPU, divided by that number.

### Rate: S1 to S6

- Idle current does not depend on b, g or n. The receiver draws the same current while listening.
- The transmit current is similar at every full-power rate, 210 to 230 mA at its peak. What changes is how long the transmitter stays on: about 12 ms per packet at 1 Mbps and 0.27 ms at 54 Mbps.
- With 25 packets per second, 1 Mbps averages 115.3 mA while 54 Mbps averages 68.4 mA, barely above idle.
- The fast rates reach 14 to 18 Mbps here, well below the radio rate, so something other than the radio rate limits the speed.

### TX power: S6, S7 and S8

| TX limit | Burst average (mA) | Peak (mA) | Energy per packet (mJ) |
|---|---:|---:|---:|
| 20.5 dBm (S6) | 112.3 | 223 | 0.24 |
| 10 dBm (S7) | 97.0 | 144 | 0.20 |
| 0 dBm (S8) | 86.9 | 118 | 0.18 |

The saving per packet is small because the CPU and receiver draw about 68 mA regardless. Lower peaks still help with a weak supply or battery.

### Sleep: idle current

| State | Average (mA) | Typical³ (mA) | Power (mW) | Compared with idle, no sleep | Connected |
|---|---:|---:|---:|---:|---|
| No sleep (S6) | 67.7 | 67.7 | 225 | – | yes |
| Modem sleep (S9) | 19.6 | 15.3 | 65 | -71% | yes |
| WiFi off (S11) | 15.0 | 15.1 | 50 | -78% | no |
| Light sleep (S10) | 5.7 | 1.5 | 19 | -92% | yes |
| Deep sleep (after the test) | about 0.2 | 0.2 | about 0.6 | over -99% | no |

³ Median: half of the samples are below this value.

- Light sleep spends most of its time near 2 mA. Its average is higher because the ESP keeps waking to listen for the access point.
- The light sleep average varies between runs: an earlier run with the same settings measured 14.5 mA, with a similar typical value (1.7 mA). The cause is unknown; network traffic that wakes the ESP is one possibility.
- Sleep saved nothing in the paced steps. A packet every 40 ms keeps the ESP awake, at 68 to 69 mA. To benefit, send data in groups with long pauses.

## Which mode to use

| Need | Best choice from this test |
|---|---|
| Longest range, little data | 802.11b at 1 Mbps, with as few packets as possible |
| Lowest energy per byte, good signal | 802.11n at MCS7 or 802.11g at 54 Mbps |
| Stay connected, mostly waiting | Light sleep, or modem sleep if the CPU must keep running |
| Weak supply or battery | Fast rate with reduced TX power, if the signal allows it |
| Report rarely, no need to be reachable | Deep sleep, then a quick connection. Without light sleep, connecting took 6 to 8 s at about 69 mA, 1.3 to 1.8 J. |

## Limits of these results

- This is one run in one location. Small differences between the fast full-power stages (S4, S6, S9 and S10) are not meaningful.
- Pulses only approximate packets, and delivery was not checked. Some pulses are retransmissions or other frames.
- S5 uses a fixed rate, which also applies to its retransmissions. In the other stages, retransmissions may use a lower rate.
- Near zero the probe has noise and an offset of its own (readings down to about -5 mA). The deep sleep value is therefore not reliable; the datasheet gives 20 µA for the chip.
- The firmware reads flash in `dout` mode at 20 MHz because the test board restarts at random. Speeds may differ from the default setting. This run had no restarts, but a recording a few minutes earlier had seven, so the problem is not solved. The cause is unknown.
