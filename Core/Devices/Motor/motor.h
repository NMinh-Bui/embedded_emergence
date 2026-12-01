#ifndef MOTOR_H
#define MOTOR_H

typedef enum {
    MOTOR_M1,
    MOTOR_M2,
    MOTOR_M3,
    MOTOR_M4,
    MOTOR_M5,
    MOTOR_M6,
    MOTOR_COUNT
} MotorId;

typedef void (*MotorControlCycle)(MotorId motor);

/* HSI/APB timer clock and PWM settings used by the English wiring sheets. */
#define MOTOR_TIMER_CLOCK_HZ 16000000U
#define MOTOR_PWM_FREQUENCY_HZ 10000U
#define MOTOR_NOMINAL_OUTPUT_RPM 83U
#define MOTOR_PWM_PERIOD_TICKS (MOTOR_TIMER_CLOCK_HZ / MOTOR_PWM_FREQUENCY_HZ)
#define MOTOR_ENCODER_FILTER 6U

/* Direct 5 V encoder signals require FT/FTf digital inputs with no pulls. */
#define MOTOR_ENCODER_INPUT_PULL GPIO_NOPULL

/* Set up the motor pins and timers. */
void Motor_Init(void);
/* Start the PWM channel and encoder counter for one motor. */
bool Motor_Start(MotorId motor);
/* Apply a PWM compare value for one motor. */
void Motor_WritePwm(MotorId motor, uint32_t compare);
/* Set a motor's direction from a signed direction. */
void Motor_WriteDirection(MotorId motor, int direction);
/* Read the current hardware or simulated quadrature counter. */
uint32_t Motor_ReadEncoder(MotorId motor);
/* Return the counter width in bits for rollover handling. */
unsigned Motor_CounterBits(MotorId motor);
/* Clear every motor output, including during early startup or a fault. */
void Motor_OutputsOff(void);
/* Create the periodic worker that runs the supplied cycle for one motor. */
void Motor_CreateWorker(MotorId motor, const char *name, unsigned priority,
                        uint32_t period_ms, MotorControlCycle cycle);

#endif
