# Energy-point protocol

This page describes what FEPLib puts on the wire between the Device Under Test (DUT) and the OpenEPT Energy Profiler Probe (EPP). You only need it if you are writing a port without FEPLib, debugging with a logic analyzer, or changing the probe firmware (`Middlewares/Services/ED/energy_debugger.c` in [OpenEPT-Firmware](https://github.com/OpenEPT/OpenEPT-Firmware)).

## Physical link

| Signal | Direction | Notes |
|--------|-----------|-------|
| UART TX → probe RX | DUT → probe | 115200 baud, 8N1, no flow control |
| UART RX ← probe TX | probe → DUT | Only used for the `OK` reply to START/STOP |
| SYNC | DUT → probe | Push-pull GPIO. The probe triggers on **both** edges |
| GND | — | Common ground |

## Frames

Every message from the DUT is one ASCII frame:

```
<type> ':' <payload> '\r'
```

| Type | Name | Payload | SYNC edge | Probe reply |
|:----:|------|---------|:---------:|-------------|
| `0` | Control | `START` or `STOP` | no | `OK\r` |
| `1` | Energy point | Energy point name | **yes**, sent before the frame | none |
| `2` | Info | Free text, shown in the GUI log | no | none |

Limits imposed by the probe:

* The payload is 1–97 bytes (the probe buffers a frame in 100 bytes). FEPLib rejects longer payloads with `FEPLIB_ERR_PARAM` instead of truncating them.
* `\r` ends a frame, so a payload must not contain it. The probe ignores `\n`.
* `:` is allowed in a payload. The probe only looks for a new `<0..2>:` header while it has no valid header (after noise), to re-synchronize.
* An empty payload (`"1:\r"`) is discarded by the probe. Use a mark plus a name instead (see below).

## Energy points

```
SYNC   ____|‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾|____________
UART        "1:tx_begin\r"                     "1:tx_end\r"
            ^ probe timestamps the sample        ^ next edge, next point
```

1. FEPLib toggles SYNC. The probe stores the ID of the ADC sample taken at that edge in a queue.
2. FEPLib sends the name as a type `1` frame. The probe pairs it with the oldest queued sample ID and forwards both to the GUI.

The timing information is carried by the edge alone, so the UART transfer time does not affect accuracy. Because pairing is first-in-first-out, **every edge must be followed by exactly one name frame**. This is what makes deferred naming possible:

```c
feplib_ep_mark(&fep);                  /* in an ISR: just the edge (one GPIO write) */
...
feplib_ep_name(&fep, "rx_irq", 6);     /* later, from a task: the name */
```

Points marked while the probe is not acquiring are dropped by the probe.

## Link control

`feplib_start()` sends `0:START\r` and waits for `OK\r`. `feplib_stop()` does the same with `0:STOP\r`. FEPLib accepts any reply line that **ends** with `OK`, so a glitch byte on RX at power-up does not break the handshake. When a reply times out, or a line ends that is not `OK`, the request is sent again, up to `FEPLIB_CFG_HANDSHAKE_ATTEMPTS` times (`0` = retry until the probe answers `OK`). The probe only ever answers `OK`, so any other line is noise, for example from a floating RX pin while no probe is connected. FEPLib returns `FEPLIB_ERR_NACK` only if the last attempt still got such a line.

`START` also clears the probe's queue of unnamed sample IDs, so a new session starts cleanly.
