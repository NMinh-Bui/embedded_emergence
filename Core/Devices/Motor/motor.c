#include "library.h"

/* Alternate-function pin: one physical Nucleo GPIO in the wiring manifest. */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
    uint32_t alternate;
} MotorPin;

typedef struct {
    TIM_HandleTypeDef *pwm;
    uint32_t channel;
    TIM_HandleTypeDef *encoder;
    unsigned counter_bits;
    GPIO_TypeDef *in1_port, *in2_port;
    uint16_t in1_pin, in2_pin;
    MotorPin pwm_pin, encoder_a_pin, encoder_b_pin;
} MotorHardware;

typedef struct {
    MotorId motor;
    MotorControlCycle cycle;
    TickType_t period;
    StaticTask_t task;
    StackType_t stack[MOTOR_WORKER_STACK_WORDS];
} MotorWorker;

static MotorWorker workers[MOTOR_COUNT];

TIM_HandleTypeDef htim1, htim2, htim3, htim4, htim5, htim8;
TIM_HandleTypeDef htim10, htim11, htim12, htim13, htim14;

/* Stop the system if HAL rejects a motor initialization step. */
static void Motor_CheckHalStatus(HAL_StatusTypeDef result) {
    if (result != HAL_OK) {
        Error_Handler();
    }
}

/* Six independent quadrature counters receive direct encoder A/B signals. */
static void Motor_InitEncoderTimer(TIM_HandleTypeDef *timer, TIM_TypeDef *instance, uint32_t period) {
    TIM_Encoder_InitTypeDef encoder_config = {0};
    timer->Instance = instance;
    timer->Init.Prescaler = 0;
    timer->Init.CounterMode = TIM_COUNTERMODE_UP;
    timer->Init.Period = period;
    timer->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    timer->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    encoder_config.EncoderMode = TIM_ENCODERMODE_TI12;
    encoder_config.IC1Polarity = encoder_config.IC2Polarity = TIM_ICPOLARITY_RISING;
    encoder_config.IC1Selection = encoder_config.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    encoder_config.IC1Prescaler = encoder_config.IC2Prescaler = TIM_ICPSC_DIV1;
    encoder_config.IC1Filter = encoder_config.IC2Filter = MOTOR_ENCODER_FILTER;
    Motor_CheckHalStatus(HAL_TIM_Encoder_Init(timer, &encoder_config));
}

/* 10 kHz PWM starts at 0% duty; the application starts the channels. */
static void Motor_InitPwmTimer(TIM_HandleTypeDef *timer, TIM_TypeDef *instance, int channels) {
    TIM_OC_InitTypeDef pwm_config = {0};
    timer->Instance = instance;
    timer->Init.Prescaler = 0;
    timer->Init.CounterMode = TIM_COUNTERMODE_UP;
    timer->Init.Period = MOTOR_PWM_PERIOD_TICKS - 1U;
    timer->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    timer->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    Motor_CheckHalStatus(HAL_TIM_PWM_Init(timer));
    pwm_config.OCMode = TIM_OCMODE_PWM1;
    pwm_config.Pulse = 0;
    pwm_config.OCPolarity = TIM_OCPOLARITY_HIGH;
    pwm_config.OCFastMode = TIM_OCFAST_DISABLE;
    Motor_CheckHalStatus(HAL_TIM_PWM_ConfigChannel(timer, &pwm_config, TIM_CHANNEL_1));
    if (channels == 2) {
        Motor_CheckHalStatus(HAL_TIM_PWM_ConfigChannel(timer, &pwm_config, TIM_CHANNEL_2));
    }
}

