#include "library.h"

static IWDG_HandleTypeDef watchdog;
static void (*disable_outputs)(void);

/* The Cortex-M4F port handles SysTick once the scheduler owns its timer. */
extern void xPortSysTickHandler(void);

/* Enter the fatal error handler if a HAL initialization step fails. */
static void check(HAL_StatusTypeDef result) {
    if (result != HAL_OK) {
        Error_Handler();
    }
}

/* Keep all APB timer clocks at 16 MHz: PWM uses 1600 ticks per cycle. */
static void SystemClock_Config(void) {
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_NONE;
    check(HAL_RCC_OscConfig(&osc));
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = clk.APB2CLKDivider = RCC_HCLK_DIV1;
    check(HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_0));
}

/* Set up HAL, the board clock, the console, and the hardware watchdog. */
void Platform_Init(void (*stop_outputs)(void)) {
    disable_outputs = stop_outputs;
    check(HAL_Init());
    SystemClock_Config();
    Console_Init();
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 999;
    check(HAL_IWDG_Init(&watchdog));
}

/* Return the current millisecond HAL tick. */
uint32_t Platform_Now(void) {
    return HAL_GetTick();
}

/* Reload the independent watchdog after an application health check. */
void Platform_RefreshWatchdog(void) {
    HAL_IWDG_Refresh(&watchdog);
}

/* Transfer SysTick ownership from HAL startup to FreeRTOS. */
void Platform_StartScheduler(void) {
    HAL_SuspendTick();
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
    vTaskStartScheduler();
    Error_Handler();
}

/* Advance the HAL tick and the FreeRTOS tick once scheduling starts. */
void SysTick_Handler(void) {
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        xPortSysTickHandler();
    }
}

/* Stop motor outputs when FreeRTOS detects a task stack overflow. */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
    (void)task;
    (void)name;
    Error_Handler();
}

/* Route CPU hard faults through the common motor shutdown handler. */
void HardFault_Handler(void) {
    Error_Handler();
}

/* Route memory management faults through the common motor shutdown handler. */
void MemManage_Handler(void) {
    Error_Handler();
}

/* Route CPU bus faults through the common motor shutdown handler. */
void BusFault_Handler(void) {
    Error_Handler();
}

/* Route CPU usage faults through the common motor shutdown handler. */
void UsageFault_Handler(void) {
    Error_Handler();
}

/* Disable interrupts, shut down motor outputs, and halt execution. */
void Error_Handler(void) {
    __disable_irq();
    if (disable_outputs) {
        disable_outputs();
    }
    while (1) {
    }
}
