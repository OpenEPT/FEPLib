/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib example for FreeRTOS on the NUCLEO-L476RG: energy points from two tasks.
 *
 * The STM32 HAL port sends the frames; the FreeRTOS OS layer keeps the two tasks' frames
 * apart. Pins are listed in board.h.
 */

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "board.h"
#include "feplib.h"
#include "feplib_os_freertos.h"
#include "feplib_port_stm32_hal.h"

#define APP_STACK_WORDS    512u
#define SENSOR_STACK_WORDS 256u
#define APP_PRIORITY       (tskIDLE_PRIORITY + 2u)
#define SENSOR_PRIORITY    (tskIDLE_PRIORITY + 1u)

static const feplib_stm32_hal_t fep_hw  = { &board_probe_uart, BOARD_SYNC_PORT, BOARD_SYNC_PIN,
                                            100u };
static feplib_freertos_t        fep_os;
static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw,
                                            &feplib_os_freertos, &fep_os };
static feplib_t                 fep;

static TaskHandle_t sensor_handle;

/* "<prefix><n>" without pulling printf into the image. */
static void name_with_number(char *buf, size_t size, const char *prefix, uint32_t n)
{
    char   digits[10];
    size_t nd  = 0u;
    size_t pos = 0u;

    while ((prefix[pos] != '\0') && ((pos + 1u) < size))
    {
        buf[pos] = prefix[pos];
        pos++;
    }
    do
    {
        digits[nd++] = (char)('0' + (n % 10u));
        n /= 10u;
    } while ((n != 0u) && (nd < sizeof(digits)));
    while ((nd > 0u) && ((pos + 1u) < size))
    {
        buf[pos++] = digits[--nd];
    }
    buf[pos] = '\0';
}

/* Second task: periodic "sensor" work. Its points interleave safely with the app task's. */
static void sensor_task(void *arg)
{
    char     name[24];
    uint32_t i;

    (void)arg;

    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (i = 0u;; i++)
    {
        name_with_number(name, sizeof(name), "sensor_", i);
        (void)feplib_ep(&fep, name);
        board_busy_wait_ms(2u); /* pretend to sample a sensor for 2 ms */
        (void)feplib_ep(&fep, "sensor_done");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void app_task(void *arg)
{
    feplib_status_t st;

    (void)arg;

    st = feplib_start(&fep);
    if (st != FEPLIB_OK)
    {
        board_log("feplib_start: ");
        board_log(feplib_strerror(st));
        board_log("\r\n");
        vTaskSuspend(NULL);
    }
    (void)feplib_info(&fep, "FreeRTOS example started");
    board_log("FEPLib link up\r\n");
    xTaskNotifyGive(sensor_handle);

    for (;;)
    {
        (void)feplib_ep(&fep, "idle_start");
        vTaskDelay(pdMS_TO_TICKS(200));
        (void)feplib_ep(&fep, "idle_end");

        (void)feplib_ep(&fep, "busy_start");
        board_busy_wait_ms(50u);
        (void)feplib_ep(&fep, "busy_end");
    }
}

int main(void)
{
    static StaticTask_t app_tcb;
    static StackType_t  app_stack[APP_STACK_WORDS];
    static StaticTask_t sensor_tcb;
    static StackType_t  sensor_stack[SENSOR_STACK_WORDS];
    feplib_status_t     st;

    board_init();
    board_log("\r\nFEPLib FreeRTOS example (NUCLEO-L476RG)\r\n");

    /* Allowed before the scheduler starts: the OS layer creates its mutex here. */
    st = feplib_init(&fep, &fep_cfg);
    if (st != FEPLIB_OK)
    {
        board_log("feplib_init: ");
        board_log(feplib_strerror(st));
        board_log("\r\n");
        board_fatal();
    }

    sensor_handle = xTaskCreateStatic(sensor_task, "sensor", SENSOR_STACK_WORDS, NULL,
                                      SENSOR_PRIORITY, sensor_stack, &sensor_tcb);
    (void)xTaskCreateStatic(app_task, "app", APP_STACK_WORDS, NULL, APP_PRIORITY, app_stack,
                            &app_tcb);

    vTaskStartScheduler();
    board_fatal(); /* not reached */
    return 0;
}
