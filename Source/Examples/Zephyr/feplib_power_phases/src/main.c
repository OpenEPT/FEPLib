/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib power phases: on-chip workloads with distinct current draw, each framed
 *          by "<name> Start" / "<name> End" energy points, so the probe's current graph and
 *          the GUI's consumption analysis can be read phase by phase.
 *
 * Needs nothing but the board and the probe (measuring across JP6 on the NUCLEO-L476RG).
 *
 *   Program Start
 *     Cycle 1 Start
 *       Deep sleep STOP2        deep sleep: the lowest current of the cycle
 *       Sleep mode WFI          k_msleep(): the CPU waits for an interrupt, clocks keep running
 *       LED LD2 on              as "Sleep mode WFI", with the green LED LD2 on, off and on again
 *       CPU integer loop        integer loop on the CPU
 *       CPU FPU loop            floating-point loop on the CPU
 *       Flash erase and write   erase and program pages of the flash storage partition
 *       CPU bursts 10x5ms       short busy spikes between sleeps
 *     Cycle 1 End
 *     Cycle 2 Start ...
 *   Program End
 *
 * After "Program End" the board stays in deep sleep until it is reset.
 *
 * The GUI pairs a marker ending in "Start" with the next marker of the same name ending in
 * "End", and nests the segments (Program > Cycle > phase). Each marker takes about 2 ms of
 * UART traffic, which shows as a small bump at every phase boundary.
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/pm/device.h>
#include <zephyr/pm/policy.h>
#include <zephyr/storage/flash_map.h>
#include <stm32_ll_system.h>

#include "feplib.h"
#include "feplib_port_zephyr.h"

#define PHASE_MS CONFIG_APP_PHASE_MS

/* Zephyr renamed FIXED_PARTITION_ID() to PARTITION_ID(); accept both. */
#ifdef PARTITION_ID
#define STORAGE_ID PARTITION_ID(storage_partition)
#else
#define STORAGE_ID FIXED_PARTITION_ID(storage_partition)
#endif

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr, &fep_os };
static feplib_t              fep;

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

/* Kept global and volatile so the compiler cannot drop the loops that update them. */
static volatile uint32_t int_sink;
static volatile float    fpu_sink;

/* ---------------------------------------------------------------------------------------- */
/* Markers                                                                                   */
/* ---------------------------------------------------------------------------------------- */

/* Send "<name> Start" or "<name> End". */
static void mark(const char *name, const char *edge)
{
    char ep[48];

    snprintf(ep, sizeof(ep), "%s %s", name, edge);
    feplib_ep(&fep, ep);
}

/* ---------------------------------------------------------------------------------------- */
/* Deep sleep                                                                                */
/* ---------------------------------------------------------------------------------------- */

/* The STOP modes stop the UART clocks, so they are locked out except in the deep sleep
 * phase: FEPLib's UART must be awake to send energy points (and to hear the probe). */
