#include "library.h"

const EncoderCalibration initial_encoder_calibration[MOTOR_COUNT] =
    POSITION_ENCODER_CALIBRATION;
const PositionDemoStep position_demo_steps[] = POSITION_DEMO_STEPS;

#define POSITION_DEMO_STEP_COUNT (sizeof position_demo_steps / sizeof position_demo_steps[0])
const unsigned position_demo_step_count = POSITION_DEMO_STEP_COUNT;

_Static_assert(POSITION_DEMO_STEP_COUNT > 0, "Demo needs at least one move");
_Static_assert(POSITION_AUTO_RUN == 0U || POSITION_AUTO_RUN == 1U,
               "POSITION_AUTO_RUN must be 0 or 1");
_Static_assert(POSITION_FAST_DUTY >= 5.0f && POSITION_FAST_DUTY <= 80.0f,
               "Fast duty must be within motor output limits");
_Static_assert(POSITION_SLOW_DUTY >= 5.0f && POSITION_SLOW_DUTY <= POSITION_FAST_DUTY,
               "Slow duty must be within motor output limits");

/* Run the shared application service for physical motor control. */
void Democontrol_CreateTask(unsigned priority, uint32_t period_ms) {
    App_CreateServiceTask("Democontrol", priority, period_ms);
}
