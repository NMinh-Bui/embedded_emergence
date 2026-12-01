#include "library.h"

const EncoderCalibration initial_encoder_calibration[MOTOR_COUNT] =
    POSITION_ENCODER_CALIBRATION;
static const PositionDemoStep single_motor_steps[] = POSITION_DEMO_STEPS;
static const PositionDemoStep all_motor_steps[] = POSITION_DEMO_ALL_MOTORS_STEPS;

#define STEP_COUNT(steps) (sizeof (steps) / sizeof (steps)[0])
#define DEFAULT_SCENARIO_ID 1U

static const PositionDemoScenario scenarios[] = {
    {DEFAULT_SCENARIO_ID, single_motor_steps, STEP_COUNT(single_motor_steps)},
    {2U, all_motor_steps, STEP_COUNT(all_motor_steps)}
};

_Static_assert(STEP_COUNT(single_motor_steps) > 0 && STEP_COUNT(all_motor_steps) > 0,
               "Each demo needs at least one move");
_Static_assert(POSITION_AUTO_RUN == 0U || POSITION_AUTO_RUN == 1U,
               "POSITION_AUTO_RUN must be 0 or 1");
_Static_assert(POSITION_FAST_DUTY >= 5.0f && POSITION_FAST_DUTY <= 80.0f,
               "Fast duty must be within motor output limits");
_Static_assert(POSITION_SLOW_DUTY >= 5.0f && POSITION_SLOW_DUTY <= POSITION_FAST_DUTY,
               "Slow duty must be within motor output limits");

/* Look up an explicit scenario or the default used by legacy requests. */
const PositionDemoScenario *Democontrol_FindScenario(uint8_t id) {
    uint8_t requested = id == MOTOR_DEMO_DEFAULT_SCENARIO ? DEFAULT_SCENARIO_ID : id;
    for (unsigned i = 0; i < sizeof scenarios / sizeof scenarios[0]; ++i) {
        if (scenarios[i].id == requested) {
            return &scenarios[i];
        }
    }
    return NULL;
}

/* Run the shared application service for physical motor control. */
void Democontrol_CreateTask(unsigned priority, uint32_t period_ms) {
    App_CreateServiceTask("Democontrol", priority, period_ms);
}
