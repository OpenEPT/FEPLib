/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_zephyr.c
 * @brief   FEPLib port and OS layer for Zephyr RTOS.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include <zephyr/drivers/uart.h>
#include "feplib_port_zephyr.h"

#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
#include <zephyr/pm/device_runtime.h>
#endif

/** Delay between UART polls while waiting for the probe's reply (well below one byte time). */
#define FEPLIB_ZEPHYR_POLL_US  10u

/* ---------------------------------------------------------------------------------------- */
/* UART device runtime PM (CONFIG_FEPLIB_PM_DEVICE_RUNTIME)                                  */
/* ---------------------------------------------------------------------------------------- */

/* Resume the UART before using it. A UART without runtime PM returns 0 right away. */
static int prv_uart_get(const feplib_zephyr_t *hw)
{
#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
    return pm_device_runtime_get(hw->uart);
#else
    ARG_UNUSED(hw);
    return 0;
#endif
}

/* Let the UART suspend once it has been idle for CONFIG_FEPLIB_PM_UART_SUSPEND_DELAY_MS. The
 * delay keeps it active between a request and the probe's reply: a suspended UART would
 * lose the reply's bytes. */
static void prv_uart_put(const feplib_zephyr_t *hw)
{
#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
    (void)pm_device_runtime_put_async(hw->uart, K_MSEC(CONFIG_FEPLIB_PM_UART_SUSPEND_DELAY_MS));
#else
    ARG_UNUSED(hw);
#endif
}

/* ---------------------------------------------------------------------------------------- */
/* Port                                                                                      */
/* ---------------------------------------------------------------------------------------- */

static feplib_status_t prv_init(void *ctx)
{
    const feplib_zephyr_t *hw = (const feplib_zephyr_t *)ctx;

    if ((hw == NULL) || !device_is_ready(hw->uart) || !gpio_is_ready_dt(&hw->sync))
    {
        return FEPLIB_ERR_PARAM;
    }
    return (gpio_pin_configure_dt(&hw->sync, GPIO_OUTPUT_INACTIVE) == 0) ? FEPLIB_OK : FEPLIB_ERR_IO;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    const feplib_zephyr_t *hw = (const feplib_zephyr_t *)ctx;
    size_t                 i;

    if (prv_uart_get(hw) < 0)
    {
        return FEPLIB_ERR_IO;
    }
    for (i = 0; i < len; i++)
    {
        uart_poll_out(hw->uart, data[i]);
    }
    prv_uart_put(hw);
    return FEPLIB_OK;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    const feplib_zephyr_t *hw       = (const feplib_zephyr_t *)ctx;
    const int64_t          deadline = k_uptime_get() + (int64_t)timeout_ms;
    feplib_status_t        st       = FEPLIB_ERR_TIMEOUT;
    unsigned char          c;

    /* Poll without sleeping: a sleep of even one tick could drop bytes on UARTs without a
     * FIFO (115200 baud = one byte every ~87 us). Only START/STOP wait here, so this is rare.
     * Between polls, k_yield() lets other threads of the same priority run and a short
     * k_busy_wait() lets time pass. The busy wait matters on native_sim, where simulated
     * time does not advance while code only yields. */
    if (prv_uart_get(hw) < 0)
    {
        return FEPLIB_ERR_IO;
    }
    do
    {
        int rc = uart_poll_in(hw->uart, &c);
        if (rc == 0)
        {
            *byte = (uint8_t)c;
            st    = FEPLIB_OK;
            break;
        }
        if (rc != -1)
        {
            st = FEPLIB_ERR_IO;
            break;
        }
        k_yield();
        k_busy_wait(FEPLIB_ZEPHYR_POLL_US);
    } while (k_uptime_get() < deadline);

    prv_uart_put(hw);
    return st;
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    const feplib_zephyr_t *hw = (const feplib_zephyr_t *)ctx;
    return (gpio_pin_set_dt(&hw->sync, (level != 0u) ? 1 : 0) == 0) ? FEPLIB_OK : FEPLIB_ERR_IO;
}

const feplib_port_t feplib_port_zephyr = { prv_init, prv_write, prv_read, prv_sync_set };

/* ---------------------------------------------------------------------------------------- */
/* OS layer                                                                                  */
/* ---------------------------------------------------------------------------------------- */

static feplib_status_t prv_os_init(void *ctx)
{
    feplib_zephyr_os_t *os = (feplib_zephyr_os_t *)ctx;
    if (os == NULL)
    {
        return FEPLIB_ERR_PARAM;
    }
    return (k_mutex_init(&os->mutex) == 0) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static feplib_status_t prv_os_lock(void *ctx)
{
    feplib_zephyr_os_t *os = (feplib_zephyr_os_t *)ctx;
    return (k_mutex_lock(&os->mutex, K_FOREVER) == 0) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static void prv_os_unlock(void *ctx)
{
    feplib_zephyr_os_t *os = (feplib_zephyr_os_t *)ctx;
    (void)k_mutex_unlock(&os->mutex);
}

const feplib_os_t feplib_os_zephyr = { prv_os_init, prv_os_lock, prv_os_unlock };
