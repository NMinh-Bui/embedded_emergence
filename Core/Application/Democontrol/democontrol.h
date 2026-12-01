#ifndef DEMOCONTROL_H
#define DEMOCONTROL_H

/* Angles refer to the FIT0185 gearbox output shaft, not a robot joint.
 * M1 uses a nominal 2096 counts/revolution and assumed +1 encoder sign so
 * the source-configured example can run without serial commands. Verify both
 * on your actual motor before attaching a loaded arm. A zero entry disables
 * angle control for that motor until its calibration is entered here.
 * List the entries in motor ID order, from M1 through M6.
 */
#define POSITION_ENCODER_CALIBRATION { \
    {2096, 1}, \
    {0, 0}, \
    {0, 0}, \
    {0, 0}, \
    {0, 0}, \
    {0, 0} \
}

#define POSITION_MAX_ANGLE_DEG 360L
/* UART angle moves use these defaults. Demo rows set their own duty values. */
#define POSITION_FAST_DUTY 25.0f
#define POSITION_SLOW_DUTY 12.0f
#define POSITION_MIN_LIMIT_RPM_X100 500U
#define POSITION_MAX_LIMIT_RPM_X100 8300U
#define POSITION_DEMO_LIMIT_RPM_X100 1500U
#define POSITION_SLOW_WINDOW_DEG 15U
#define POSITION_TOLERANCE_DEG 2U
#define POSITION_MOVE_TIMEOUT_MS 15000U
#define POSITION_STALL_TIMEOUT_MS 1000U
#define POSITION_DEMO_PAUSE_MS 500U

/* The sequence runs once after this many milliseconds of CPU run time.
 * Connect Nucleo USB first, then encoder 5 V, then motor 12 V before expiry.
 * Keep both external supplies OFF while flashing/resetting or halting debug.
 * Set POSITION_AUTO_RUN to 0 to start the sequence by sending START_DEMO.
 */
#define POSITION_AUTO_RUN 1U
#define POSITION_AUTO_START_DELAY_MS 15000U

/* Edit {motor ID, signed relative degrees, maximum duty %, minimum duty %}.
 * Each row runs in order. Allowed duty values: 5..80, with min <= max.
 * Maximum is requested far from the target. Minimum is requested inside
 * POSITION_SLOW_WINDOW_DEG. The PWM ramps up from 0 and stops at 0.
 * With 10-degree moves and the 15-degree slow window, the controller
 * requests the minimum duty throughout the move.
 */
#define POSITION_DEMO_STEPS { \
    {1,  10, 25, 12}, \
    {1, -10, 25, 12} \
}

/* Demo 2 exercises each motor in both directions before moving to the next. */
#define POSITION_DEMO_ALL_MOTORS_STEPS { \
    {1,  10, 25, 12}, {1, -10, 25, 12}, \
    {2,  10, 25, 12}, {2, -10, 25, 12}, \
    {3,  10, 25, 12}, {3, -10, 25, 12}, \
    {4,  10, 25, 12}, {4, -10, 25, 12}, \
    {5,  10, 25, 12}, {5, -10, 25, 12}, \
    {6,  10, 25, 12}, {6, -10, 25, 12} \
}

typedef struct {
    uint16_t counts_per_rev;
    int8_t encoder_sign;
} EncoderCalibration;

typedef struct {
    int motor_id;
    int degrees;
    int max_duty_percent;
    int min_duty_percent;
} PositionDemoStep;

typedef struct {
    uint8_t id;
    const PositionDemoStep *steps;
    unsigned step_count;
} PositionDemoScenario;

/* Both application modes use this source calibration table. */
extern const EncoderCalibration initial_encoder_calibration[MOTOR_COUNT];

/* Resolve the requested scenario ID and map zero to the default scenario. */
const PositionDemoScenario *Democontrol_FindScenario(uint8_t id);

/* Create the application task for physical motor control. */
void Democontrol_CreateTask(unsigned priority, uint32_t period_ms);

#endif
