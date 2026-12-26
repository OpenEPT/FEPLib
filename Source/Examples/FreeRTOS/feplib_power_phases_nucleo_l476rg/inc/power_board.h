/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    power_board.h
 * @brief   NUCLEO-L476RG setup for the FEPLib FreeRTOS power phases example.
 *
 *   USART1  Arduino D8 (PA9, TX) / D2 (PA10, RX)  probe link
 *   PA8     Arduino D7                            SYNC
 *   PA5     green user LED LD2                    load of the LED phase
 *   USART2  ST-LINK virtual COM port              status messages
 *   LPTIM1  on LSI (32 kHz)                       wake-up from STOP2
 */

#ifndef POWER_BOARD_H_
#define POWER_BOARD_H_

#include <stdint.h>
#include "stm32l4xx_hal.h"

#define BOARD_SYNC_PORT GPIOA
#define BOARD_SYNC_PIN  GPIO_PIN_8

/** UART connected to the probe. */
extern UART_HandleTypeDef board_probe_uart;

/** HAL, 80 MHz system clock, UARTs at 115200 8N1, SYNC pin (low), LED (off), LPTIM1. */
void board_init(void);

/** Print on the ST-LINK virtual COM port. */
void board_log(const char *msg);

/** Turn LD2 on or off. */
void board_led(int on);

/** Deep sleep (STOP2) for @p ms milliseconds (1 to 65535), then back to 80 MHz.
 *  Call from a task: the scheduler is suspended meanwhile and the RTOS tick does not count
 *  the time spent in STOP2. */
void board_stop2_ms(uint32_t ms);

/** STOP2 with no wake-up source: stays there until reset. */
void board_stop2_forever(void);

/** Erase and program (with zeros) @p pages 2 KB pages at the end of flash bank 2, moving on
 *  to the next pages on every call. Returns 0 or a HAL status. */
int board_flash_work(uint32_t pages);

/** Stop here: interrupts off, endless loop. */
void board_fatal(void);

#endif /* POWER_BOARD_H_ */
