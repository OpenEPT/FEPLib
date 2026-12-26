/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.c
 * @brief   FEPLib Zephyr port tests against a probe emulator.
 *
 * The real feplib_port_zephyr / feplib_os_zephyr are used unchanged. The UART is a
 * zephyr,uart-emul device: every byte FEPLib writes is handed synchronously to the probe
 * emulator below, which parses frames the way the probe firmware does, samples SYNC at the
 * start of each frame and answers START/STOP. SYNC is a zephyr,gpio-emul pin.
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/drivers/serial/uart_emul.h>

#include "feplib.h"
#include "feplib_port_zephyr.h"

static const feplib_zephyr_t fep_hw = FEPLIB_ZEPHYR_DT_SPEC(DT_PATH(zephyr_user));
static feplib_zephyr_os_t    fep_os;
static const feplib_cfg_t    fep_cfg = { &feplib_port_zephyr, (void *)&fep_hw,
                                         &feplib_os_zephyr, &fep_os };
static feplib_t              fep;

/* ---------------------------------------------------------------------------------------- */
/* Probe emulator                                                                            */
/* ---------------------------------------------------------------------------------------- */

enum probe_mode
{
    PROBE_REPLY_OK,  /* answer START/STOP with "OK\r" */
    PROBE_SILENT,    /* never answer */
    PROBE_REPLY_ERR, /* answer with something that is not OK */
    PROBE_NOISY_OK,  /* a glitch byte and a '\n' before "OK\r" */
    PROBE_NOISE_LINE_FIRST, /* first request: a noise line ending in '\r'; then "OK\r" */
};

#define PROBE_MAX_FRAMES 128

struct probe_frame
{
    char    type;
    uint8_t sync;   /* SYNC level when the first byte of the frame arrived */
    uint8_t len;
    char    payload[FEPLIB_CFG_MAX_PAYLOAD_LEN + 1];
};

static struct
{
    enum probe_mode    mode;
    bool               yield_per_byte; /* force a context switch inside every write */
    char               line[FEPLIB_CFG_MAX_PAYLOAD_LEN + 2];
    size_t             line_len;
    uint8_t            line_sync;
    bool               line_overflow;
    struct probe_frame frames[PROBE_MAX_FRAMES];
    size_t             n_frames;
    size_t             n_malformed;
    size_t             n_control;
} probe;

static uint8_t sync_level(void)
{
    return (uint8_t)gpio_emul_output_get(fep_hw.sync.port, fep_hw.sync.pin);
}

static void probe_reply(const char *s)
{
    uart_emul_put_rx_data(fep_hw.uart, (const uint8_t *)s, strlen(s));
}

static void probe_end_of_frame(void)
{
    const size_t plen = probe.line_len - 2u;

    if (probe.line_overflow || (probe.line_len < 3u) || (probe.line[1] != ':') ||
        (strchr("012", probe.line[0]) == NULL) || (probe.n_frames >= PROBE_MAX_FRAMES))
    {
        probe.n_malformed++;
        return;
    }

    struct probe_frame *f = &probe.frames[probe.n_frames++];
    f->type = probe.line[0];
    f->sync = probe.line_sync;
    f->len  = (uint8_t)plen;
    memcpy(f->payload, &probe.line[2], plen);
    f->payload[plen] = '\0';

    if (f->type == '0')
    {
        probe.n_control++;
        switch (probe.mode)
        {
            case PROBE_REPLY_OK:  probe_reply("OK\r");      break;
            case PROBE_REPLY_ERR: probe_reply("ERR\r");     break;
            case PROBE_NOISY_OK:  probe_reply("\x55\nOK\r"); break;
            case PROBE_SILENT:    break;
            case PROBE_NOISE_LINE_FIRST:
                probe_reply((probe.n_control == 1u) ? "\x55\r" : "OK\r");
                break;
        }
    }
}

static void probe_byte(uint8_t c)
{
    if (c == '\r')
    {
        probe_end_of_frame();
        probe.line_len      = 0u;
        probe.line_overflow = false;
        return;
    }
    if (probe.line_len == 0u)
    {
        probe.line_sync = sync_level();
    }
    if (probe.line_len < sizeof(probe.line))
    {
        probe.line[probe.line_len++] = (char)c;
    }
    else
    {
        probe.line_overflow = true;
    }
}

