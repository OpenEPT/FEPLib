/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    power_board.c
 * @brief   NUCLEO-L476RG setup for the FEPLib FreeRTOS power phases example.
 */

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "power_board.h"

UART_HandleTypeDef        board_probe_uart;
static UART_HandleTypeDef console_uart;

/* Defined in FreeRTOS portable/GCC/ARM_CM4F/port.c. */
extern void xPortSysTickHandler(void);

/* Flash used by board_flash_work(): the last 32 KB of bank 2 (0x080F8000 to 0x080FFFFF),
 * far above the program image. */
#define FLASH_WORK_FIRST_PAGE 240u /* page number within bank 2 */
#define FLASH_WORK_PAGES      16u
#define FLASH_WORK_BASE       (FLASH_BASE + FLASH_BANK_SIZE + (FLASH_WORK_FIRST_PAGE * FLASH_PAGE_SIZE))

void board_fatal(void)
{
    __disable_irq();
    for (;;)
    {
    }
}

/* 80 MHz from HSI16 through the PLL: 16 MHz / M1 * N10 / R2. Also called after STOP2, which
 * wakes up on HSI16 with the PLL off. */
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

static void output_pin_init(GPIO_TypeDef *port, uint32_t pin)
{
    GPIO_InitTypeDef gpio = {0};

    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
    gpio.Pin   = pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &gpio);
}

/* LPTIM1 counts LSI / 32 = 1 kHz in STOP2; its auto-reload match wakes the core. */
static void lptim_init(void)
{
    RCC->CSR |= RCC_CSR_LSION;
    while ((RCC->CSR & RCC_CSR_LSIRDY) == 0u)
    {
    }

    MODIFY_REG(RCC->CCIPR, RCC_CCIPR_LPTIM1SEL, RCC_CCIPR_LPTIM1SEL_0); /* LSI */
    __HAL_RCC_LPTIM1_CLK_ENABLE();

    LPTIM1->CR   = 0u;                                      /* CFGR and IER: disabled only */
    LPTIM1->CFGR = LPTIM_CFGR_PRESC_2 | LPTIM_CFGR_PRESC_0; /* /32 */
    LPTIM1->IER  = LPTIM_IER_ARRMIE;

    /* Only wakes the core from WFI; never runs with interrupts on (see board_stop2_ms). */
    NVIC_SetPriority(LPTIM1_IRQn, configLIBRARY_LOWEST_INTERRUPT_PRIORITY);
    NVIC_EnableIRQ(LPTIM1_IRQn);
}

void LPTIM1_IRQHandler(void)
{
    LPTIM1->ICR = LPTIM_ICR_ARRMCF;
}

void board_init(void)
{
    (void)HAL_Init();
    clock_init();

    /* A debugger (STM32CubeProgrammer, OpenOCD) may have left debug in low-power modes on,
     * and only a power-on reset clears it. It keeps clocks running in STOP2. */
    DBGMCU->CR &= ~(DBGMCU_CR_DBG_SLEEP | DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY);

    /* Wake up from STOP2 on HSI16, the PLL's source, so clock_init() is quick. */
    __HAL_RCC_WAKEUPSTOP_CLK_CONFIG(RCC_STOP_WAKEUPCLOCK_HSI);

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();
    uart_pins_init(GPIO_PIN_2 | GPIO_PIN_3, GPIO_AF7_USART2);
    uart_init(&console_uart, USART2);

    __HAL_RCC_USART1_CLK_ENABLE();
    uart_pins_init(GPIO_PIN_9 | GPIO_PIN_10, GPIO_AF7_USART1);
    uart_init(&board_probe_uart, USART1);

    output_pin_init(BOARD_SYNC_PORT, BOARD_SYNC_PIN);
    output_pin_init(GPIOA, GPIO_PIN_5); /* LD2 */

    lptim_init();
}

void board_log(const char *msg)
{
    (void)HAL_UART_Transmit(&console_uart, (const uint8_t *)msg, (uint16_t)strlen(msg), 100u);
}

void board_led(int on)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* Interrupts off and no tick pending, so only LPTIM1 (or nothing) ends WFI. */
static void stop2_enter_prepare(void)
{
    vTaskSuspendAll();
    __disable_irq();
    SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
}

void board_stop2_ms(uint32_t ms)
{
    if ((ms == 0u) || (ms > 65535u))
    {
        return;
    }

    stop2_enter_prepare();

    /* ARR can only be written while the timer is enabled. */
    LPTIM1->ICR = LPTIM_ICR_ARRMCF | LPTIM_ICR_ARROKCF;
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);
    LPTIM1->CR  = LPTIM_CR_ENABLE;
    LPTIM1->ARR = ms - 1u;
    while ((LPTIM1->ISR & LPTIM_ISR_ARROK) == 0u)
    {
    }
    LPTIM1->ICR = LPTIM_ICR_ARROKCF;
    LPTIM1->CR |= LPTIM_CR_SNGSTRT;

    /* WFI ends on a pending enabled interrupt even with interrupts off: sleep again until it
     * is LPTIM1's. */
    do
    {
        HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
    } while ((LPTIM1->ISR & LPTIM_ISR_ARRM) == 0u);

    LPTIM1->ICR = LPTIM_ICR_ARRMCF;
    LPTIM1->CR  = 0u;
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);

    clock_init(); /* back to 80 MHz; HAL_RCC_ClockConfig() also restarts SysTick */
    __enable_irq();
    (void)xTaskResumeAll();
}

void board_stop2_forever(void)
{
    stop2_enter_prepare();
    LPTIM1->CR = 0u;
    NVIC_DisableIRQ(LPTIM1_IRQn);
    for (;;)
    {
        HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
    }
}

int board_flash_work(uint32_t pages)
{
    static uint32_t        next;
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t               page_error;
    HAL_StatusTypeDef      st;

    st = HAL_FLASH_Unlock();
    /* A debugger can leave error flags set, and the next erase would then fail. */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    for (uint32_t i = 0u; (st == HAL_OK) && (i < pages); i++)
    {
        const uint32_t page = FLASH_WORK_FIRST_PAGE + next;
        const uint32_t addr = FLASH_WORK_BASE + (next * FLASH_PAGE_SIZE);

        next = (next + 1u) % FLASH_WORK_PAGES;

        erase.TypeErase = FLASH_TYPEERASE_PAGES;
        erase.Banks     = FLASH_BANK_2;
        erase.Page      = page;
        erase.NbPages   = 1u;
        st = HAL_FLASHEx_Erase(&erase, &page_error);

        /* All zeros, so every bit of the page is programmed. */
        for (uint32_t off = 0u; (st == HAL_OK) && (off < FLASH_PAGE_SIZE); off += 8u)
        {
            st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + off, 0u);
        }
    }

    (void)HAL_FLASH_Lock();
    return (int)st;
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

/* Sleep mode (WFI) whenever no task is ready: the 1 ms SysTick wakes the core. */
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
