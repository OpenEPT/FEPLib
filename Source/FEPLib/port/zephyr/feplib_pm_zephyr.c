/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_pm_zephyr.c
 * @brief   Energy points at Zephyr power state transitions (CONFIG_FEPLIB_PM_STATE_MARKERS).
 *
 * The PM notifier runs in the idle thread with interrupts locked, or in the ISR that ends
 * the sleep. It can therefore neither take FEPLib's lock nor wait for the UART, so it only
 * makes the SYNC edge (feplib_ep_mark(), one GPIO write) and queues the transition. A work
 * item on the system work queue sends the names after the wake-up. The probe pairs edges
 * and names first in, first out (Documentation/Protocol.md), so every edge gets its name
 * in order.
 *
 * No thread is inside FEPLib when the notifier runs: the idle thread only runs when every
 * other thread waits, and FEPLib never waits while it holds its lock.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include <zephyr/kernel.h>
#include <zephyr/pm/pm.h>
#include <zephyr/pm/state.h>
#include <zephyr/sys/printk.h>

#include "feplib_port_zephyr.h"

#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
#include <zephyr/pm/device_runtime.h>
#endif

/* The names must go out before preemptible threads run after a wake-up. */
BUILD_ASSERT(CONFIG_SYSTEM_WORKQUEUE_PRIORITY < 0,
             "CONFIG_FEPLIB_PM_STATE_MARKERS needs a cooperative system work queue");

#define QUEUE_LEN CONFIG_FEPLIB_PM_STATE_MARKERS_QUEUE

struct transition
{
    feplib_t *fep;
    uint8_t   state;
    uint8_t   substate;
    bool      exit;
};

static struct k_spinlock  lock;
static feplib_t          *marking;                /* NULL: markers disabled */
static struct transition  queue[QUEUE_LEN];
static uint32_t           head;                   /* next to send */
static uint32_t           count;
static uint8_t            entered_substate;       /* substate of the state being left */
static atomic_t           dropped;
static bool               registered;

static void prv_send_names(struct k_work *work);
static K_WORK_DEFINE(name_work, prv_send_names);

/* Mark and queue one transition. Interrupts are locked, either by the caller or here. */
static void prv_record(enum pm_state state, uint8_t substate, bool exit)
{
    k_spinlock_key_t key = k_spin_lock(&lock);

    if (marking != NULL)
    {
        if (count == QUEUE_LEN)
        {
            /* No room for the name: an edge without one would shift every later pairing. */
            atomic_inc(&dropped);
        }
        else if (feplib_ep_mark(marking) == FEPLIB_OK)
        {
            queue[(head + count) % QUEUE_LEN] = (struct transition){
                .fep = marking, .state = (uint8_t)state, .substate = substate, .exit = exit,
            };
            count++;
        }
    }
    k_spin_unlock(&lock, key);

    /* Entry names wait for the exit: submitting work here could wake the system early. */
    if (exit)
    {
        (void)k_work_submit(&name_work);
    }
}

static void prv_state_entry(enum pm_state state)
{
#if defined(CONFIG_SMP)
    const uint8_t cpu = (uint8_t)arch_curr_cpu()->id;
#else
    const uint8_t cpu = 0u; /* arch_curr_cpu() is only declared on SMP builds */
#endif
    const struct pm_state_info *next = pm_state_next_get(cpu);

    entered_substate = (next != NULL) ? next->substate_id : 0u;
    prv_record(state, entered_substate, false);
}

static void prv_state_exit(enum pm_state state)
{
    prv_record(state, entered_substate, true);
}

static struct pm_notifier notifier = {
    .state_entry = prv_state_entry,
    .state_exit  = prv_state_exit,
};

/*
 * Keep the probe UART active while a batch of names goes out, then suspend it at once.
 *
 * The port lets the UART suspend CONFIG_FEPLIB_PM_UART_SUSPEND_DELAY_MS after its last use,
 * which keeps it active between a request and the probe's reply. After the names that
 * timer would end the next sleep, the wake-up would be marked, its names would arm the
 * timer again, and the system would never stay asleep. Nothing waits for a reply to a
 * name, so the UART can suspend as soon as the last one is sent.
 */
static const struct device *prv_uart_hold(const feplib_t *fep)
{
#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
    if (fep->cfg->port == &feplib_port_zephyr)
    {
        const struct device *uart = ((const feplib_zephyr_t *)fep->cfg->port_ctx)->uart;

        if (pm_device_runtime_get(uart) == 0)
        {
            return uart;
        }
    }
#else
    ARG_UNUSED(fep);
#endif
    return NULL;
}

static void prv_uart_release(const struct device *uart)
{
#if defined(CONFIG_FEPLIB_PM_DEVICE_RUNTIME)
    if (uart != NULL)
    {
        (void)pm_device_runtime_put(uart);
    }
#else
    ARG_UNUSED(uart);
#endif
}

static void prv_send_names(struct k_work *work)
{
    const struct device *held = NULL;
    bool                 holding = false;

    ARG_UNUSED(work);

    for (;;)
    {
        struct transition t;
        char              name[48];
        k_spinlock_key_t  key = k_spin_lock(&lock);

        if (count == 0u)
        {
            k_spin_unlock(&lock, key);
            break;
        }
        t    = queue[head];
        head = (head + 1u) % QUEUE_LEN;
        count--;
        k_spin_unlock(&lock, key);

        if (!holding)
        {
            held    = prv_uart_hold(t.fep);
            holding = true;
        }

        const int len = snprintk(name, sizeof(name), "PM %s/%u %s",
                                 pm_state_to_str((enum pm_state)t.state), t.substate,
                                 t.exit ? "exit" : "enter");
        (void)feplib_ep_name(t.fep, name, (size_t)MIN(len, (int)sizeof(name) - 1));
    }

    prv_uart_release(held);
}

feplib_status_t feplib_zephyr_pm_markers_enable(feplib_t *fep)
{
    if (fep == NULL)
    {
        return FEPLIB_ERR_PARAM;
    }

    k_spinlock_key_t key = k_spin_lock(&lock);
    marking = fep;
    k_spin_unlock(&lock, key);

    if (!registered)
    {
        pm_notifier_register(&notifier);
        registered = true;
    }
    return FEPLIB_OK;
}

void feplib_zephyr_pm_markers_disable(void)
{
    struct k_work_sync sync;

    if (registered)
    {
        (void)pm_notifier_unregister(&notifier);
        registered = false;
    }

    k_spinlock_key_t key = k_spin_lock(&lock);
    marking = NULL;
    k_spin_unlock(&lock, key);

    /* Every edge already made still needs its name. */
    (void)k_work_submit(&name_work);
    (void)k_work_flush(&name_work, &sync);
}

uint32_t feplib_zephyr_pm_markers_dropped(void)
{
    return (uint32_t)atomic_get(&dropped);
}
