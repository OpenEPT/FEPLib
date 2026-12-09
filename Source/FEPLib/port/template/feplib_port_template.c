/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_template.c
 * @brief   Starting point for a new FEPLib hardware port.
 *
 * Copy this folder to port/YOUR_PLATFORM/, rename the symbols and fill in the TODOs.
 * The contract of every function is described in feplib_port.h and
 * Documentation/Porting.md.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include "feplib_port_template.h"

/* TODO: include your vendor SDK / driver headers here. */

static feplib_status_t prv_init(void *ctx)
{
    feplib_port_template_t *hw = (feplib_port_template_t *)ctx;
    (void)hw;
    /* TODO: initialize the UART (115200 8N1) and configure SYNC as a push-pull output.
     *       Return FEPLIB_OK if the application initializes the peripherals itself. */
    return FEPLIB_OK;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    feplib_port_template_t *hw = (feplib_port_template_t *)ctx;
    (void)hw;
    (void)data;
    (void)len;
    /* TODO: transmit len bytes; block until they are sent or queued. */
    return FEPLIB_OK;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    feplib_port_template_t *hw = (feplib_port_template_t *)ctx;
    (void)hw;
    (void)byte;
    (void)timeout_ms;
    /* TODO: receive one byte, waiting at most timeout_ms.
     *       Return FEPLIB_ERR_TIMEOUT if nothing arrived. */
    return FEPLIB_ERR_TIMEOUT;
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    feplib_port_template_t *hw = (feplib_port_template_t *)ctx;
    (void)hw;
    (void)level;
    /* TODO: drive the SYNC pin high (level != 0) or low (level == 0). */
    return FEPLIB_OK;
}

const feplib_port_t feplib_port_template = { prv_init, prv_write, prv_read, prv_sync_set };
