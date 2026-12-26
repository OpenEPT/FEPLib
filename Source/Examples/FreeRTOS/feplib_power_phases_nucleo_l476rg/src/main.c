/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib power phases on FreeRTOS (NUCLEO-L476RG): on-chip workloads with distinct
 *          current draw, each framed by "<name> Start" / "<name> End" energy points. Same
 *          cycles, phases and lengths as the Zephyr example feplib_power_phases.
 *
 * Needs nothing but the board and the probe (measuring across JP6 on the NUCLEO-L476RG).
 *
 *   Program Start
 *     Cycle 1 Start
 *       Deep sleep STOP2        deep sleep, woken by LPTIM1: the lowest current of the cycle
 *       Sleep mode WFI          vTaskDelay(): the idle task sleeps with WFI, clocks keep running
 *       LED LD2 on              as "Sleep mode WFI", with LD2 on, off and on again
 *       CPU integer loop        integer loop on the CPU
 *       CPU FPU loop            floating-point loop on the CPU
 *       Flash erase and write   erase and program pages at the end of flash bank 2
 *       CPU bursts 10x5ms       short busy spikes between sleeps
 *     Cycle 1 End
 *     Cycle 2 Start ...
 *   Program End
 *
 * After "Program End" the board stays in STOP2 until it is reset.
 *
 * The GUI pairs a marker ending in "Start" with the next marker of the same name ending in
 * "End", and nests the segments (Program > Cycle > phase). Each marker takes about 2 ms of
 * UART traffic, which shows as a small bump at every phase boundary.
 */

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "power_board.h"
#include "feplib.h"
#include "feplib_os_freertos.h"
#include "feplib_port_stm32_hal.h"

/* Same defaults as the Zephyr example's Kconfig; override with -DAPP_CYCLES=... */
#ifndef APP_CYCLES
#define APP_CYCLES 10
#endif
#ifndef APP_PHASE_MS
#define APP_PHASE_MS 500u
#endif
#ifndef APP_FLASH_PAGES
#define APP_FLASH_PAGES 2u
#endif

#define APP_STACK_WORDS 512u
#define APP_PRIORITY    (tskIDLE_PRIORITY + 1u)

static const feplib_stm32_hal_t fep_hw  = { &board_probe_uart, BOARD_SYNC_PORT, BOARD_SYNC_PIN,
                                            100u };
static feplib_freertos_t        fep_os;
static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw,
                                            &feplib_os_freertos, &fep_os };
static feplib_t                 fep;

/* Kept global and volatile so the compiler cannot drop the loops that update them. */
static volatile uint32_t int_sink;
static volatile float    fpu_sink;

/* ---------------------------------------------------------------------------------------- */
/* Markers                                                                                   */
/* ---------------------------------------------------------------------------------------- */

/* Append @p s to @p buf at @p pos, keeping room for the terminator. */
static size_t append(char *buf, size_t size, size_t pos, const char *s)
{
    while ((*s != '\0') && ((pos + 1u) < size))
    {
        buf[pos++] = *s++;
    }
    buf[pos] = '\0';
    return pos;
}

/* "<prefix><n>" without pulling printf into the image. */
static void name_with_number(char *buf, size_t size, const char *prefix, uint32_t n)
{
    char   digits[11];
    size_t nd = 0u;

    do
    {
        digits[nd++] = (char)('0' + (n % 10u));
        n /= 10u;
    } while ((n != 0u) && (nd < (sizeof(digits) - 1u)));

    size_t pos = append(buf, size, 0u, prefix);
    while ((nd > 0u) && ((pos + 1u) < size))
    {
        buf[pos++] = digits[--nd];
    }
    buf[pos] = '\0';
}

/* Send "<name> Start" or "<name> End". */
static void mark(const char *name, const char *edge)
{
    char   ep[48];
    size_t pos;

    pos = append(ep, sizeof(ep), 0u, name);
    pos = append(ep, sizeof(ep), pos, " ");
    (void)append(ep, sizeof(ep), pos, edge);
    (void)feplib_ep(&fep, ep);
}

/* ---------------------------------------------------------------------------------------- */
/* CPU workloads                                                                             */
/* ---------------------------------------------------------------------------------------- */

/* Integer work (xorshift) until ms have passed. */
static void cpu_int(uint32_t ms)
{
    const TickType_t start = xTaskGetTickCount();
    uint32_t         x     = 2463534242u;

    while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(ms))
    {
        for (int i = 0; i < 256; i++)
        {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
        }
    }
    int_sink = x;
}

