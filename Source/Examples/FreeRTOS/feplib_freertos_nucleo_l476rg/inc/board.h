/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    board.h
 * @brief   NUCLEO-L476RG setup for the FEPLib FreeRTOS example.
 *
 * Normal build (real probe):
 *   USART1  Arduino D8 (PA9, TX) / D2 (PA10, RX)  probe link
 *   PA8     Arduino D7                            SYNC
 *   USART2  ST-LINK virtual COM port              status messages
 *
 * Emulator build (-DFEPLIB_EMULATOR=ON):
 *   USART2  ST-LINK virtual COM port              probe link (Scripts/probe_emulator.py)
 *   PA5     green user LED LD2                    SYNC
 */

#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>
#include "stm32l4xx_hal.h"

#if defined(FEPLIB_EXAMPLE_EMULATOR)
#define BOARD_SYNC_PORT GPIOA
#define BOARD_SYNC_PIN  GPIO_PIN_5
#else
#define BOARD_SYNC_PORT GPIOA
#define BOARD_SYNC_PIN  GPIO_PIN_8
#endif

/** UART connected to the probe (or to the PC emulator). */
extern UART_HandleTypeDef board_probe_uart;

/** HAL, 80 MHz system clock, UARTs at 115200 8N1 and the SYNC pin (low). */
void board_init(void);

/** Print on the ST-LINK virtual COM port. Does nothing in the emulator build. */
void board_log(const char *msg);

/** Spin for @p ms milliseconds without giving up the CPU (simulated work). */
void board_busy_wait_ms(uint32_t ms);

/** Stop here: interrupts off, endless loop. */
void board_fatal(void);

#endif /* BOARD_H_ */
