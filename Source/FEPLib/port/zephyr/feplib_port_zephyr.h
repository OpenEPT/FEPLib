/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_zephyr.h
 * @brief   FEPLib port and OS layer for Zephyr RTOS.
 *
 * Port:     any UART driver (polling API) + a GPIO from devicetree for SYNC.
 * OS layer: k_mutex, so FEPLib can be used from several threads.
 *
 * The UART and SYNC pin are normally described on the zephyr,user node:
 *
 * @code{.dts}
 *   / {
 *       zephyr,user {
 *           feplib-uart = <&usart2>;
 *           feplib-sync-gpios = <&gpioa 5 GPIO_ACTIVE_HIGH>;
 *       };
 *   };
 * @endcode
 *
 * @code
 *   static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
 *   static feplib_zephyr_os_t    fep_os;
 *   static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
 *                                            &feplib_os_zephyr,   &fep_os };
 * @endcode
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_PORT_ZEPHYR_H_
#define FEPLIB_PORT_ZEPHYR_H_

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Zephyr port context. */
typedef struct
{
    const struct device *uart; /**< UART connected to the probe (115200 8N1 in devicetree) */
    struct gpio_dt_spec  sync; /**< SYNC output pin */
} feplib_zephyr_t;

/** @brief Build a ::feplib_zephyr_t from the feplib-uart / feplib-sync-gpios properties of @p node_id. */
#define FEPLIB_ZEPHYR_DT_SPEC(node_id)                                  \
    {                                                                   \
        .uart = DEVICE_DT_GET(DT_PHANDLE(node_id, feplib_uart)),        \
        .sync = GPIO_DT_SPEC_GET(node_id, feplib_sync_gpios),           \
    }

/** @brief Zephyr OS context (mutex). Zero-initialize; set up by feplib_init(). */
typedef struct
{
    struct k_mutex mutex;
} feplib_zephyr_os_t;

extern const feplib_port_t feplib_port_zephyr;
extern const feplib_os_t   feplib_os_zephyr;

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_ZEPHYR_H_ */
