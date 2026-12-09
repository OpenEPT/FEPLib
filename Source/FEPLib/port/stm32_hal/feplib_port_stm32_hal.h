/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_stm32_hal.h
 * @brief   FEPLib port for any STM32 family using the STM32Cube HAL.
 *
 * Works bare-metal and under FreeRTOS (pair it with port/freertos for thread safety).
 * The UART and the SYNC GPIO are initialized by the application (e.g. CubeMX-generated
 * MX_USARTx_UART_Init / MX_GPIO_Init); this port only uses them.
 *
 * The HAL is pulled in through FEPLIB_STM32_HAL_HEADER, "main.h" by default (CubeMX
 * projects include the family HAL there). Override it if needed, e.g.
 * -DFEPLIB_STM32_HAL_HEADER=\"stm32l4xx_hal.h\".
 *
 * @code
 *   static const feplib_stm32_hal_t fep_hw  = { &huart2, GPIOA, GPIO_PIN_5, 100 };
 *   static const feplib_cfg_t       fep_cfg = { &feplib_port_stm32_hal, (void *)&fep_hw, NULL, NULL };
 * @endcode
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_PORT_STM32_HAL_H_
#define FEPLIB_PORT_STM32_HAL_H_

#ifndef FEPLIB_STM32_HAL_HEADER
#define FEPLIB_STM32_HAL_HEADER "main.h"
#endif
#include FEPLIB_STM32_HAL_HEADER

#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief STM32 HAL port context. */
typedef struct
{
    UART_HandleTypeDef *huart;          /**< Initialized UART connected to the probe */
    GPIO_TypeDef       *sync_port;      /**< SYNC GPIO port, configured as output */
    uint16_t            sync_pin;       /**< SYNC GPIO pin mask (GPIO_PIN_x) */
    uint32_t            tx_timeout_ms;  /**< Transmit timeout; 0 = HAL_MAX_DELAY */
} feplib_stm32_hal_t;

extern const feplib_port_t feplib_port_stm32_hal;

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_STM32_HAL_H_ */
