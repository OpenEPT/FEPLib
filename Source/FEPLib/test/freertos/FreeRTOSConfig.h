/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    FreeRTOSConfig.h
 * @brief   Minimal FreeRTOS configuration used only to compile-check port/freertos
 *          (Scripts/check_cross_compile.sh). Not for use in an application.
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configUSE_PREEMPTION                    1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configCPU_CLOCK_HZ                      64000000
#define configTICK_RATE_HZ                      1000
#define configMAX_PRIORITIES                    5
#define configMINIMAL_STACK_SIZE                128
#define configTOTAL_HEAP_SIZE                   4096
#define configMAX_TASK_NAME_LEN                 16
#define configUSE_16_BIT_TICKS                  0
#define configUSE_MUTEXES                       1
#define INCLUDE_xTaskGetSchedulerState          1

#ifndef configSUPPORT_STATIC_ALLOCATION
#define configSUPPORT_STATIC_ALLOCATION         1
#endif
#define configSUPPORT_DYNAMIC_ALLOCATION        1

#define configPRIO_BITS                         4
#define configKERNEL_INTERRUPT_PRIORITY         (15 << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (5 << (8 - configPRIO_BITS))

#endif /* FREERTOS_CONFIG_H */
