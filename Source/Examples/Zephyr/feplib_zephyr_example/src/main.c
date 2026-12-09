/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib example for Zephyr: energy points from two threads.
 *
 * The UART and SYNC pin come from the zephyr,user node (see the overlays in boards/).
 */

#include <stdio.h>
#include <zephyr/kernel.h>

#include "feplib.h"
#include "feplib_port_zephyr.h"

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr, &fep_os };
static feplib_t              fep;

static K_SEM_DEFINE(link_up, 0, 1);

/* Second thread: periodic "sensor" work. Its points interleave safely with main()'s. */
static void sensor_thread(void *a, void *b, void *c)
{
    char name[24];
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);

    k_sem_take(&link_up, K_FOREVER);
    for (int i = 0;; i++)
    {
        snprintf(name, sizeof(name), "sensor_%d", i);
        feplib_ep(&fep, name);
        k_busy_wait(2000); /* pretend to sample a sensor for 2 ms */
        feplib_ep(&fep, "sensor_done");
        k_msleep(500);
    }
}

K_THREAD_DEFINE(sensor_tid, 1024, sensor_thread, NULL, NULL, NULL, 7, 0, 0);

int main(void)
{
    feplib_status_t st = feplib_init(&fep, &fep_cfg);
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
    feplib_info(&fep, "Zephyr example started");
    k_sem_give(&link_up);

    while (1)
    {
        feplib_ep(&fep, "idle_start");
        k_msleep(200);
        feplib_ep(&fep, "idle_end");

        feplib_ep(&fep, "busy_start");
        k_busy_wait(50000);
        feplib_ep(&fep, "busy_end");
    }
    return 0;
}
