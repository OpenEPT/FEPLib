/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    board.c
 * @brief   NUCLEO-L476RG setup for the FEPLib FreeRTOS example.
 */

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "board.h"

UART_HandleTypeDef board_probe_uart;

#if !defined(FEPLIB_EXAMPLE_EMULATOR)
static UART_HandleTypeDef console_uart;
#endif

/* Defined in FreeRTOS portable/GCC/ARM_CM4F/port.c. */
extern void xPortSysTickHandler(void);

void board_fatal(void)
{
    __disable_irq();
    for (;;)
    {
    }
}

/* 80 MHz from HSI16 through the PLL: 16 MHz / M1 * N10 / R2. */
static void clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
    {
        board_fatal();
    }

    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = 1;
    osc.PLL.PLLN            = 10;
    osc.PLL.PLLP            = RCC_PLLP_DIV7;
    osc.PLL.PLLQ            = RCC_PLLQ_DIV2;
    osc.PLL.PLLR            = RCC_PLLR_DIV2;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
    {
        board_fatal();
    }

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                         RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK)
    {
        board_fatal();
    }
}

static void uart_pins_init(uint32_t pins, uint8_t alternate)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin       = pins;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = alternate;
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void uart_init(UART_HandleTypeDef *huart, USART_TypeDef *instance)
{
    huart->Instance                    = instance;
    huart->Init.BaudRate               = 115200;
    huart->Init.WordLength             = UART_WORDLENGTH_8B;
    huart->Init.StopBits               = UART_STOPBITS_1;
    huart->Init.Parity                 = UART_PARITY_NONE;
    huart->Init.Mode                   = UART_MODE_TX_RX;
    huart->Init.HwFlowCtl              = UART_HWCONTROL_NONE;
    huart->Init.OverSampling           = UART_OVERSAMPLING_16;
    huart->Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
    huart->AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    if (HAL_UART_Init(huart) != HAL_OK)
    {
        board_fatal();
    }
}

void board_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    (void)HAL_Init();
    clock_init();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();
    uart_pins_init(GPIO_PIN_2 | GPIO_PIN_3, GPIO_AF7_USART2);

#if defined(FEPLIB_EXAMPLE_EMULATOR)
    uart_init(&board_probe_uart, USART2);
#else
    uart_init(&console_uart, USART2);

    __HAL_RCC_USART1_CLK_ENABLE();
    uart_pins_init(GPIO_PIN_9 | GPIO_PIN_10, GPIO_AF7_USART1);
    uart_init(&board_probe_uart, USART1);
#endif

    HAL_GPIO_WritePin(BOARD_SYNC_PORT, BOARD_SYNC_PIN, GPIO_PIN_RESET);
    gpio.Pin   = BOARD_SYNC_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(BOARD_SYNC_PORT, &gpio);
}

void board_log(const char *msg)
{
#if defined(FEPLIB_EXAMPLE_EMULATOR)
    (void)msg;
#else
    (void)HAL_UART_Transmit(&console_uart, (const uint8_t *)msg, (uint16_t)strlen(msg), 100u);
#endif
}

void board_busy_wait_ms(uint32_t ms)
{
    const uint32_t start = HAL_GetTick();

    while ((HAL_GetTick() - start) < ms)
    {
    }
}

/* SysTick drives both the HAL time base (UART timeouts, HAL_GetTick) and, once the
 * scheduler runs, the FreeRTOS tick. Both run at 1 kHz. */
void SysTick_Handler(void)
{
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        xPortSysTickHandler();
    }
}

/* Sleep until the next interrupt (at the latest the 1 ms SysTick) whenever no task is ready.
 * Without this the idle task spins at 80 MHz, and the probe measures about the same current
 * in the idle and busy windows. Tickless idle with STOP mode would save more, but needs
 * SysTick and clock handling after wake-up. */
void vApplicationIdleHook(void)
{
    __WFI();
}

/* Static allocation only: the idle task's memory comes from here. */
void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *stack_size)
{
    static StaticTask_t idle_tcb;
    static StackType_t  idle_stack[configMINIMAL_STACK_SIZE];

    *tcb        = &idle_tcb;
    *stack      = idle_stack;
    *stack_size = configMINIMAL_STACK_SIZE;
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    board_fatal();
}
