/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_os_freertos.h
 * @brief   FEPLib OS layer for FreeRTOS: serializes API calls from several tasks with a mutex.
 *
 * Pair it with any hardware port (stm32_hal, arduino on ESP32, your own...):
 *
 * @code
 *   static feplib_freertos_t   fep_os;
 *   static const feplib_cfg_t  fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw,
 *                                          &feplib_os_freertos,   &fep_os };
 * @endcode
 *
 * The mutex is created by feplib_init() (statically when configSUPPORT_STATIC_ALLOCATION
 * is 1). feplib_init() may be called before vTaskStartScheduler().
 * The library's blocking calls must be made from tasks, not ISRs; only feplib_ep_mark()
 * may be used from an ISR (it takes no lock).
 *
 * Requires INCLUDE_xTaskGetSchedulerState = 1 (or configUSE_TIMERS = 1) and
 * configUSE_MUTEXES = 1 in FreeRTOSConfig.h.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_OS_FREERTOS_H_
#define FEPLIB_OS_FREERTOS_H_

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief FreeRTOS OS context. Zero-initialize; filled in by feplib_init(). */
typedef struct
{
    SemaphoreHandle_t mutex;
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    StaticSemaphore_t mutex_buffer;
#endif
} feplib_freertos_t;

extern const feplib_os_t feplib_os_freertos;

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_OS_FREERTOS_H_ */
