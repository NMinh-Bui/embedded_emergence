#include "motor_hw.h"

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

const MotorHardware motor_hw[MOTOR_COUNT] = {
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

static void alternate_pin(const MotorPin *pin, uint32_t pull) {
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pin->pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = pull;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = pin->alternate;
    HAL_GPIO_Init(pin->port, &gpio);
}

void Board_InitMotorGPIO(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    /* Clear motor outputs before configuring the driver pins. */
    Board_OutputsOff();
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        const MotorHardware *h = &motor_hw[i];
        GPIO_InitTypeDef gpio = {0};
#if MOTOR_DRY_RUN
        /* Leave direction and PWM pins as inputs while the timers run internally. */
        gpio.Mode = GPIO_MODE_INPUT;
#else
        gpio.Mode = GPIO_MODE_OUTPUT_PP;
#endif
        gpio.Pull = GPIO_PULLDOWN;
        gpio.Speed = GPIO_SPEED_FREQ_HIGH;
        gpio.Pin = h->in1_pin;
        HAL_GPIO_Init(h->in1_port, &gpio);
        gpio.Pin = h->in2_pin;
        HAL_GPIO_Init(h->in2_port, &gpio);
#if MOTOR_DRY_RUN
        gpio.Pin = h->pwm_pin.pin;
        HAL_GPIO_Init(h->pwm_pin.port, &gpio);
#else
        alternate_pin(&h->pwm_pin, GPIO_PULLDOWN);
#endif
        /* Direct encoder A/B: FT/FTf input paths, no analog mode or pull resistors. */
        alternate_pin(&h->encoder_a_pin, MOTOR_ENCODER_INPUT_PULL);
        alternate_pin(&h->encoder_b_pin, MOTOR_ENCODER_INPUT_PULL);
    }
}

void Board_OutputsOff(void) {
#if !MOTOR_DRY_RUN
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        const MotorHardware *h = &motor_hw[i];
        HAL_GPIO_WritePin(h->in1_port, h->in1_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(h->in2_port, h->in2_pin, GPIO_PIN_RESET);
    }
#endif
    /* Use peripheral addresses: timer handles may not be initialized yet. */
    TIM10->CCR1 = TIM11->CCR1 = TIM12->CCR1 = TIM12->CCR2 = TIM13->CCR1 = TIM14->CCR1 = 0;
}
