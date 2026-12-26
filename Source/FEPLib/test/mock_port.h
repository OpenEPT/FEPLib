/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    mock_port.h
 * @brief   Recording mock of the FEPLib port and OS interfaces for host unit tests.
 *
 * Every byte written and every SYNC change is appended to one log, so tests can check
 * the exact wire output and the order of SYNC edges relative to frames:
 *   SYNC high -> "<H>", SYNC low -> "<L>", written bytes verbatim.
 *
 * Receive script: bytes returned one by one by read(); the byte MOCK_RX_TIMEOUT makes
 * that read() return FEPLIB_ERR_TIMEOUT instead. After the script ends, read() times out.
 */

#ifndef MOCK_PORT_H_
#define MOCK_PORT_H_

#include <stddef.h>
#include "feplib.h"

#define MOCK_RX_TIMEOUT  '\x01'

typedef struct
{
    char        log[2048];
    size_t      log_len;

    const char *rx;
    size_t      rx_pos;
    int         reads;

    int         writes;
    int         init_calls;
    int         os_init_calls;
    int         lock_calls;
    int         lock_depth;

    int         fail_init;
    int         fail_write;
    int         fail_sync;
    int         fail_lock;

    char        order[8];   /* 'o' = os init, 'p' = port init, in call order */
} mock_t;

extern mock_t             g_mock;
extern const feplib_port_t mock_port;
extern const feplib_os_t   mock_os;

void mock_reset(const char *rx_script);
int  mock_log_is(const char *expected);

#endif /* MOCK_PORT_H_ */