/* Called by uart-emul from uart_poll_out(), in the context of the thread calling FEPLib. */
static void probe_tx_ready(const struct device *dev, size_t size, void *user_data)
{
    uint8_t  buf[16];
    uint32_t n;

    ARG_UNUSED(size);
    ARG_UNUSED(user_data);

    while ((n = uart_emul_get_tx_data(dev, buf, sizeof(buf))) > 0u)
    {
        for (uint32_t i = 0; i < n; i++)
        {
            probe_byte(buf[i]);
        }
    }
    if (probe.yield_per_byte && !k_is_in_isr())
    {
        k_yield();
    }
}

static const struct probe_frame *last_frame(void)
{
    zassert_true(probe.n_frames > 0u, "probe received no frame");
    return &probe.frames[probe.n_frames - 1u];
}

static void assert_frame(const struct probe_frame *f, char type, const char *payload)
{
    zassert_equal(f->type, type, "frame type '%c', expected '%c'", f->type, type);
    zassert_str_equal(f->payload, payload);
}

#define assert_ok(expr)                                                              \
    do                                                                               \
    {                                                                                \
        feplib_status_t st_ = (expr);                                                \
        zassert_equal(st_, FEPLIB_OK, "%s -> %s", #expr, feplib_strerror(st_));      \
    } while (0)

/* ---------------------------------------------------------------------------------------- */
/* Fixture                                                                                   */
/* ---------------------------------------------------------------------------------------- */

static void *suite_setup(void)
{
    zassert_true(device_is_ready(fep_hw.uart));
    uart_emul_callback_tx_data_ready_set(fep_hw.uart, probe_tx_ready, NULL);
    return NULL;
}

static void before_each(void *fixture)
{
    ARG_UNUSED(fixture);
    memset(&probe, 0, sizeof(probe));
    (void)uart_emul_flush_rx_data(fep_hw.uart);
    (void)uart_emul_flush_tx_data(fep_hw.uart);
    assert_ok(feplib_init(&fep, &fep_cfg));
    zassert_equal(sync_level(), 0, "feplib_init must drive SYNC low");
}

ZTEST_SUITE(feplib_zephyr, NULL, suite_setup, before_each, NULL, NULL);

/* ---------------------------------------------------------------------------------------- */
/* Tests                                                                                     */
/* ---------------------------------------------------------------------------------------- */

ZTEST(feplib_zephyr, test_start_stop_handshake)
{
    assert_ok(feplib_start(&fep));
    assert_frame(last_frame(), '0', "START");

    assert_ok(feplib_stop(&fep));
    assert_frame(last_frame(), '0', "STOP");

    zassert_equal(probe.n_control, 2);
    zassert_equal(probe.n_malformed, 0);
}

ZTEST(feplib_zephyr, test_reply_with_leading_noise_is_accepted)
{
    probe.mode = PROBE_NOISY_OK;
    assert_ok(feplib_start(&fep));
    zassert_equal(probe.n_control, 1);
}

ZTEST(feplib_zephyr, test_energy_points_toggle_sync_before_name)
{
    static const char *const names[] = { "tx_begin", "tx_end", "sleep" };

    assert_ok(feplib_start(&fep));
    for (size_t i = 0; i < ARRAY_SIZE(names); i++)
    {
        assert_ok(feplib_ep(&fep, names[i]));
        assert_frame(last_frame(), '1', names[i]);
        /* SYNC already moved when the name started: 1, 0, 1, ... */
        zassert_equal(last_frame()->sync, (uint8_t)((i + 1u) & 1u), "SYNC not toggled for '%s'",
                      names[i]);
    }
    zassert_equal(sync_level(), 1);
    zassert_equal(probe.n_malformed, 0);
}

ZTEST(feplib_zephyr, test_ep_n_and_max_payload)
{
    char name[FEPLIB_CFG_MAX_PAYLOAD_LEN + 1];

    memset(name, 'x', FEPLIB_CFG_MAX_PAYLOAD_LEN);
    name[FEPLIB_CFG_MAX_PAYLOAD_LEN] = '\0';

    assert_ok(feplib_start(&fep));
    assert_ok(feplib_ep_n(&fep, "abcdef", 3));
    assert_frame(last_frame(), '1', "abc");

    assert_ok(feplib_ep(&fep, name));
    assert_frame(last_frame(), '1', name);
    zassert_equal(last_frame()->len, FEPLIB_CFG_MAX_PAYLOAD_LEN);
}

ZTEST(feplib_zephyr, test_info_does_not_touch_sync)
{
    assert_ok(feplib_start(&fep));
    assert_ok(feplib_info(&fep, "hello: from zephyr"));
    assert_frame(last_frame(), '2', "hello: from zephyr");
    zassert_equal(last_frame()->sync, 0);
    zassert_equal(sync_level(), 0);
}

ZTEST(feplib_zephyr, test_invalid_payload_sends_nothing)
{
    char too_long[FEPLIB_CFG_MAX_PAYLOAD_LEN + 2];

    memset(too_long, 'y', sizeof(too_long) - 1u);
    too_long[sizeof(too_long) - 1u] = '\0';

    assert_ok(feplib_start(&fep));
    const size_t frames = probe.n_frames;

    zassert_equal(feplib_ep(&fep, "bad\rname"), FEPLIB_ERR_PARAM);
    zassert_equal(feplib_ep(&fep, ""), FEPLIB_ERR_PARAM);
    zassert_equal(feplib_ep(&fep, too_long), FEPLIB_ERR_PARAM);
    zassert_equal(feplib_info(&fep, NULL), FEPLIB_ERR_PARAM);

    zassert_equal(probe.n_frames, frames, "rejected payloads must not be sent");
    zassert_equal(sync_level(), 0, "rejected energy points must not toggle SYNC");
}

ZTEST(feplib_zephyr, test_silent_probe_times_out_after_configured_attempts)
{
    probe.mode = PROBE_SILENT;

    const int64_t t0 = k_uptime_get();
    zassert_equal(feplib_start(&fep), FEPLIB_ERR_TIMEOUT);
    const int64_t elapsed = k_uptime_get() - t0;

    zassert_equal(probe.n_control, CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS);
    zassert_true(elapsed >= (int64_t)CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS * CONFIG_FEPLIB_RESPONSE_TIMEOUT_MS,
                 "gave up after %lld ms", (long long)elapsed);
}

ZTEST(feplib_zephyr, test_noise_line_is_retried)
{
    probe.mode = PROBE_NOISE_LINE_FIRST;
    zassert_equal(feplib_start(&fep), FEPLIB_OK);
    zassert_equal(probe.n_control, 2);
}

ZTEST(feplib_zephyr, test_wrong_reply_is_nack_after_configured_attempts)
{
    probe.mode = PROBE_REPLY_ERR;
    zassert_equal(feplib_start(&fep), FEPLIB_ERR_NACK);
    zassert_equal(probe.n_control, CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS);
}

/* ep_mark() from interrupt context, name sent later from a thread. */
static struct k_timer         mark_timer;
static K_SEM_DEFINE(mark_done, 0, 1);
static volatile feplib_status_t mark_status;
static volatile bool          mark_in_isr;

static void mark_timer_expiry(struct k_timer *timer)
{
    ARG_UNUSED(timer);
    mark_in_isr = k_is_in_isr();
    mark_status = feplib_ep_mark(&fep);
    k_sem_give(&mark_done);
}

ZTEST(feplib_zephyr, test_mark_from_isr_then_name)
{
    assert_ok(feplib_start(&fep));
    const size_t frames = probe.n_frames;

    k_timer_init(&mark_timer, mark_timer_expiry, NULL);
    k_timer_start(&mark_timer, K_MSEC(5), K_NO_WAIT);
    zassert_ok(k_sem_take(&mark_done, K_SECONDS(1)), "timer did not fire");

    zassert_true(mark_in_isr, "timer callback expected in ISR context");
    zassert_equal(mark_status, FEPLIB_OK, "%s", feplib_strerror(mark_status));
    zassert_equal(sync_level(), 1, "mark must toggle SYNC");
    zassert_equal(probe.n_frames, frames, "mark must not send anything");

    assert_ok(feplib_ep_name(&fep, "irq", 3));
    assert_frame(last_frame(), '1', "irq");
    zassert_equal(last_frame()->sync, 1, "name must not toggle SYNC again");
}

/* Two threads, and the emulator yields after every byte: without the k_mutex layer the
 * frames would interleave. With it, every frame is intact and SYNC alternates frame by frame. */
#define WORKER_POINTS 25
#define WORKER_STACK  1536

static K_THREAD_STACK_DEFINE(worker_stack_a, WORKER_STACK);
static K_THREAD_STACK_DEFINE(worker_stack_b, WORKER_STACK);
static struct k_thread worker_a;
static struct k_thread worker_b;
static volatile int    worker_errors;

static void worker(void *p1, void *p2, void *p3)
{
    const char tag = (char)(uintptr_t)p1;
    char       name[8];

    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    for (int i = 0; i < WORKER_POINTS; i++)
    {
        name[0] = tag;
        name[1] = '_';
        name[2] = (char)('0' + (i / 10));
        name[3] = (char)('0' + (i % 10));
        name[4] = '\0';
        if (feplib_ep(&fep, name) != FEPLIB_OK)
        {
            worker_errors++;
        }
        k_yield();
    }
}

ZTEST(feplib_zephyr, test_two_threads_never_interleave_frames)
{
    int next[2] = { 0, 0 };

    assert_ok(feplib_start(&fep));
    const size_t first = probe.n_frames;

    worker_errors        = 0;
    probe.yield_per_byte = true;
    k_thread_create(&worker_a, worker_stack_a, WORKER_STACK, worker, (void *)(uintptr_t)'a',
                    NULL, NULL, K_PRIO_PREEMPT(5), 0, K_NO_WAIT);
    k_thread_create(&worker_b, worker_stack_b, WORKER_STACK, worker, (void *)(uintptr_t)'b',
                    NULL, NULL, K_PRIO_PREEMPT(5), 0, K_NO_WAIT);
    zassert_ok(k_thread_join(&worker_a, K_SECONDS(5)));
    zassert_ok(k_thread_join(&worker_b, K_SECONDS(5)));
    probe.yield_per_byte = false;

    zassert_equal(worker_errors, 0);
    zassert_equal(probe.n_malformed, 0, "interleaved frames detected");
    zassert_equal(probe.n_frames - first, 2 * WORKER_POINTS);

    for (size_t i = first; i < probe.n_frames; i++)
    {
        const struct probe_frame *f = &probe.frames[i];
        zassert_equal(f->type, '1');
        zassert_equal(f->len, 4, "corrupted frame '%s'", f->payload);
        zassert_true((f->payload[0] == 'a') || (f->payload[0] == 'b'), "corrupted frame '%s'",
                     f->payload);

        /* Each thread's points arrive in order. */
        const int t   = f->payload[0] - 'a';
        const int idx = (f->payload[2] - '0') * 10 + (f->payload[3] - '0');
        zassert_equal(idx, next[t], "thread %c: got %d, expected %d", f->payload[0], idx, next[t]);
        next[t]++;

        /* SYNC toggled exactly once per frame. */
        zassert_equal(f->sync, (uint8_t)((i - first + 1u) & 1u), "SYNC out of step at '%s'",
                      f->payload);
    }
}

/* ---------------------------------------------------------------------------------------- */
/* Power state markers (pm.conf, pm.overlay)                                                 */
/* ---------------------------------------------------------------------------------------- */

#if defined(CONFIG_FEPLIB_PM_STATE_MARKERS)
#include <zephyr/pm/pm.h>
#include <zephyr/pm/policy.h>
#include <zephyr/pm/state.h>

static atomic_t sleeps_armed;      /* idle periods that may enter the power state */
static uint8_t  sync_while_asleep; /* SYNC level seen by pm_state_set() */

/* The kernel idles normally unless a test arms a sleep: then the idle thread enters the
 * one power state of pm.overlay once. */
const struct pm_state_info *pm_policy_next_state(uint8_t cpu, int32_t ticks)
{
    const struct pm_state_info *states;

    ARG_UNUSED(ticks);
    if ((pm_state_cpu_get_all(cpu, &states) == 0) || (atomic_get(&sleeps_armed) == 0))
    {
        return NULL;
    }
    atomic_dec(&sleeps_armed);
    return &states[0];
}

void pm_state_set(enum pm_state state, uint8_t substate_id)
{
    ARG_UNUSED(state);
    ARG_UNUSED(substate_id);
    sync_while_asleep = sync_level();
}

void pm_state_exit_post_ops(enum pm_state state, uint8_t substate_id)
{
    ARG_UNUSED(state);
    ARG_UNUSED(substate_id);
}

static void sleep_once(void)
{
    atomic_inc(&sleeps_armed);
    k_sleep(K_MSEC(5));
    zassert_equal(atomic_get(&sleeps_armed), 0, "the idle thread did not enter the power state");
}

ZTEST(feplib_zephyr, test_pm_markers_name_each_transition)
{
    assert_ok(feplib_start(&fep));
    assert_ok(feplib_zephyr_pm_markers_enable(&fep));
    const size_t  first = probe.n_frames;
    const uint8_t s0    = sync_level();

    sleep_once();

    /* The names went out from the system work queue before this thread ran again. */
    zassert_equal(probe.n_frames - first, 2, "expected an enter and an exit name");
    zassert_equal(sync_while_asleep, (uint8_t)!s0, "no SYNC edge before the power state");
    zassert_equal(sync_level(), s0, "no SYNC edge after the power state");
    assert_frame(&probe.frames[first], '1', "PM suspend-to-idle/3 enter");
    assert_frame(&probe.frames[first + 1u], '1', "PM suspend-to-idle/3 exit");
    zassert_equal(probe.frames[first].sync, s0, "names must follow both edges");

    feplib_zephyr_pm_markers_disable();
    zassert_equal(probe.n_frames - first, 2, "disable must not send anything more");
    assert_ok(feplib_stop(&fep));
    zassert_equal(probe.n_malformed, 0);
}

ZTEST(feplib_zephyr, test_pm_markers_disabled_mark_nothing)
{
    assert_ok(feplib_start(&fep));
    assert_ok(feplib_zephyr_pm_markers_enable(&fep));
    feplib_zephyr_pm_markers_disable();
    const size_t  first = probe.n_frames;
    const uint8_t s0    = sync_level();

    sleep_once();

    zassert_equal(probe.n_frames, first, "disabled markers sent a name");
    zassert_equal(sync_level(), s0, "disabled markers moved SYNC");
    zassert_equal(sync_while_asleep, s0, "disabled markers moved SYNC");
}

/* While the names cannot be sent (this thread holds FEPLib's lock, so the work item waits
 * for it), the queue fills up. A transition that does not fit is not marked at all, so
 * every edge that was made still gets its name, in order, once the lock is free. */
ZTEST(feplib_zephyr, test_pm_markers_full_queue_keeps_pairing)
{
    static const char *const expected[] = {
        "PM suspend-to-idle/3 enter", "PM suspend-to-idle/3 exit",
        "PM suspend-to-idle/3 enter", "PM suspend-to-idle/3 exit",
        "PM suspend-to-idle/3 enter",
    };

    assert_ok(feplib_start(&fep));
    assert_ok(feplib_zephyr_pm_markers_enable(&fep));
    const size_t   first   = probe.n_frames;
    const uint8_t  s0      = sync_level();
    const uint32_t dropped = feplib_zephyr_pm_markers_dropped();

    zassert_ok(k_mutex_lock(&fep_os.mutex, K_FOREVER));
    /* Queue of 4. Sleep 1: enter, exit; the work item takes "enter" and waits for the lock.
     * Sleep 2: 3 queued. Sleep 3: the enter fits, the exit does not. */
    sleep_once();
    sleep_once();
    sleep_once();
    zassert_equal(probe.n_frames, first, "names sent while FEPLib was locked");
    zassert_equal(feplib_zephyr_pm_markers_dropped() - dropped, 1);
    zassert_ok(k_mutex_unlock(&fep_os.mutex));

    feplib_zephyr_pm_markers_disable(); /* waits for the queued names */
    zassert_equal(probe.n_frames - first, ARRAY_SIZE(expected));
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++)
    {
        assert_frame(&probe.frames[first + i], '1', expected[i]);
    }
    zassert_equal(sync_level(), (uint8_t)!s0, "5 edges expected");
    zassert_equal(probe.n_malformed, 0);
}
#endif /* CONFIG_FEPLIB_PM_STATE_MARKERS */
