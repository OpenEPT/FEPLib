/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    test_feplib.c
 * @brief   Host unit tests of the FEPLib core against the recording mock port.
 *
 * Built twice by CMake: with the default configuration and with
 * FEPLIB_CFG_TX_BUFFER=0 / FEPLIB_CFG_HANDSHAKE_ATTEMPTS=3, so both frame-assembly
 * strategies and both retry policies are covered.
 */

#include <stdio.h>
#include <string.h>
#include "feplib.h"
#include "mock_port.h"

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            g_failures++;                                                           \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
        }                                                                           \
    } while (0)

#define RUN(test)                                                                   \
    do {                                                                            \
        printf("%s\n", #test);                                                      \
        test();                                                                     \
    } while (0)

#if FEPLIB_CFG_TX_BUFFER
#  define WRITES_PER_FRAME 1
#else
#  define WRITES_PER_FRAME 3
#endif

static feplib_t           fep;
static const feplib_cfg_t cfg_bare   = { &mock_port, NULL, NULL, NULL };
static const feplib_cfg_t cfg_locked = { &mock_port, NULL, &mock_os, NULL };

/** Reset the mock, init a bare-metal instance and clear the init "<L>" from the log. */
static void setup(const char *rx)
{
    mock_reset(rx);
    CHECK(feplib_init(&fep, &cfg_bare) == FEPLIB_OK);
    g_mock.log_len = 0u;
    g_mock.log[0]  = '\0';
    g_mock.writes  = 0;
}

/* ---------------------------------------------------------------------------------------- */

static void test_init_rejects_bad_config(void)
{
    feplib_port_t      no_write  = mock_port;
    feplib_os_t        no_unlock = mock_os;
    feplib_cfg_t       cfg       = cfg_bare;

    mock_reset(NULL);
    CHECK(feplib_init(NULL, &cfg_bare) == FEPLIB_ERR_PARAM);
    CHECK(feplib_init(&fep, NULL) == FEPLIB_ERR_PARAM);

    cfg.port = NULL;
    CHECK(feplib_init(&fep, &cfg) == FEPLIB_ERR_PARAM);

    no_write.write = NULL;
    cfg.port       = &no_write;
    CHECK(feplib_init(&fep, &cfg) == FEPLIB_ERR_PARAM);

    no_unlock.unlock = NULL;
    cfg.port         = &mock_port;
    cfg.os           = &no_unlock;
    CHECK(feplib_init(&fep, &cfg) == FEPLIB_ERR_PARAM);
    CHECK(g_mock.init_calls == 0);
}

static void test_init_runs_hooks_and_drives_sync_low(void)
{
    mock_reset(NULL);
    CHECK(feplib_init(&fep, &cfg_locked) == FEPLIB_OK);
    CHECK(strcmp(g_mock.order, "op") == 0);
    CHECK(mock_log_is("<L>"));
}

static void test_init_propagates_port_failure(void)
{
    mock_reset(NULL);
    g_mock.fail_init = 1;
    CHECK(feplib_init(&fep, &cfg_bare) == FEPLIB_ERR_IO);
    CHECK(feplib_ep(&fep, "x") == FEPLIB_ERR_STATE);
}

static void test_calls_before_init_fail(void)
{
    feplib_t blank;
    memset(&blank, 0, sizeof(blank));
    mock_reset(NULL);
    CHECK(feplib_ep(&blank, "x") == FEPLIB_ERR_STATE);
    CHECK(feplib_ep_mark(&blank) == FEPLIB_ERR_STATE);
    CHECK(feplib_start(&blank) == FEPLIB_ERR_STATE);
    CHECK(feplib_info(&blank, "x") == FEPLIB_ERR_STATE);
    CHECK(g_mock.log_len == 0u);
}

static void test_ep_toggles_sync_then_sends_name(void)
{
    setup(NULL);
    CHECK(feplib_ep(&fep, "abc") == FEPLIB_OK);
    CHECK(feplib_ep(&fep, "de") == FEPLIB_OK);
    CHECK(feplib_ep(&fep, "f") == FEPLIB_OK);
    CHECK(mock_log_is("<H>1:abc\r<L>1:de\r<H>1:f\r"));
    CHECK(g_mock.writes == 3 * WRITES_PER_FRAME);
}

static void test_ep_n_uses_length_not_terminator(void)
{
    setup(NULL);
    CHECK(feplib_ep_n(&fep, "loop_start_garbage", 10u) == FEPLIB_OK);
    CHECK(mock_log_is("<H>1:loop_start\r"));
}

static void test_ep_rejects_invalid_names(void)
{
    char long_name[FEPLIB_CFG_MAX_PAYLOAD_LEN + 2u];
    memset(long_name, 'a', sizeof(long_name));
    long_name[sizeof(long_name) - 1u] = '\0';

    setup(NULL);
    CHECK(feplib_ep(&fep, NULL) == FEPLIB_ERR_PARAM);
    CHECK(feplib_ep(&fep, "") == FEPLIB_ERR_PARAM);
    CHECK(feplib_ep(&fep, long_name) == FEPLIB_ERR_PARAM);
    CHECK(feplib_ep(&fep, "bad\rname") == FEPLIB_ERR_PARAM);
    CHECK(feplib_info(&fep, "bad\r") == FEPLIB_ERR_PARAM);
    CHECK(g_mock.log_len == 0u); /* no SYNC edge for a rejected point */
}

static void test_ep_accepts_max_length(void)
{
    char name[FEPLIB_CFG_MAX_PAYLOAD_LEN + 1u];
    memset(name, 'z', FEPLIB_CFG_MAX_PAYLOAD_LEN);
    name[FEPLIB_CFG_MAX_PAYLOAD_LEN] = '\0';

    setup(NULL);
    CHECK(feplib_ep(&fep, name) == FEPLIB_OK);
    CHECK(g_mock.log_len == 3u + 2u + FEPLIB_CFG_MAX_PAYLOAD_LEN + 1u);
}

static void test_mark_then_name(void)
{
    setup(NULL);
    CHECK(feplib_ep_mark(&fep) == FEPLIB_OK);
    CHECK(feplib_ep_mark(&fep) == FEPLIB_OK);
    CHECK(feplib_ep_name(&fep, "first", 5u) == FEPLIB_OK);
    CHECK(feplib_ep_name(&fep, "second", 6u) == FEPLIB_OK);
    CHECK(mock_log_is("<H><L>1:first\r1:second\r"));
}

static void test_info_has_no_sync(void)
{
    setup(NULL);
    CHECK(feplib_info(&fep, "hello world") == FEPLIB_OK);
    CHECK(mock_log_is("2:hello world\r"));
}

static void test_start_stop_ok(void)
{
    setup("OK\rOK\r");
    CHECK(feplib_start(&fep) == FEPLIB_OK);
    CHECK(feplib_stop(&fep) == FEPLIB_OK);
    CHECK(mock_log_is("0:START\r0:STOP\r"));
}

static void test_start_tolerates_noise_and_newlines(void)
{
    /* "\xff" glitch byte, then OK with a stray newline before the \r */
    setup("\xffOK\n\r\nOK\r");
    CHECK(feplib_start(&fep) == FEPLIB_OK);
    CHECK(feplib_stop(&fep) == FEPLIB_OK);
}

static void test_start_retries_after_noise_line(void)
{
    /* A lone '\r' (noise on a floating RX pin) and a non-OK line are retried, not a NACK */
    setup("\rERR\rOK\r");
    CHECK(feplib_start(&fep) == FEPLIB_OK);
    CHECK(mock_log_is("0:START\r0:START\r0:START\r"));
}

#if FEPLIB_CFG_HANDSHAKE_ATTEMPTS > 0
static void test_start_nack_after_attempts(void)
{
    setup("ERR\rERR\rERR\rERR\rERR\rERR\rERR\rERR\rOK\r");
    CHECK(feplib_start(&fep) == FEPLIB_ERR_NACK);
    CHECK(g_mock.writes == (int)FEPLIB_CFG_HANDSHAKE_ATTEMPTS * WRITES_PER_FRAME);
}

static void test_start_rejects_endless_line(void)
{
    /* Longer than FEPLIB_CFG_MAX_RESPONSE_LEN on every attempt: never ends in OK */
    setup("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
          "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    CHECK(feplib_start(&fep) == FEPLIB_ERR_NACK);
    CHECK(g_mock.writes == (int)FEPLIB_CFG_HANDSHAKE_ATTEMPTS * WRITES_PER_FRAME);
}
#endif

static void test_start_retries_on_timeout(void)
{
    setup("\x01\x01OK\r");
    CHECK(feplib_start(&fep) == FEPLIB_OK);
    CHECK(mock_log_is("0:START\r0:START\r0:START\r"));
}

#if FEPLIB_CFG_HANDSHAKE_ATTEMPTS > 0
static void test_start_gives_up_after_attempts(void)
{
    setup("\x01\x01\x01\x01\x01\x01\x01\x01OK\r");
    CHECK(feplib_start(&fep) == FEPLIB_ERR_TIMEOUT);
    CHECK(g_mock.writes == (int)FEPLIB_CFG_HANDSHAKE_ATTEMPTS * WRITES_PER_FRAME);
}
#endif

static void test_io_errors_propagate(void)
{
    setup("OK\r");
    g_mock.fail_write = 1;
    CHECK(feplib_ep(&fep, "x") == FEPLIB_ERR_IO); /* SYNC edge succeeded -> level is now high */
    CHECK(feplib_start(&fep) == FEPLIB_ERR_IO);
    g_mock.fail_write = 0;

    g_mock.fail_sync = 1;
    g_mock.writes    = 0;
    CHECK(feplib_ep(&fep, "x") == FEPLIB_ERR_IO);
    CHECK(feplib_ep_mark(&fep) == FEPLIB_ERR_IO);
    CHECK(g_mock.writes == 0); /* no name without its SYNC edge */
    g_mock.fail_sync = 0;

    /* Failed edges must not advance the SYNC state: still high, so the next edge is falling */
    g_mock.log_len = 0u;
    g_mock.log[0]  = '\0';
    CHECK(feplib_ep(&fep, "y") == FEPLIB_OK);
    CHECK(mock_log_is("<L>1:y\r"));
}

static void test_lock_wraps_every_blocking_call(void)
{
    mock_reset("OK\rOK\r");
    CHECK(feplib_init(&fep, &cfg_locked) == FEPLIB_OK);
    CHECK(feplib_start(&fep) == FEPLIB_OK);
    CHECK(feplib_ep(&fep, "a") == FEPLIB_OK);
    CHECK(feplib_ep_name(&fep, "b", 1u) == FEPLIB_OK);
    CHECK(feplib_info(&fep, "c") == FEPLIB_OK);
    CHECK(feplib_stop(&fep) == FEPLIB_OK);
    CHECK(g_mock.lock_calls == 5);
    CHECK(g_mock.lock_depth == 0);

    CHECK(feplib_ep_mark(&fep) == FEPLIB_OK); /* ISR-safe: no lock */
    CHECK(g_mock.lock_calls == 5);

    g_mock.fail_write = 1;
    CHECK(feplib_ep(&fep, "x") == FEPLIB_ERR_IO);
    CHECK(g_mock.lock_depth == 0); /* released on error */
    g_mock.fail_write = 0;

    g_mock.fail_lock = 1;
    g_mock.writes    = 0;
    CHECK(feplib_ep(&fep, "x") == FEPLIB_ERR_LOCK);
    CHECK(feplib_start(&fep) == FEPLIB_ERR_LOCK);
    CHECK(g_mock.writes == 0);
}

static void test_strerror(void)
{
    CHECK(strcmp(feplib_strerror(FEPLIB_OK), "ok") == 0);
    CHECK(feplib_strerror(FEPLIB_ERR_NACK) != NULL);
    CHECK(feplib_strerror((feplib_status_t)42) != NULL);
}

int main(void)
{
    printf("FEPLib %s unit tests (TX_BUFFER=%d, HANDSHAKE_ATTEMPTS=%u)\n",
           FEPLIB_VERSION_STRING, (int)FEPLIB_CFG_TX_BUFFER, (unsigned)FEPLIB_CFG_HANDSHAKE_ATTEMPTS);

    RUN(test_init_rejects_bad_config);
    RUN(test_init_runs_hooks_and_drives_sync_low);
    RUN(test_init_propagates_port_failure);
    RUN(test_calls_before_init_fail);
    RUN(test_ep_toggles_sync_then_sends_name);
    RUN(test_ep_n_uses_length_not_terminator);
    RUN(test_ep_rejects_invalid_names);
    RUN(test_ep_accepts_max_length);
    RUN(test_mark_then_name);
    RUN(test_info_has_no_sync);
    RUN(test_start_stop_ok);
    RUN(test_start_tolerates_noise_and_newlines);
    RUN(test_start_retries_after_noise_line);
    RUN(test_start_retries_on_timeout);
#if FEPLIB_CFG_HANDSHAKE_ATTEMPTS > 0
    RUN(test_start_gives_up_after_attempts);
    RUN(test_start_nack_after_attempts);
    RUN(test_start_rejects_endless_line);
#endif
    RUN(test_io_errors_propagate);
    RUN(test_lock_wraps_every_blocking_call);
    RUN(test_strerror);

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}