/* Enable the timer clocks and initialize the mapped encoder and PWM channels. */
static void Motor_InitTimers(void) {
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

    Motor_InitEncoderTimer(&htim1, TIM1, 65535);
    Motor_InitEncoderTimer(&htim2, TIM2, 0xffffffffU);
    Motor_InitEncoderTimer(&htim3, TIM3, 65535);
    Motor_InitEncoderTimer(&htim4, TIM4, 65535);
    Motor_InitEncoderTimer(&htim5, TIM5, 0xffffffffU);
    Motor_InitEncoderTimer(&htim8, TIM8, 65535);

    Motor_InitPwmTimer(&htim10, TIM10, 1);
    Motor_InitPwmTimer(&htim11, TIM11, 1);
    Motor_InitPwmTimer(&htim12, TIM12, 2);
    Motor_InitPwmTimer(&htim13, TIM13, 1);
    Motor_InitPwmTimer(&htim14, TIM14, 1);
}

/* Direct PWM/direction signals: no control buffer ICs.
 * Encoder A/B connect directly to 5 V-tolerant FT/FTf timer pins.
 * USB must power Nucleo before encoder power; turn encoder power off before reset.
 * See docs/WIRING_DIRECT_CONTROL_EN.md and docs/wire_manifest.json.
 * Verify driver input current and logic levels on the actual hardware.
 */
_Static_assert(MOTOR_TIMER_CLOCK_HZ % MOTOR_PWM_FREQUENCY_HZ == 0U,
               "PWM period must contain a whole number of timer ticks");
_Static_assert(MOTOR_PWM_PERIOD_TICKS <= 65536U, "PWM period exceeds 16-bit timer");

_Static_assert(MOTOR_ENCODER_INPUT_PULL == GPIO_NOPULL,
               "Direct 5 V encoder inputs must not enable internal pulls");

static const MotorHardware motor_hw[MOTOR_COUNT] = {
    /* M1: DR1/A; PWM PB14; direction PC0/PC1; encoder A/B -> PA15/PB3. */
    {
        .pwm = &htim12, .channel = TIM_CHANNEL_1,
        .encoder = &htim2, .counter_bits = 32,
        .in1_port = GPIOC, .in2_port = GPIOC,
        .in1_pin = GPIO_PIN_0, .in2_pin = GPIO_PIN_1,
        .pwm_pin = {GPIOB, GPIO_PIN_14, GPIO_AF9_TIM12},
        .encoder_a_pin = {GPIOA, GPIO_PIN_15, GPIO_AF1_TIM2},
        .encoder_b_pin = {GPIOB, GPIO_PIN_3, GPIO_AF1_TIM2}
    },
    /* M2: DR1/B; PWM PB15; direction PC2/PC3; encoder A/B -> PB4/PB5. */
    {
        .pwm = &htim12, .channel = TIM_CHANNEL_2,
        .encoder = &htim3, .counter_bits = 16,
        .in1_port = GPIOC, .in2_port = GPIOC,
        .in1_pin = GPIO_PIN_2, .in2_pin = GPIO_PIN_3,
        .pwm_pin = {GPIOB, GPIO_PIN_15, GPIO_AF9_TIM12},
        .encoder_a_pin = {GPIOB, GPIO_PIN_4, GPIO_AF2_TIM3},
        .encoder_b_pin = {GPIOB, GPIO_PIN_5, GPIO_AF2_TIM3}
    },
    /* M3: DR2/A; PWM PB8; direction PC4/PC5; encoder A/B -> PB6/PB7. */
    {
        .pwm = &htim10, .channel = TIM_CHANNEL_1,
        .encoder = &htim4, .counter_bits = 16,
        .in1_port = GPIOC, .in2_port = GPIOC,
        .in1_pin = GPIO_PIN_4, .in2_pin = GPIO_PIN_5,
        .pwm_pin = {GPIOB, GPIO_PIN_8, GPIO_AF3_TIM10},
        .encoder_a_pin = {GPIOB, GPIO_PIN_6, GPIO_AF2_TIM4},
        .encoder_b_pin = {GPIOB, GPIO_PIN_7, GPIO_AF2_TIM4}
    },
    /* M4: DR2/B; PWM PB9; direction PC10/PC11; encoder A/B -> PA0/PA1. */
    {
        .pwm = &htim11, .channel = TIM_CHANNEL_1,
        .encoder = &htim5, .counter_bits = 32,
        .in1_port = GPIOC, .in2_port = GPIOC,
        .in1_pin = GPIO_PIN_10, .in2_pin = GPIO_PIN_11,
        .pwm_pin = {GPIOB, GPIO_PIN_9, GPIO_AF3_TIM11},
        .encoder_a_pin = {GPIOA, GPIO_PIN_0, GPIO_AF2_TIM5},
        .encoder_b_pin = {GPIOA, GPIO_PIN_1, GPIO_AF2_TIM5}
    },
    /* M5: DR3/A; PWM PA6; direction PC12/PD2; encoder A/B -> PA8/PA9. */
    {
        .pwm = &htim13, .channel = TIM_CHANNEL_1,
        .encoder = &htim1, .counter_bits = 16,
        .in1_port = GPIOC, .in2_port = GPIOD,
        .in1_pin = GPIO_PIN_12, .in2_pin = GPIO_PIN_2,
        .pwm_pin = {GPIOA, GPIO_PIN_6, GPIO_AF9_TIM13},
        .encoder_a_pin = {GPIOA, GPIO_PIN_8, GPIO_AF1_TIM1},
        .encoder_b_pin = {GPIOA, GPIO_PIN_9, GPIO_AF1_TIM1}
    },
    /* M6: DR3/B; PWM PA7; direction PB0/PB1; encoder A/B -> PC6/PC7. */
    {
        .pwm = &htim14, .channel = TIM_CHANNEL_1,
        .encoder = &htim8, .counter_bits = 16,
        .in1_port = GPIOB, .in2_port = GPIOB,
        .in1_pin = GPIO_PIN_0, .in2_pin = GPIO_PIN_1,
        .pwm_pin = {GPIOA, GPIO_PIN_7, GPIO_AF9_TIM14},
        .encoder_a_pin = {GPIOC, GPIO_PIN_6, GPIO_AF3_TIM8},
        .encoder_b_pin = {GPIOC, GPIO_PIN_7, GPIO_AF3_TIM8}
    },
};

