/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib example for Linux: mark energy points from two threads.
 *
 * Usage:
 *   feplib_linux_example <tty> [sync]
 *
 *   tty    serial device connected to the probe, e.g. /dev/ttyUSB0 or /dev/ttyAMA0
 *   sync   rts (default) | dtr | none | gpio:<chip>:<line>   e.g. gpio:/dev/gpiochip0:17
 *
 * On a PC, a USB-UART adapter with RTS wired to the probe's SYNC input is enough.
 * On a Raspberry Pi / BeagleBone, use the on-board UART and a GPIO line.
 */

#define _DEFAULT_SOURCE

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "feplib.h"
#include "feplib_port_linux.h"

static feplib_linux_t    fep_hw = { NULL, 115200u, FEPLIB_LINUX_SYNC_RTS, NULL, 0u, -1, -1, 0u };
static feplib_posix_os_t fep_os;
static feplib_cfg_t      fep_cfg = { &feplib_port_linux, &fep_hw, &feplib_os_posix, &fep_os };
static feplib_t          fep;

static void sleep_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static void busy_work(unsigned long iterations)
{
    volatile unsigned long acc = 0;
    for (unsigned long i = 0; i < iterations; i++)
    {
        acc += i * i;
    }
}

/* Second thread: its energy points interleave safely with main()'s thanks to the OS lock. */
static void *worker(void *arg)
{
    char name[32];
    (void)arg;
    for (int i = 0; i < 5; i++)
    {
        snprintf(name, sizeof(name), "worker_io_%d", i);
        feplib_ep(&fep, name);
        sleep_ms(200);
    }
    return NULL;
}

static int parse_sync(const char *arg)
{
    if (strcmp(arg, "rts") == 0)  { fep_hw.sync_mode = FEPLIB_LINUX_SYNC_RTS;  return 0; }
    if (strcmp(arg, "dtr") == 0)  { fep_hw.sync_mode = FEPLIB_LINUX_SYNC_DTR;  return 0; }
    if (strcmp(arg, "none") == 0) { fep_hw.sync_mode = FEPLIB_LINUX_SYNC_NONE; return 0; }
    if (strncmp(arg, "gpio:", 5) == 0)
    {
        static char chip[64];
        const char *sep = strrchr(arg + 5, ':');
        size_t      len;
        if (sep == NULL)
        {
            return -1;
        }
        len = (size_t)(sep - (arg + 5));
        if ((len == 0u) || (len >= sizeof(chip)))
        {
            return -1;
        }
        memcpy(chip, arg + 5, len);
        chip[len]          = '\0';
        fep_hw.sync_mode   = FEPLIB_LINUX_SYNC_GPIO;
        fep_hw.gpiochip    = chip;
        fep_hw.gpio_line   = (unsigned int)strtoul(sep + 1, NULL, 10);
        return 0;
    }
    return -1;
}

int main(int argc, char **argv)
{
    feplib_status_t st;
    pthread_t       thread;

    if ((argc < 2) || ((argc > 2) && (parse_sync(argv[2]) != 0)))
    {
        fprintf(stderr, "usage: %s <tty> [rts|dtr|none|gpio:<chip>:<line>]\n", argv[0]);
        return 2;
    }
    fep_hw.tty = argv[1];

    st = feplib_init(&fep, &fep_cfg);
    if (st != FEPLIB_OK)
    {
        fprintf(stderr, "feplib_init: %s\n", feplib_strerror(st));
        return 1;
    }

    printf("FEPLib %s: waiting for the probe on %s...\n", FEPLIB_VERSION_STRING, fep_hw.tty);
    st = feplib_start(&fep);
    if (st != FEPLIB_OK)
    {
        fprintf(stderr, "feplib_start: %s\n", feplib_strerror(st));
        feplib_port_linux_close(&fep_hw);
        return 1;
    }
    feplib_info(&fep, "Linux example started");

    pthread_create(&thread, NULL, worker, NULL);
    for (int i = 0; i < 5; i++)
    {
        feplib_ep(&fep, "compute_start");
        busy_work(20000000ul);
        feplib_ep(&fep, "compute_end");
        sleep_ms(100);
    }
    pthread_join(thread, NULL);

    st = feplib_stop(&fep);
    printf("done (%s)\n", feplib_strerror(st));
    feplib_port_linux_close(&fep_hw);
    return (st == FEPLIB_OK) ? 0 : 1;
}
