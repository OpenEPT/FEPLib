/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    FreeRTOSConfig.h
 * @brief   FreeRTOS configuration for the FEPLib NUCLEO-L476RG example.
 *
 * Static allocation only (no heap). SysTick is shared with the HAL tick: see
 * SysTick_Handler() in board.c.
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#if !defined(__ASSEMBLER__)
#include <stdint.h>
extern uint32_t SystemCoreClock;
#endif

#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configCPU_CLOCK_HZ                      (SystemCoreClock)
#define configTICK_RATE_HZ                      1000
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configMAX_PRIORITIES                    5
#define configMINIMAL_STACK_SIZE                128
#define configMAX_TASK_NAME_LEN                 16

#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0

#define configUSE_MUTEXES                       1
#define configUSE_TIMERS                        0
#define configUSE_IDLE_HOOK                     1   /* WFI while idle: see board.c */
#define configUSE_TICK_HOOK                     0
#define configCHECK_FOR_STACK_OVERFLOW          2

#define INCLUDE_vTaskDelay                      1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_xTaskGetSchedulerState          1

/* Cortex-M4: 4 priority bits. Interrupts that call FreeRTOS API must be at 5..15. */
#define configPRIO_BITS                                 4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY         15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY    5
#define configKERNEL_INTERRUPT_PRIORITY \
    (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define configASSERT(x)                                                 \
    do                                                                  \
    {                                                                   \
        if ((x) == 0)                                                   \
        {                                                               \
            __asm volatile("cpsid i");                                  \
            for (;;)                                                    \
            {                                                           \
            }                                                           \
        }                                                               \
    } while (0)

/* Route the kernel's handlers into the vector table of startup_stm32l476xx.s. */
#define vPortSVCHandler    SVC_Handler
#define xPortPendSVHandler PendSV_Handler

#endif /* FREERTOS_CONFIG_H */
