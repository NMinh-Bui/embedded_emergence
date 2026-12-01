#include "library.h"

#if APP_DRY_RUN

/* Use a linear, unloaded model of the 83 RPM gearbox output shaft. */
#define SIMULATED_COUNT_DIVISOR ((uint64_t)MOTOR_PWM_PERIOD_TICKS * 60000U)

typedef struct {
    uint32_t tick;
    uint32_t count;
    uint32_t compare;
    uint64_t remainder;
    uint16_t counts_per_rev;
    int polarity;
    int direction;
} SimulatedMotor;

static SimulatedMotor simulated_motors[MOTOR_COUNT];

/* Integrate the last PWM and direction command up to the current time. */
static void MotorSim_AdvanceCount(SimulatedMotor *motor) {
    uint32_t now = Platform_Now();
    uint32_t elapsed = now - motor->tick;
    motor->tick = now;
    if (elapsed == 0U || motor->compare == 0U || motor->direction == 0) {
        return;
    }

    uint64_t scaled = motor->remainder +
        (uint64_t)elapsed * MOTOR_NOMINAL_OUTPUT_RPM * motor->counts_per_rev * motor->compare;
    uint32_t pulses = (uint32_t)(scaled / SIMULATED_COUNT_DIVISOR);
    motor->remainder = scaled % SIMULATED_COUNT_DIVISOR;
    if (motor->direction == motor->polarity) {
        motor->count += pulses;
    } else {
        motor->count -= pulses;
    }
}

/* Seed a simulator with its physical counts per turn and encoder polarity. */
void MotorSim_Configure(MotorId motor, uint16_t counts_per_rev, int polarity) {
    simulated_motors[motor] = (SimulatedMotor){
        .tick = Platform_Now(),
        .counts_per_rev = counts_per_rev,
        .polarity = polarity
    };
}

/* Store a new duty after integrating motion at the previous duty. */
void MotorSim_SetPwm(MotorId motor, uint32_t compare) {
    SimulatedMotor *sim = &simulated_motors[motor];
    MotorSim_AdvanceCount(sim);
    sim->compare = compare <= MOTOR_PWM_PERIOD_TICKS ? compare : MOTOR_PWM_PERIOD_TICKS;
}

/* Store a new direction and discard a fractional pulse on reversal or stop. */
void MotorSim_SetDirection(MotorId motor, int direction) {
    SimulatedMotor *sim = &simulated_motors[motor];
    MotorSim_AdvanceCount(sim);
    if (direction != sim->direction) {
        sim->remainder = 0;
        sim->direction = direction;
    }
}

/* Advance and return the raw simulated encoder count. */
uint32_t MotorSim_ReadCount(MotorId motor) {
    SimulatedMotor *sim = &simulated_motors[motor];
    MotorSim_AdvanceCount(sim);
    return sim->count;
}

#endif
