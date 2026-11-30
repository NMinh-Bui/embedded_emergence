#ifndef MOTOR_HW_H
#define MOTOR_HW_H
#include "stm32f4xx_hal.h"
#define MOTOR_COUNT 6

/* 1: log motor requests with driver pins held as inputs. 0: drive the hardware. */
#define MOTOR_DRY_RUN 1

/* HSI/APB timer clock and PWM settings used by the English wiring sheets. */
#define MOTOR_TIMER_CLOCK_HZ 16000000U
#define MOTOR_PWM_FREQUENCY_HZ 10000U
#define MOTOR_PWM_PERIOD_TICKS (MOTOR_TIMER_CLOCK_HZ / MOTOR_PWM_FREQUENCY_HZ)
#define MOTOR_ENCODER_FILTER 6U

/* Direct 5 V encoder signals require FT/FTf digital inputs with no pulls. */
#define MOTOR_ENCODER_INPUT_PULL GPIO_NOPULL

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

/* This table is shared by GPIO initialization and the six motor controllers. */
extern const MotorHardware motor_hw[MOTOR_COUNT];
extern TIM_HandleTypeDef htim1, htim2, htim3, htim4, htim5, htim8;
extern TIM_HandleTypeDef htim10, htim11, htim12, htim13, htim14;
void Board_InitMotorGPIO(void);
void Board_OutputsOff(void);
#endif
