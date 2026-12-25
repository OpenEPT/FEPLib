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

#if defined(CONFIG_FEPLIB_PM_STATE_MARKERS) || defined(__DOXYGEN__)
/**
 * @brief Mark every power state entry and exit as an energy point (CONFIG_FEPLIB_PM_STATE_MARKERS).
 *
 * The SYNC edge is made by a PM notifier at the transition itself; the name, for example
 * "PM suspend-to-idle/3 enter", is sent after the wake-up from the system work queue. Call
 * it after feplib_init(). Marks made before feplib_start() are dropped by the probe.
 *
 * The probe pairs edges and names in order. The system work queue is cooperative by
 * default, so the names go out before any preemptible thread runs after the wake-up; an
 * energy point from a cooperative thread or an ISR right after a wake-up could arrive first
 * and be paired with the wrong edge.
 *
 * @param fep  The instance whose SYNC pin and UART are used.
 */
feplib_status_t feplib_zephyr_pm_markers_enable(feplib_t *fep);

/** @brief Stop marking power states; names still queued are sent before it returns. */
void feplib_zephyr_pm_markers_disable(void);

/** @brief Transitions left unmarked because CONFIG_FEPLIB_PM_STATE_MARKERS_QUEUE was full. */
uint32_t feplib_zephyr_pm_markers_dropped(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_ZEPHYR_H_ */
