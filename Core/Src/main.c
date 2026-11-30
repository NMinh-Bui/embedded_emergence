/* NUCLEO-F446RE: 3 DRI0041 drivers, 6 FIT0185 motors, 6 hardware encoders. */
#include "app.h"
#include "motor_hw.h"

TIM_HandleTypeDef htim1, htim2, htim3, htim4, htim5, htim8;
TIM_HandleTypeDef htim10, htim11, htim12, htim13, htim14;
UART_HandleTypeDef huart2;
IWDG_HandleTypeDef hiwdg;
void Error_Handler(void);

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

/* Six independent quadrature counters receive direct encoder A/B signals. */
static void enc_init(TIM_HandleTypeDef *h, TIM_TypeDef *instance, uint32_t period) {
    TIM_Encoder_InitTypeDef e = {0};
    h->Instance = instance;
    h->Init.Prescaler = 0;
    h->Init.CounterMode = TIM_COUNTERMODE_UP;
    h->Init.Period = period;
    h->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    h->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    e.EncoderMode = TIM_ENCODERMODE_TI12;
    e.IC1Polarity = e.IC2Polarity = TIM_ICPOLARITY_RISING;
    e.IC1Selection = e.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    e.IC1Prescaler = e.IC2Prescaler = TIM_ICPSC_DIV1;
    e.IC1Filter = e.IC2Filter = MOTOR_ENCODER_FILTER;
    check(HAL_TIM_Encoder_Init(h, &e));
}

/* 10 kHz PWM starts at 0% duty; the application starts the channels. */
static void pwm_init(TIM_HandleTypeDef *h, TIM_TypeDef *instance, int channels) {
    TIM_OC_InitTypeDef p = {0};
    h->Instance = instance;
    h->Init.Prescaler = 0;
    h->Init.CounterMode = TIM_COUNTERMODE_UP;
    h->Init.Period = MOTOR_PWM_PERIOD_TICKS - 1U;
    h->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    h->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    check(HAL_TIM_PWM_Init(h));
    p.OCMode = TIM_OCMODE_PWM1;
    p.Pulse = 0;
    p.OCPolarity = TIM_OCPOLARITY_HIGH;
    p.OCFastMode = TIM_OCFAST_DISABLE;
    check(HAL_TIM_PWM_ConfigChannel(h, &p, TIM_CHANNEL_1));
    if (channels == 2) {
        check(HAL_TIM_PWM_ConfigChannel(h, &p, TIM_CHANNEL_2));
    }
}

static void Timers_Init(void) {
    __HAL_RCC_TIM1_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_TIM3_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();
    __HAL_RCC_TIM5_CLK_ENABLE();
    __HAL_RCC_TIM8_CLK_ENABLE();
    __HAL_RCC_TIM10_CLK_ENABLE();
    __HAL_RCC_TIM11_CLK_ENABLE();
    __HAL_RCC_TIM12_CLK_ENABLE();
    __HAL_RCC_TIM13_CLK_ENABLE();
    __HAL_RCC_TIM14_CLK_ENABLE();

    enc_init(&htim1, TIM1, 65535);
    enc_init(&htim2, TIM2, 0xffffffffU);
    enc_init(&htim3, TIM3, 65535);
    enc_init(&htim4, TIM4, 65535);
    enc_init(&htim5, TIM5, 0xffffffffU);
    enc_init(&htim8, TIM8, 65535);

    pwm_init(&htim10, TIM10, 1);
    pwm_init(&htim11, TIM11, 1);
    pwm_init(&htim12, TIM12, 2);
    pwm_init(&htim13, TIM13, 1);
    pwm_init(&htim14, TIM14, 1);
}

static void USART2_Init(void) {
    /* PA2/PA3 connect USART2 to the on-board ST-LINK virtual COM port. */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    __HAL_RCC_USART2_CLK_ENABLE();
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    check(HAL_UART_Init(&huart2));
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    Board_InitMotorGPIO();
    Timers_Init();
    USART2_Init();
    hiwdg.Instance = IWDG;
    hiwdg.Init.Prescaler = IWDG_PRESCALER_64;
    hiwdg.Init.Reload = 999;
    check(HAL_IWDG_Init(&hiwdg));
    App_Init();
    while (1) {
        App_Poll();
        HAL_IWDG_Refresh(&hiwdg);
    }
}

void SysTick_Handler(void) {
    HAL_IncTick();
}

void USART2_IRQHandler(void) {
    HAL_UART_IRQHandler(&huart2);
}

void HardFault_Handler(void) {
    Error_Handler();
}

void MemManage_Handler(void) {
    Error_Handler();
}

void BusFault_Handler(void) {
    Error_Handler();
}

void UsageFault_Handler(void) {
    Error_Handler();
}

void Error_Handler(void) {
    Board_OutputsOff();
    __disable_irq();
    while (1) {
    }
}