static void deep_sleep_allow(bool allow)
{
    if (allow)
    {
        pm_policy_state_lock_put(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
    }
    else
    {
        pm_policy_state_lock_get(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
    }
}

/* ---------------------------------------------------------------------------------------- */
/* CPU workloads                                                                             */
/* ---------------------------------------------------------------------------------------- */

/* Integer work (xorshift) until ms have passed. */
static void cpu_int(uint32_t ms)
{
    const int64_t end = k_uptime_get() + ms;
    uint32_t      x   = 2463534242u;

    while (k_uptime_get() < end)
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
    const int64_t end = k_uptime_get() + ms;
    float         a = 1.0001f, b = 0.9999f, acc = 0.0f;

    while (k_uptime_get() < end)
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
/* Flash                                                                                     */
/* ---------------------------------------------------------------------------------------- */

/* Programmed as all zeros, so every bit of the page is written. */
static uint8_t  page_buf[2048] __aligned(8);
static uint32_t flash_next_page;

/* Erase and program CONFIG_APP_FLASH_PAGES pages of the storage partition, moving on to
 * the next pages each time so the erases are spread over the whole partition. */
static int flash_work(void)
{
    const struct flash_area *fa;
    struct flash_pages_info  info;
    int                      rc;

    rc = flash_area_open(STORAGE_ID, &fa);
    if (rc != 0)
    {
        return rc;
    }

    rc = flash_get_page_info_by_offs(flash_area_get_device(fa), fa->fa_off, &info);
    if ((rc == 0) && (info.size > sizeof(page_buf)))
    {
        rc = -ENOMEM;
    }

    const uint32_t pages = (rc == 0) ? (uint32_t)(fa->fa_size / info.size) : 0u;

    for (int i = 0; (rc == 0) && (i < CONFIG_APP_FLASH_PAGES); i++)
    {
        const off_t off = (off_t)(flash_next_page * info.size);

        flash_next_page = (flash_next_page + 1u) % pages;
        rc = flash_area_erase(fa, off, info.size);
        if (rc == 0)
        {
            rc = flash_area_write(fa, off, page_buf, info.size);
        }
    }

    flash_area_close(fa);
    return rc;
}

/* ---------------------------------------------------------------------------------------- */
/* Phases                                                                                    */
/* ---------------------------------------------------------------------------------------- */

static void phase_stop2(void)
{
    static const char name[] = "Deep sleep STOP2";

    mark(name, "Start");
    deep_sleep_allow(true);
    k_msleep(PHASE_MS);
    deep_sleep_allow(false);
    mark(name, "End");
}

static void phase_sleep(void)
{
    static const char name[] = "Sleep mode WFI";

    mark(name, "Start");
    k_msleep(PHASE_MS);
    mark(name, "End");
}

static void phase_led(void)
{
    static const char name[] = "LED LD2 on";

    mark(name, "Start");
    gpio_pin_set_dt(&led, 1);
    k_msleep(PHASE_MS);
    gpio_pin_set_dt(&led, 0);
    k_msleep(PHASE_MS);
    gpio_pin_set_dt(&led, 1);
    k_msleep(PHASE_MS);
    gpio_pin_set_dt(&led, 0);
    mark(name, "End");
}

static void phase_busy(void)
{
    static const char name[] = "CPU integer loop";

    mark(name, "Start");
    cpu_int(PHASE_MS);
    mark(name, "End");
}

static void phase_fpu(void)
{
    static const char name[] = "CPU FPU loop";

    mark(name, "Start");
    cpu_fpu(PHASE_MS);
    mark(name, "End");
}

static void phase_flash(void)
{
    static const char name[] = "Flash erase and write";
    char              msg[40];
    int               rc;

    mark(name, "Start");
    rc = flash_work();
    mark(name, "End");

    if (rc != 0)
    {
        snprintf(msg, sizeof(msg), "flash error %d", rc);
        feplib_info(&fep, msg);
    }
}

static void phase_burst(void)
{
    static const char name[] = "CPU bursts 10x5ms";

    mark(name, "Start");
    for (int i = 0; i < 10; i++)
    {
        cpu_int(5);
        k_msleep(PHASE_MS / 10 - 5);
    }
    mark(name, "End");
}

int main(void)
{
    feplib_status_t st;
    char            cycle[16];

    deep_sleep_allow(false);

#if !defined(CONFIG_STM32_ENABLE_DEBUG_SLEEP_STOP)
    /* A debugger (STM32CubeProgrammer, OpenOCD) may have left debug in low-power modes on,
     * and only a power-on reset clears it. It keeps clocks running in STOP2. */
    LL_DBGMCU_DisableDBGSleepMode();
    LL_DBGMCU_DisableDBGStopMode();
    LL_DBGMCU_DisableDBGStandbyMode();
#endif

    if (!gpio_is_ready_dt(&led) || (gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) != 0))
    {
        printk("LED not ready\n");
        return 0;
    }

    st = feplib_init(&fep, &fep_cfg);
    if (st != FEPLIB_OK)
    {
        printk("feplib_init: %s\n", feplib_strerror(st));
        return 0;
    }

    st = feplib_start(&fep);
    if (st != FEPLIB_OK)
    {
        printk("feplib_start: %s\n", feplib_strerror(st));
        return 0;
    }
    feplib_info(&fep, "power phases started");

#if defined(CONFIG_FEPLIB_PM_STATE_MARKERS)
    /* pm.conf: an energy point at every power state entry and exit as well. */
    (void)feplib_zephyr_pm_markers_enable(&fep);
#endif

    mark("Program", "Start");
    for (int n = 1; n <= CONFIG_APP_CYCLES; n++)
    {
        snprintf(cycle, sizeof(cycle), "Cycle %d", n);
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

#if defined(CONFIG_FEPLIB_PM_STATE_MARKERS)
    /* The final sleep has no wake-up to send its name: stop marking first. */
    feplib_zephyr_pm_markers_disable();
    printk("PM markers: %u transitions not marked (queue full)\n",
           feplib_zephyr_pm_markers_dropped());
#endif
#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
    {
        enum pm_device_state uart_state = PM_DEVICE_STATE_ACTIVE;

        k_msleep(2 * CONFIG_FEPLIB_PM_UART_SUSPEND_DELAY_MS);
        (void)pm_device_state_get(fep_hw.uart, &uart_state);
        printk("Probe UART after the last energy point: %s\n", pm_device_state_str(uart_state));
    }
#endif

    /* Done: deep sleep until reset. */
    deep_sleep_allow(true);
    return 0;
}
