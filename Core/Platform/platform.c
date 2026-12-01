#include "library.h"

static IWDG_HandleTypeDef watchdog;
static void (*disable_outputs)(void);

/* The Cortex-M4F port handles SysTick once the scheduler owns its timer. */
extern void xPortSysTickHandler(void);

/* Enter the fatal error handler if a HAL initialization step fails. */
static void Platform_CheckHalStatus(HAL_StatusTypeDef result) {
    if (result != HAL_OK) {
        Error_Handler();
    }
}

/* Keep all APB timer clocks at 16 MHz: PWM uses 1600 ticks per cycle. */
static void Platform_ConfigureSystemClock(void) {
    RCC_OscInitTypeDef oscillator_config = {0};
    RCC_ClkInitTypeDef clock_config = {0};
    oscillator_config.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    oscillator_config.HSIState = RCC_HSI_ON;
    oscillator_config.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    oscillator_config.PLL.PLLState = RCC_PLL_NONE;
    Platform_CheckHalStatus(HAL_RCC_OscConfig(&oscillator_config));
    clock_config.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clock_config.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    clock_config.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clock_config.APB1CLKDivider = clock_config.APB2CLKDivider = RCC_HCLK_DIV1;
    Platform_CheckHalStatus(HAL_RCC_ClockConfig(&clock_config, FLASH_LATENCY_0));
}

/* Set up HAL, the board clock, the console, and the hardware watchdog. */
void Platform_Init(void (*stop_outputs)(void)) {
    disable_outputs = stop_outputs;
    Platform_CheckHalStatus(HAL_Init());
    Platform_ConfigureSystemClock();
    Console_Init();
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 999;
    Platform_CheckHalStatus(HAL_IWDG_Init(&watchdog));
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