/* Route a motor pin to its timer alternate function. */
static void Motor_ConfigureAlternatePin(const MotorPin *pin, uint32_t pull) {
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pin->pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = pull;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = pin->alternate;
    HAL_GPIO_Init(pin->port, &gpio);
}

/* Configure direction, PWM, and encoder pins for the selected mode. */
static void Motor_InitGpio(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    /* Clear motor outputs before configuring the driver pins. */
    Motor_OutputsOff();
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        const MotorHardware *hardware = &motor_hw[i];
        GPIO_InitTypeDef gpio = {0};
#if APP_DRY_RUN
        /* Hold direction and PWM pins as inputs during simulated control. */
        gpio.Mode = GPIO_MODE_INPUT;
#else
        gpio.Mode = GPIO_MODE_OUTPUT_PP;
#endif
        gpio.Pull = GPIO_PULLDOWN;
        gpio.Speed = GPIO_SPEED_FREQ_HIGH;
        gpio.Pin = hardware->in1_pin;
        HAL_GPIO_Init(hardware->in1_port, &gpio);
        gpio.Pin = hardware->in2_pin;
        HAL_GPIO_Init(hardware->in2_port, &gpio);
#if APP_DRY_RUN
        gpio.Pin = hardware->pwm_pin.pin;
        HAL_GPIO_Init(hardware->pwm_pin.port, &gpio);
#else
        Motor_ConfigureAlternatePin(&hardware->pwm_pin, GPIO_PULLDOWN);
#endif
        /* Direct encoder A/B: FT/FTf input paths, no analog mode or pull resistors. */
        Motor_ConfigureAlternatePin(&hardware->encoder_a_pin, MOTOR_ENCODER_INPUT_PULL);
        Motor_ConfigureAlternatePin(&hardware->encoder_b_pin, MOTOR_ENCODER_INPUT_PULL);
    }
}

