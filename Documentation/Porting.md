# Writing a port

A port connects the FEPLib core to one hardware/SDK combination. It consists of one `.c`/`.cpp` file, one header, and a context struct. Start by copying [`Source/FEPLib/port/template`](../Source/FEPLib/port/template).

## The port table

```c
typedef struct {
    feplib_status_t (*init)    (void *ctx);                                   /* optional */
    feplib_status_t (*write)   (void *ctx, const uint8_t *data, size_t len);
    feplib_status_t (*read)    (void *ctx, uint8_t *byte, uint32_t timeout_ms);
    feplib_status_t (*sync_set)(void *ctx, uint8_t level);
} feplib_port_t;
```

`ctx` is the `port_ctx` pointer from `feplib_cfg_t`, passed unchanged. Keep all port state in the context struct, never in globals, so that one port can serve several instances (several UARTs or probes).

| Function | Contract |
|----------|----------|
| `init` | Called once by `feplib_init()`. Set up the UART (115200 8N1) and configure SYNC as a push-pull output. Return `FEPLIB_ERR_PARAM` for a bad context and `FEPLIB_ERR_IO` for driver failures. May be `NULL` if the application initializes the peripherals itself. Do not drive SYNC here; the core sets it low right after `init`. |
| `write` | Send all `len` bytes (at most `FEPLIB_CFG_MAX_PAYLOAD_LEN + 3`) and return when they are sent or safely queued. Return `FEPLIB_ERR_IO` on failure. With `FEPLIB_CFG_TX_BUFFER=1` the core calls `write` once per frame, so a DMA/interrupt driver can take the whole frame at once. The buffer is only valid during the call, so copy it if you transmit asynchronously. |
| `read` | Return one received byte within `timeout_ms`, otherwise `FEPLIB_ERR_TIMEOUT`. Only used during START/STOP. If the hardware may have an overrun from stale bytes, clear it here (see the STM32 port). |
| `sync_set` | Drive SYNC to `level` (0/1) as fast as possible; the edge **is** the timestamp. Keep it ISR-safe (no locks, no blocking) so `feplib_ep_mark()` can be called from interrupts. The core remembers the level and decides when to toggle. |

Rules:

* Return only `feplib_status_t` values.
* No dynamic memory, no `printf`, no sleeping in `sync_set`.
* Export the table as `const feplib_port_t feplib_port_<name>` so it lives in flash.
* Headers must compile from C and C++ (`extern "C"` guards).

## The OS table (optional)

```c
typedef struct {
    feplib_status_t (*init)  (void *ctx);   /* optional: create the mutex */
    feplib_status_t (*lock)  (void *ctx);   /* block until owned; FEPLIB_ERR_LOCK on failure */
    void            (*unlock)(void *ctx);
} feplib_os_t;
```

Only needed for an RTOS or OS that FEPLib does not cover yet (ThreadX, embOS, RIOT, NuttX, ...). Copy [`port/freertos`](../Source/FEPLib/port/freertos) as a model. The lock does not have to be recursive: the core never nests it.

## Checklist for a new port in this repository

1. `Source/FEPLib/port/<name>/feplib_port_<name>.{c,h}`: table, context struct, and a usage snippet in the header comment.
2. Add a CMake component in [`Source/FEPLib/CMakeLists.txt`](../Source/FEPLib/CMakeLists.txt) (`feplib_component(port_<name> ...)`).
3. Add a compile check to [`Scripts/check_cross_compile.sh`](../Scripts/check_cross_compile.sh), or a CI job if it needs an SDK.
4. Add an example under `Source/Examples/<Environment>/`.
5. Add a row to the tables in [Integration.md](Integration.md) and in the root README.
6. Test on hardware with a probe: START/STOP handshake, named points, and `feplib_ep_mark()` followed by `feplib_ep_name()`.
