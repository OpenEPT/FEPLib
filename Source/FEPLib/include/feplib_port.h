/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port.h
 * @brief   Port (hardware) and OS abstraction interfaces of FEPLib.
 *
 * FEPLib core never touches hardware or an operating system directly. It talks to:
 *
 *  - a **port** (::feplib_port_t): serial write/read and the SYNC output pin.
 *    Ready-made ports live in Source/FEPLib/port/NAME/ (stm32_hal, arduino,
 *    zephyr, linux, template).
 *
 *  - an optional **OS layer** (::feplib_os_t): a lock that makes the API safe to call
 *    from several threads. Pass NULL on bare-metal. Ready-made OS layers:
 *    port/freertos (FreeRTOS mutex), port/zephyr (k_mutex), port/linux (pthread mutex).
 *
 * Both are tables of function pointers that can live in flash (const). The state each
 * one needs (UART handle, file descriptor, mutex...) is kept in a context object owned
 * by the application and handed to every call as @c ctx.
 *
 * See Documentation/Porting.md for the full contract.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_PORT_H_
#define FEPLIB_PORT_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Status codes returned by FEPLib and by port / OS functions. */
typedef enum
{
    FEPLIB_OK            =  0, /**< Success */
    FEPLIB_ERR_PARAM     = -1, /**< Invalid argument (NULL pointer, bad length, forbidden character) */
    FEPLIB_ERR_STATE     = -2, /**< Library instance not initialized */
    FEPLIB_ERR_IO        = -3, /**< Port reported a transfer / GPIO error */
    FEPLIB_ERR_TIMEOUT   = -4, /**< No (complete) reply from the probe in time */
    FEPLIB_ERR_NACK      = -5, /**< Last reply line was not "OK" (line noise or a corrupted reply) */
    FEPLIB_ERR_LOCK      = -6  /**< OS lock could not be taken */
} feplib_status_t;

/**
 * @brief Hardware port: serial link + SYNC pin.
 *
 * All functions receive the @c ctx pointer given in ::feplib_cfg_t::port_ctx.
 */
typedef struct
{
    /**
     * @brief Optional. Prepare the serial interface and configure SYNC as a low output.
     *        May be NULL when the application has already initialized the peripherals.
     */
    feplib_status_t (*init)(void *ctx);

    /**
     * @brief Required. Transmit @p len bytes; return only when all are queued or sent.
     * @return FEPLIB_OK or FEPLIB_ERR_IO.
     */
    feplib_status_t (*write)(void *ctx, const uint8_t *data, size_t len);

    /**
     * @brief Required. Receive one byte, waiting at most @p timeout_ms milliseconds.
     * @return FEPLIB_OK, FEPLIB_ERR_TIMEOUT or FEPLIB_ERR_IO.
     */
    feplib_status_t (*read)(void *ctx, uint8_t *byte, uint32_t timeout_ms);

    /**
     * @brief Required. Drive the SYNC pin to @p level (0 = low, 1 = high).
     *
     * The probe timestamps an energy point on every SYNC edge, so this must be fast and,
     * if feplib_ep_mark() is used from interrupts, ISR-safe.
     */
    feplib_status_t (*sync_set)(void *ctx, uint8_t level);
} feplib_port_t;

/**
 * @brief Optional OS layer making FEPLib thread-safe.
 *
 * All functions receive the @c ctx pointer given in ::feplib_cfg_t::os_ctx.
 */
typedef struct
{
    /** @brief Optional. Create the lock (called once from feplib_init()). May be NULL. */
    feplib_status_t (*init)(void *ctx);
    /** @brief Required. Take the lock, blocking. @return FEPLIB_OK or FEPLIB_ERR_LOCK. */
    feplib_status_t (*lock)(void *ctx);
    /** @brief Required. Release the lock. */
    void (*unlock)(void *ctx);
} feplib_os_t;

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_H_ */