/* Clear all PWM compare registers and drive the enabled direction outputs low. */
void Motor_OutputsOff(void) {
#if !APP_DRY_RUN
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        const MotorHardware *hardware = &motor_hw[i];
        HAL_GPIO_WritePin(hardware->in1_port, hardware->in1_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(hardware->in2_port, hardware->in2_pin, GPIO_PIN_RESET);
    }
    /* Use peripheral addresses: timer handles may not be initialized yet. */
    TIM10->CCR1 = TIM11->CCR1 = TIM12->CCR1 = TIM12->CCR2 = TIM13->CCR1 = TIM14->CCR1 = 0;
#endif
}

/* Initialize motor pin routing followed by the timer peripherals. */
void Motor_Init(void) {
    Motor_InitGpio();
    Motor_InitTimers();
}

/* Start physical timers when the motor controller uses real I/O. */
bool Motor_Start(MotorId motor) {
#if APP_DRY_RUN
    (void)motor;
    return true;
#else
    const MotorHardware *hardware = &motor_hw[motor];
    return HAL_TIM_PWM_Start(hardware->pwm, hardware->channel) == HAL_OK &&
           HAL_TIM_Encoder_Start(hardware->encoder, TIM_CHANNEL_ALL) == HAL_OK;
#endif
}

/* Apply the PWM compare value through the selected motor I/O. */
void Motor_WritePwm(MotorId motor, uint32_t compare) {
#if APP_DRY_RUN
    MotorSim_SetPwm(motor, compare);
#else
    const MotorHardware *hardware = &motor_hw[motor];
    __HAL_TIM_SET_COMPARE(hardware->pwm, hardware->channel, compare);
#endif
}

/* Apply forward, reverse, or idle direction to the selected driver channel. */
void Motor_WriteDirection(MotorId motor, int direction) {
#if APP_DRY_RUN
    MotorSim_SetDirection(motor, direction);
#else
    const MotorHardware *hardware = &motor_hw[motor];
    HAL_GPIO_WritePin(hardware->in1_port, hardware->in1_pin, direction > 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(hardware->in2_port, hardware->in2_pin, direction < 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

/* Read the selected encoder source at the configured counter width. */
uint32_t Motor_ReadEncoder(MotorId motor) {
#if APP_DRY_RUN
    uint32_t count = MotorSim_ReadCount(motor);
    return motor_hw[motor].counter_bits == 16U ? (uint16_t)count : count;
#else
    return __HAL_TIM_GET_COUNTER(motor_hw[motor].encoder);
#endif
}

/* Return the width of the selected encoder counter. */
unsigned Motor_CounterBits(MotorId motor) {
    return motor_hw[motor].counter_bits;
}

/* Run the motor cycle on a fixed schedule and resynchronize after an overrun. */
static void Motor_WorkerTask(void *argument) {
    const MotorWorker *worker = argument;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        worker->cycle(worker->motor);
        if (xTaskDelayUntil(&wake, worker->period) == pdFALSE) {
            wake = xTaskGetTickCount();
        }
    }
}

/* Allocate one static task and stack for the given motor. */
void Motor_CreateWorker(MotorId motor, const char *name, unsigned priority,
                        uint32_t period_ms, MotorControlCycle cycle) {
    TickType_t period = pdMS_TO_TICKS(period_ms);
    configASSERT((unsigned)motor < MOTOR_COUNT && cycle != NULL && period != 0);
    configASSERT(priority < configMAX_PRIORITIES);
    MotorWorker *worker = &workers[motor];
    configASSERT(worker->cycle == NULL);
    worker->motor = motor;
    worker->cycle = cycle;
    worker->period = period;
    TaskHandle_t task = xTaskCreateStatic(Motor_WorkerTask, name, MOTOR_WORKER_STACK_WORDS,
                                         worker, priority, worker->stack, &worker->task);
    configASSERT(task != NULL);
}
