#ifndef POSITION_DEMO_H
#define POSITION_DEMO_H
#include <stdint.h>
#include "motor_hw.h"

/* Angles refer to the FIT0185 gearbox output shaft, not a robot joint.
 * M1 uses a nominal 2096 counts/revolution and assumed +1 encoder sign so
 * the source-configured example can run without serial commands. Verify both
 * on your actual motor before attaching a loaded arm. A zero entry disables
 * angle control for that motor until its calibration is entered here.
 */
typedef struct {
    uint16_t counts_per_rev;
    int8_t encoder_sign;
} EncoderCalibration;

static const EncoderCalibration initial_encoder_calibration[MOTOR_COUNT] = {
    {2096, 1},
    {0, 0},
    {0, 0},
    {0, 0},
    {0, 0},
    {0, 0}
};

#define POSITION_MAX_ANGLE_DEG 360L
/* Defaults for the optional serial A command; demo rows have their own duty values. */
#define POSITION_FAST_DUTY 25.0f
#define POSITION_SLOW_DUTY 12.0f
#define POSITION_SLOW_WINDOW_DEG 15U
#define POSITION_TOLERANCE_DEG 2U
#define POSITION_MOVE_TIMEOUT_MS 15000U
#define POSITION_STALL_TIMEOUT_MS 1000U
#define POSITION_DEMO_PAUSE_MS 500U

/* The sequence runs once after this many milliseconds of CPU run time.
 * Connect Nucleo USB first, then encoder 5 V, then motor 12 V before expiry.
 * Keep both external supplies OFF while flashing/resetting or halting debug.
 * Set POSITION_AUTO_RUN to 0 to require the optional serial P command.
 */
#define POSITION_AUTO_RUN 1U
#define POSITION_AUTO_START_DELAY_MS 15000U

/* Edit {motor ID, signed relative degrees, maximum duty %, minimum duty %}.
 * Each row runs in order. Allowed duty values: 5..80, with min <= max.
 * Maximum is requested far from the target; minimum is requested inside
 * POSITION_SLOW_WINDOW_DEG. The PWM ramps up from 0 and stops at 0, so
 * minimum is not a lower bound on the actual instantaneous PWM output.
 * With the default 10-degree move and 15-degree slow window, only minimum
 * duty is requested. Increase the angle only after checking mechanical travel.
 */
typedef struct {
    int motor_id;
    int degrees;
    int max_duty_percent;
    int min_duty_percent;
} PositionDemoStep;
static const PositionDemoStep position_demo_steps[] = {
    {1,  10, 25, 12}, /* M1 +10 degrees, max 25%, min 12%. */
    {1, -10, 25, 12}  /* M1 -10 degrees, max 25%, min 12%. */
};
#define POSITION_DEMO_STEP_COUNT (sizeof position_demo_steps / sizeof position_demo_steps[0])
_Static_assert(POSITION_DEMO_STEP_COUNT > 0, "Demo needs at least one move");
_Static_assert(POSITION_AUTO_RUN == 0U || POSITION_AUTO_RUN == 1U,
               "POSITION_AUTO_RUN must be 0 or 1");
_Static_assert(POSITION_FAST_DUTY >= 5.0f && POSITION_FAST_DUTY <= 80.0f,
               "Fast duty must be within motor output limits");
_Static_assert(POSITION_SLOW_DUTY >= 5.0f && POSITION_SLOW_DUTY <= POSITION_FAST_DUTY,
               "Slow duty must be within motor output limits");
#endif
