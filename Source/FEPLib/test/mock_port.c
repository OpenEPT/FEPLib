/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    mock_port.c
 * @brief   Recording mock of the FEPLib port and OS interfaces for host unit tests.
 */

#include <stdio.h>
#include <string.h>
#include "mock_port.h"

mock_t g_mock;

static void prv_append(const void *data, size_t len)
{
    if (g_mock.log_len + len < sizeof(g_mock.log))
    {
        memcpy(&g_mock.log[g_mock.log_len], data, len);
        g_mock.log_len += len;
        g_mock.log[g_mock.log_len] = '\0';
    }
}

static void prv_order(char c)
{
    size_t n = strlen(g_mock.order);
    if (n + 1u < sizeof(g_mock.order))
    {
        g_mock.order[n] = c;
    }
}

void mock_reset(const char *rx_script)
{
    memset(&g_mock, 0, sizeof(g_mock));
    g_mock.rx = (rx_script != NULL) ? rx_script : "";
}

int mock_log_is(const char *expected)
{
    if ((strlen(expected) == g_mock.log_len) && (memcmp(expected, g_mock.log, g_mock.log_len) == 0))
    {
        return 1;
    }
    printf("    expected log: \"%s\"\n    actual log:   \"%s\"\n", expected, g_mock.log);
    return 0;
}

/* ---- port ---- */

static feplib_status_t prv_init(void *ctx)
{
    (void)ctx;
    g_mock.init_calls++;
    prv_order('p');
    return g_mock.fail_init ? FEPLIB_ERR_IO : FEPLIB_OK;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    g_mock.writes++;
    if (g_mock.fail_write)
    {
        return FEPLIB_ERR_IO;
    }
    prv_append(data, len);
    return FEPLIB_OK;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    char c;
    (void)ctx;
    (void)timeout_ms;

    /* Safety net: never let a broken retry loop hang the test run. */
    if (++g_mock.reads > 10000)
    {
        return FEPLIB_ERR_IO;
    }
    c = g_mock.rx[g_mock.rx_pos];
    if (c == '\0')
    {
        return FEPLIB_ERR_TIMEOUT;
    }
    g_mock.rx_pos++;
    if (c == MOCK_RX_TIMEOUT)
    {
        return FEPLIB_ERR_TIMEOUT;
    }
    *byte = (uint8_t)c;
    return FEPLIB_OK;
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    (void)ctx;
    if (g_mock.fail_sync)
    {
        return FEPLIB_ERR_IO;
    }
    prv_append((level != 0u) ? "<H>" : "<L>", 3u);
    return FEPLIB_OK;
}

const feplib_port_t mock_port = { prv_init, prv_write, prv_read, prv_sync_set };

/* ---- OS ---- */

static feplib_status_t prv_os_init(void *ctx)
{
    (void)ctx;
    g_mock.os_init_calls++;
    prv_order('o');
    return FEPLIB_OK;
}

static feplib_status_t prv_os_lock(void *ctx)
{
    (void)ctx;
    g_mock.lock_calls++;
    if (g_mock.fail_lock)
    {
        return FEPLIB_ERR_LOCK;
    }
    g_mock.lock_depth++;
    return FEPLIB_OK;
}

static void prv_os_unlock(void *ctx)
{
    (void)ctx;
    g_mock.lock_depth--;
}

const feplib_os_t mock_os = { prv_os_init, prv_os_lock, prv_os_unlock };
