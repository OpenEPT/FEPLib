/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_stm32_hal.c
 * @brief   FEPLib port for any STM32 family using the STM32Cube HAL (polling mode).
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include "feplib_port_stm32_hal.h"

static feplib_status_t prv_init(void *ctx)
{
    const feplib_stm32_hal_t *hw = (const feplib_stm32_hal_t *)ctx;
    if ((hw == NULL) || (hw->huart == NULL) || (hw->sync_port == NULL))
    {
        return FEPLIB_ERR_PARAM;
    }
    return FEPLIB_OK;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    const feplib_stm32_hal_t *hw      = (const feplib_stm32_hal_t *)ctx;
    uint32_t                  timeout = (hw->tx_timeout_ms != 0u) ? hw->tx_timeout_ms : HAL_MAX_DELAY;

    return (HAL_UART_Transmit(hw->huart, (uint8_t *)data, (uint16_t)len, timeout) == HAL_OK) ?
           FEPLIB_OK : FEPLIB_ERR_IO;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    const feplib_stm32_hal_t *hw = (const feplib_stm32_hal_t *)ctx;
    HAL_StatusTypeDef         st;

    /* An overrun left over from bytes nobody read (e.g. an old "OK\r") blocks reception. */
    __HAL_UART_CLEAR_OREFLAG(hw->huart);

    st = HAL_UART_Receive(hw->huart, byte, 1u, timeout_ms);
    if (st == HAL_OK)
    {
        return FEPLIB_OK;
    }
    return (st == HAL_TIMEOUT) ? FEPLIB_ERR_TIMEOUT : FEPLIB_ERR_IO;
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    const feplib_stm32_hal_t *hw = (const feplib_stm32_hal_t *)ctx;
    HAL_GPIO_WritePin(hw->sync_port, hw->sync_pin, (level != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return FEPLIB_OK;
}

const feplib_port_t feplib_port_stm32_hal = { prv_init, prv_write, prv_read, prv_sync_set };
