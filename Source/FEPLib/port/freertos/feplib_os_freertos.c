/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_os_freertos.c
 * @brief   FEPLib OS layer for FreeRTOS.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include "feplib_os_freertos.h"

static feplib_status_t prv_init(void *ctx)
{
    feplib_freertos_t *os = (feplib_freertos_t *)ctx;
    if (os == NULL)
    {
        return FEPLIB_ERR_PARAM;
    }
    if (os->mutex == NULL)
    {
#if (configSUPPORT_STATIC_ALLOCATION == 1)
        os->mutex = xSemaphoreCreateMutexStatic(&os->mutex_buffer);
#else
        os->mutex = xSemaphoreCreateMutex();
#endif
    }
    return (os->mutex != NULL) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static feplib_status_t prv_lock(void *ctx)
{
    feplib_freertos_t *os = (feplib_freertos_t *)ctx;

    /* Before the scheduler runs there is only one context: no locking needed. */
    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
    {
        return FEPLIB_OK;
    }
    return (xSemaphoreTake(os->mutex, portMAX_DELAY) == pdTRUE) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static void prv_unlock(void *ctx)
{
    feplib_freertos_t *os = (feplib_freertos_t *)ctx;
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        (void)xSemaphoreGive(os->mutex);
    }
}

const feplib_os_t feplib_os_freertos = { prv_init, prv_lock, prv_unlock };
