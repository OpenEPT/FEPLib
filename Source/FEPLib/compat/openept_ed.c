/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    openept_ed.c
 * @brief   FEPLib 1.x compatibility API implemented on top of the 2.x core.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include "openept_ed.h"

static feplib_status_t prv_legacy_init(void *ctx)
{
    (void)ctx;
    return (OpenEPT_ED_Platform_Init() == 0) ? FEPLIB_OK : FEPLIB_ERR_IO;
}

static feplib_status_t prv_legacy_write(void *ctx, const uint8_t *data, size_t len)
{
    size_t i;
    (void)ctx;
    for (i = 0u; i < len; i++)
    {
        if (OpenEPT_ED_Platform_Send((char)data[i]) != 0)
        {
            return FEPLIB_ERR_IO;
        }
    }
    return FEPLIB_OK;
}

static feplib_status_t prv_legacy_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    char c = 0;
    (void)ctx;
    (void)timeout_ms; /* 1.x platforms implement their own read timeout */
    if (OpenEPT_ED_Platform_Read(&c) != 0)
    {
        return FEPLIB_ERR_TIMEOUT;
    }
    *byte = (uint8_t)c;
    return FEPLIB_OK;
}

static feplib_status_t prv_legacy_sync(void *ctx, uint8_t level)
{
    (void)ctx;
    return (((level != 0u) ? OpenEPT_ED_Platform_SyncUp() : OpenEPT_ED_Platform_SyncDown()) == 0) ?
           FEPLIB_OK : FEPLIB_ERR_IO;
}

static const feplib_port_t prvLEGACY_PORT = {
    prv_legacy_init, prv_legacy_write, prv_legacy_read, prv_legacy_sync
};

static const feplib_cfg_t prvLEGACY_CFG = { &prvLEGACY_PORT, NULL, NULL, NULL };

static feplib_t prvLEGACY_INSTANCE;

static int prv_map(feplib_status_t st)
{
    return (st == FEPLIB_OK) ? OPEN_EPT_STATUS_OK : OPEN_EPT_STATUS_ERROR;
}

feplib_t *OpenEPT_ED_Instance(void)
{
    return &prvLEGACY_INSTANCE;
}

int OpenEPT_ED_Init(void)
{
    return prv_map(feplib_init(&prvLEGACY_INSTANCE, &prvLEGACY_CFG));
}

int OpenEPT_ED_Start(void)
{
    return prv_map(feplib_start(&prvLEGACY_INSTANCE));
}

int OpenEPT_ED_Stop(void)
{
    return prv_map(feplib_stop(&prvLEGACY_INSTANCE));
}

int OpenEPT_ED_SetEPFast(uint8_t *epName, uint32_t epNameSize)
{
    return prv_map(feplib_ep_n(&prvLEGACY_INSTANCE, (const char *)epName, epNameSize));
}

int OpenEPT_ED_Record(void)
{
    return prv_map(feplib_ep_mark(&prvLEGACY_INSTANCE));
}

int OpenEPT_ED_SendEPName(uint8_t *epName, uint32_t epNameSize)
{
    return prv_map(feplib_ep_name(&prvLEGACY_INSTANCE, (const char *)epName, epNameSize));
}

int OpenEPT_ED_SendInfo(const char *message)
{
    return prv_map(feplib_info(&prvLEGACY_INSTANCE, message));
}
