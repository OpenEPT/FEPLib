/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib.h
 * @brief   OpenEPT Firmware Energy Profiling Library (FEPLib) - public API.
 *
 * FEPLib runs on the Device Under Test (DUT) and lets its firmware mark *energy points*
 * on an OpenEPT Energy Profiler Probe. Each energy point is a SYNC pin edge (sampled by
 * the probe together with the current/voltage stream) followed by a name sent over a
 * serial link, so energy consumption can be attributed to sections of firmware.
 *
 * The core is plain C99: no dynamic memory, no stdio, no OS calls. Hardware and OS
 * access go through the port / OS tables declared in feplib_port.h, which makes the
 * same library usable on bare-metal, FreeRTOS, Zephyr, Linux and Arduino.
 *
 * Typical use:
 * @code
 *   static feplib_t fep;
 *   static const feplib_cfg_t cfg = { &my_port, &my_port_ctx, NULL, NULL };
 *
 *   feplib_init(&fep, &cfg);
 *   feplib_start(&fep);            // handshake with the probe
 *   feplib_ep(&fep, "tx_begin");   // energy point
 *   radio_send();
 *   feplib_ep(&fep, "tx_end");
 * @endcode
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_H_
#define FEPLIB_H_

#include <stddef.h>
#include <stdint.h>
#include "feplib_config.h"
#include "feplib_port.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FEPLIB_VERSION_MAJOR    2
#define FEPLIB_VERSION_MINOR    0
#define FEPLIB_VERSION_PATCH    0
#define FEPLIB_VERSION_STRING   "2.0.0"

/** @brief Static configuration of one FEPLib instance. Can be const / live in flash. */
typedef struct
{
    const feplib_port_t *port;     /**< Hardware port (required) */
    void                *port_ctx; /**< Context handed to every port call */
    const feplib_os_t   *os;       /**< OS lock layer, or NULL for bare-metal / single-threaded use */
    void                *os_ctx;   /**< Context handed to every OS call */
} feplib_cfg_t;

/**
 * @brief FEPLib instance. Allocate it statically; treat the members as private.
 */
typedef struct
{
    const feplib_cfg_t *cfg;
    volatile uint8_t    sync_level;
    uint8_t             initialized;
#if FEPLIB_CFG_TX_BUFFER
    uint8_t             tx[FEPLIB_CFG_MAX_PAYLOAD_LEN + 3u];
#endif
} feplib_t;

/**
 * @brief Initialize an instance: run the port and OS init hooks and drive SYNC low.
 *
 * @param fep  Instance to initialize.
 * @param cfg  Configuration; must stay valid for the lifetime of @p fep.
 * @return FEPLIB_OK, FEPLIB_ERR_PARAM, or the error returned by a port/OS init hook.
 */
feplib_status_t feplib_init(feplib_t *fep, const feplib_cfg_t *cfg);

/**
 * @brief Open the energy-point link: send START and wait for the probe's "OK".
 *
 * Retries on a timeout or on a reply line other than "OK" (line noise), up to
 * FEPLIB_CFG_HANDSHAKE_ATTEMPTS sends (0 = until the probe answers "OK").
 *
 * @return FEPLIB_OK, FEPLIB_ERR_TIMEOUT or FEPLIB_ERR_NACK (from the last attempt),
 *         FEPLIB_ERR_IO, FEPLIB_ERR_STATE, FEPLIB_ERR_LOCK.
 */
feplib_status_t feplib_start(feplib_t *fep);

/**
 * @brief Close the energy-point link: send STOP and wait for the probe's "OK".
 * @return Same as feplib_start().
 */
feplib_status_t feplib_stop(feplib_t *fep);

/**
 * @brief Set a named energy point: toggle SYNC, then send @p name.
 *
 * @param fep  Initialized instance.
 * @param name NUL-terminated name, 1..FEPLIB_CFG_MAX_PAYLOAD_LEN characters, no carriage return.
 * @return FEPLIB_OK, FEPLIB_ERR_PARAM, FEPLIB_ERR_IO, FEPLIB_ERR_STATE, FEPLIB_ERR_LOCK.
 */
feplib_status_t feplib_ep(feplib_t *fep, const char *name);

/** @brief Same as feplib_ep() with an explicit length (name need not be NUL-terminated). */
feplib_status_t feplib_ep_n(feplib_t *fep, const char *name, size_t len);

/**
 * @brief Mark an energy point without a name: toggle SYNC only.
 *
 * The cheapest way to mark a point (one GPIO write): use it in time-critical code or
 * interrupts, and send the name later with feplib_ep_name(). The probe pairs marks and
 * names in order, so every mark must be followed by exactly one feplib_ep_name().
 *
 * Takes no lock. Safe from an ISR if the port's sync_set() is, provided no other context
 * calls feplib_ep() / feplib_ep_mark() on the same instance at the same time.
 */
feplib_status_t feplib_ep_mark(feplib_t *fep);

/** @brief Send the name for the oldest energy point marked with feplib_ep_mark(). */
feplib_status_t feplib_ep_name(feplib_t *fep, const char *name, size_t len);

/**
 * @brief Send an informational text message to the probe (shown in the OpenEPT GUI log).
 * @param fep Initialized instance.
 * @param msg NUL-terminated message, 1..FEPLIB_CFG_MAX_PAYLOAD_LEN characters, no carriage return.
 */
feplib_status_t feplib_info(feplib_t *fep, const char *msg);

/** @brief Human-readable name of a status code (never NULL). */
const char *feplib_strerror(feplib_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_H_ */