/* Floating-point work (multiply-add and divide) until ms have passed. */
static void cpu_fpu(uint32_t ms)
{
    const TickType_t start = xTaskGetTickCount();
    float            a = 1.0001f, b = 0.9999f, acc = 0.0f;

    while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(ms))
    {
        for (int i = 0; i < 256; i++)
        {
            acc = (acc * a) + b;
            a   = (a / 1.000001f) + 1.0e-7f;
            b   = b * 0.999999f + 1.0e-7f;
        }
    }
    fpu_sink = acc;
}

/* ---------------------------------------------------------------------------------------- */
/* Phases                                                                                    */
/* ---------------------------------------------------------------------------------------- */

static void phase_stop2(void)
{
    static const char name[] = "Deep sleep STOP2";

    mark(name, "Start");
    board_stop2_ms(APP_PHASE_MS);
    mark(name, "End");
}

static void phase_sleep(void)
{
    static const char name[] = "Sleep mode WFI";

    mark(name, "Start");
    vTaskDelay(pdMS_TO_TICKS(APP_PHASE_MS));
    mark(name, "End");
}

static void phase_led(void)
{
    static const char name[] = "LED LD2 on";

    mark(name, "Start");
    board_led(1);
    vTaskDelay(pdMS_TO_TICKS(APP_PHASE_MS));
    board_led(0);
    vTaskDelay(pdMS_TO_TICKS(APP_PHASE_MS));
    board_led(1);
    vTaskDelay(pdMS_TO_TICKS(APP_PHASE_MS));
    board_led(0);
    mark(name, "End");
}

static void phase_busy(void)
{
    static const char name[] = "CPU integer loop";

    mark(name, "Start");
    cpu_int(APP_PHASE_MS);
    mark(name, "End");
}

static void phase_fpu(void)
{
    static const char name[] = "CPU FPU loop";

    mark(name, "Start");
    cpu_fpu(APP_PHASE_MS);
    mark(name, "End");
}

static void phase_flash(void)
{
    static const char name[] = "Flash erase and write";
    char              msg[32];
    int               rc;

    mark(name, "Start");
    rc = board_flash_work(APP_FLASH_PAGES);
    mark(name, "End");

    if (rc != 0)
    {
        name_with_number(msg, sizeof(msg), "flash error ", (uint32_t)rc);
        (void)feplib_info(&fep, msg);
    }
}

static void phase_burst(void)
{
    static const char name[] = "CPU bursts 10x5ms";

    mark(name, "Start");
    for (int i = 0; i < 10; i++)
    {
        cpu_int(5u);
        vTaskDelay(pdMS_TO_TICKS(APP_PHASE_MS / 10u - 5u));
    }
    mark(name, "End");
}

static void app_task(void *arg)
{
    feplib_status_t st;
    char            cycle[16];

    (void)arg;

    st = feplib_start(&fep);
    if (st != FEPLIB_OK)
    {
        board_log("feplib_start: ");
        board_log(feplib_strerror(st));
        board_log("\r\n");
        vTaskSuspend(NULL);
    }
    (void)feplib_info(&fep, "power phases started");
    board_log("FEPLib link up\r\n");

    mark("Program", "Start");
    for (uint32_t n = 1u; n <= (uint32_t)APP_CYCLES; n++)
    {
        name_with_number(cycle, sizeof(cycle), "Cycle ", n);
        mark(cycle, "Start");

        phase_stop2();
        phase_sleep();
        phase_led();
        phase_busy();
        phase_fpu();
        phase_flash();
        phase_burst();

        mark(cycle, "End");
    }
    mark("Program", "End");
    board_log("Program End: STOP2 until reset\r\n");

    /* Done: deep sleep until reset. */
    board_stop2_forever();
}

int main(void)
{
    static StaticTask_t app_tcb;
    static StackType_t  app_stack[APP_STACK_WORDS];
    feplib_status_t     st;

    board_init();
    board_log("\r\nFEPLib power phases, FreeRTOS (NUCLEO-L476RG)\r\n");

    /* Allowed before the scheduler starts: the OS layer creates its mutex here. */
    st = feplib_init(&fep, &fep_cfg);
    if (st != FEPLIB_OK)
    {
        board_log("feplib_init: ");
        board_log(feplib_strerror(st));
        board_log("\r\n");
        board_fatal();
    }

    (void)xTaskCreateStatic(app_task, "app", APP_STACK_WORDS, NULL, APP_PRIORITY, app_stack,
                            &app_tcb);

    vTaskStartScheduler();
    board_fatal(); /* not reached */
    return 0;
}
