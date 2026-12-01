/* Six independent motor controllers with relative and absolute output-shaft angle moves. */
#include "library.h"

#define DUTY_MAX 80.0f
#define DUTY_MIN 5.0f
#define MOTOR_START_TIMEOUT_MS 2500U
#define MOTOR_MAX_DURATION_MS 60000U
#define TELEMETRY_TX_RESERVE 32U
#define RX_BUDGET 96U
#define RX_FRAME_TIMEOUT_MS 50U
#define MOTION_EVENT_CAPACITY 32U
#define CONTROL_HISTORY_CAPACITY 8U
#define KP 0.60f
#define KI 0.60f
#define MODE_FLAGS (APP_DRY_RUN ? MOTOR_FLAG_DRY_RUN : 0U)

typedef struct {
    uint32_t previous_counter, command_tick, brake_tick, no_feedback_tick;
    uint32_t duration_ms, started_tick, position_tolerance;
    uint16_t max_rpm_x100;
    bool drive_started;
    int64_t position, target_count;
    float rpm, duty, request_duty, target_rpm, integral;
    float position_max_duty, position_min_duty;
    unsigned counts_per_rev;
    int encoder_sign, counts_calibrated, sign_calibrated;
    int direction, pending_direction, braking, still_samples;
    int move_direction, position_done;
    MotorMode mode;
    MotorFault fault;
} MotorState;

_Static_assert((unsigned)MOTOR_COUNT == MOTOR_TELEMETRY_AXES, "Telemetry requires six motors");

static MotorState motors[MOTOR_COUNT];
static ProtocolParser rx_parser;
static uint32_t last_rx_tick, tx_sequence, telemetry_tick;
static unsigned active_drives;
static unsigned fault_source;
static const PositionDemoScenario *active_demo;
static unsigned demo_step, demo_waiting, auto_armed;
static uint32_t demo_pause_tick, auto_start_tick;

typedef struct {
    uint32_t sample_tick, ramp_tick, heartbeat;
} MotorTiming;

typedef struct {
    TickType_t period;
} ApplicationService;

typedef struct {
    MotorCommand command;
    MotorAck ack;
} ControlReply;

static ControlReply control_history[CONTROL_HISTORY_CAPACITY];
static unsigned control_history_next, control_history_count;
static uint32_t latest_control_sequence;

static MotorTiming motor_timing[MOTOR_COUNT];
static ApplicationService service;
static StaticTask_t service_task;
static StackType_t service_stack[APPLICATION_STACK_WORDS];
static StaticSemaphore_t control_mutex_storage;
static SemaphoreHandle_t control_mutex;
static MotorMotionEvent motion_events[MOTION_EVENT_CAPACITY];
static unsigned event_read, event_write;

/* Limit a value to its allowed range. */
static float App_Clamp(float x, float low, float high) {
    return x < low ? low : x > high ? high : x;
}

/* Convert a signed command into a direction. */
static int App_SignOf(float x) {
    return x > 0 ? 1 : x < 0 ? -1 : 0;
}

/* Queue a motion transition while the caller holds the state lock. */
static void App_RecordMotionEvent(unsigned i, int direction) {
    unsigned next = (event_write + 1U) % MOTION_EVENT_CAPACITY;
    if (next != event_read) {
        motion_events[event_write] = (MotorMotionEvent){
            .motor = (uint8_t)(i + 1U),
            .direction = (int8_t)direction,
            .fault = motors[i].fault,
            .flags = MODE_FLAGS
        };
        event_write = next;
    }
}

/* PWM output and motion events are updated under the same state lock. */
static void App_WriteOutput(unsigned i, float percent, uint32_t now) {
    uint32_t compare = percent >= DUTY_MIN
        ? (uint32_t)(percent * ((float)MOTOR_PWM_PERIOD_TICKS / 100.0f))
        : 0U;
    Motor_WritePwm(i, compare);
    if (compare != 0U && !motors[i].drive_started) {
        motors[i].drive_started = true;
        motors[i].started_tick = now;
    }
    unsigned bit = 1U << i;
    if (compare != 0U && !(active_drives & bit)) {
        active_drives |= bit;
        App_RecordMotionEvent(i, motors[i].direction);
    }
}

/* Clear PWM and direction and record a stop for an active drive. */
static void App_BrakeOutput(unsigned i) {
    Motor_WritePwm(i, 0);
    Motor_WriteDirection(i, 0);
    unsigned bit = 1U << i;
    if (active_drives & bit) {
        active_drives &= ~bit;
        App_RecordMotionEvent(i, 0);
    }
}

/* Stop one motor and clear its active command state. */
static void App_StopMotor(unsigned i) {
    MotorState *motor_state = &motors[i];
    App_BrakeOutput(i);
    motor_state->duty = motor_state->request_duty = motor_state->target_rpm = motor_state->integral = 0;
    motor_state->position_max_duty = motor_state->position_min_duty = 0;
    motor_state->direction = motor_state->pending_direction = motor_state->mode = motor_state->braking = 0;
    motor_state->move_direction = motor_state->position_done = 0;
    motor_state->drive_started = false;
    motor_state->target_count = motor_state->position;
    motor_state->no_feedback_tick = 0;
}

/* Cancel the demo and stop all six motors. */
static void App_StopAllMotors(void) {
    auto_armed = 0;
    active_demo = NULL;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        App_StopMotor(i);
    }
}

/* Latch a shared fault and stop all six motors. */
static void App_LatchSystemFault(MotorFault reason) {
    fault_source = 0;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        motors[i].fault = reason;
    }
    App_StopAllMotors();
}

/* Record which motor triggered an all-motor fault. */
static void App_LatchMotorFault(unsigned i, MotorFault reason) {
    App_LatchSystemFault(reason);
    fault_source = i + 1;
}

/* Apply the requested direction and update the motion state. */
static void App_SetDirection(unsigned i, int next) {
    Motor_WriteDirection(i, next);
    motors[i].direction = next;
}

/* Copy pending motion events for the application task to report. */
static unsigned App_DrainMotionEvents(MotorMotionEvent *batch) {
    unsigned count = 0;
    while (event_read != event_write) {
        batch[count++] = motion_events[event_read];
        event_read = (event_read + 1U) % MOTION_EVENT_CAPACITY;
    }
    return count;
}

/* Queue one encoded motion event and advance the TX sequence if queued. */
static void App_ReportMotionEvents(const MotorMotionEvent *batch, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        ProtocolFrame frame;
        uint8_t bytes[PROTOCOL_FRAME_OVERHEAD + MOTOR_MOTION_EVENT_LENGTH];
        MotorMessage_EncodeMotionEvent(&batch[i], tx_sequence, &frame);
        size_t size = Protocol_Encode(&frame, bytes, sizeof bytes);
        configASSERT(size != 0U);
        if (Console_Queue(bytes, size)) {
            ++tx_sequence;
        }
    }
}

/* Saturate the truncated wire representation at the signed RPM limits. */
static int32_t App_RpmToHundredths(float rpm) {
    float scaled = rpm * 100.0f;
    if (scaled >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (scaled < -2147483648.0f) {
        return INT32_MIN;
    }
    return (int32_t)scaled;
}

/* Convert calibrated counts to signed hundredths of a degree without overflow. */
static int64_t App_CountsToAngleHundredths(int64_t counts, uint32_t counts_per_rev, int encoder_sign) {
    const uint32_t hundredths_per_turn = 36000U;
    bool negative = (counts < 0) != (encoder_sign < 0);
    uint64_t magnitude = counts < 0 ? (uint64_t)(-(counts + 1)) + 1U : (uint64_t)counts;
    uint64_t turns = magnitude / counts_per_rev;
    uint32_t remainder = (uint32_t)(magnitude % counts_per_rev);
    uint32_t fraction = (remainder * hundredths_per_turn + counts_per_rev / 2U) / counts_per_rev;
    uint64_t limit = (uint64_t)INT64_MAX + (negative ? 1U : 0U);
    if (turns > (limit - fraction) / hundredths_per_turn) {
        return negative ? INT64_MIN : INT64_MAX;
    }
    uint64_t scaled = turns * hundredths_per_turn + fraction;
    if (negative && scaled > (uint64_t)INT64_MAX) {
        return INT64_MIN;
    }
    return negative ? -(int64_t)scaled : (int64_t)scaled;
}

/* Copy all six motor records while holding the shared state lock. */
static void App_CaptureTelemetry(MotorTelemetry *telemetry) {
    telemetry->flags = MODE_FLAGS;
    telemetry->fault = motors[0].fault;
    telemetry->fault_motor = (uint8_t)fault_source;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        const MotorState *motor_state = &motors[i];
        bool calibrated = motor_state->counts_calibrated && motor_state->sign_calibrated;
        telemetry->axes[i] = (MotorTelemetryAxis){
            .position_deg_x100 = calibrated
                ? App_CountsToAngleHundredths(motor_state->position, motor_state->counts_per_rev, motor_state->encoder_sign) : 0,
            .rpm_x100 = App_RpmToHundredths(motor_state->rpm),
            .duty_percent = motor_state->duty >= DUTY_MIN ? (uint8_t)motor_state->duty : 0U,
            .calibration = (motor_state->counts_calibrated ? MOTOR_FLAG_COUNTS_CALIBRATED : 0U) |
                           (motor_state->sign_calibrated ? MOTOR_FLAG_SIGN_CALIBRATED : 0U),
            .mode = (uint8_t)motor_state->mode,
            .target_deg_x100 = calibrated && motor_state->mode == MOTOR_MODE_POSITION
                ? App_CountsToAngleHundredths(motor_state->target_count, motor_state->counts_per_rev, motor_state->encoder_sign) : 0
        };
    }
}

/* Queue one complete telemetry frame while retaining space for command replies. */
static void App_ReportTelemetry(const MotorTelemetry *telemetry) {
    ProtocolFrame frame;
    uint8_t bytes[PROTOCOL_FRAME_OVERHEAD + MOTOR_TELEMETRY_LENGTH];
    if (Console_TxAvailable() < sizeof bytes + TELEMETRY_TX_RESERVE) {
        return;
    }
    MotorMessage_EncodeTelemetry(telemetry, tx_sequence, &frame);
    size_t size = Protocol_Encode(&frame, bytes, sizeof bytes);
    configASSERT(size == sizeof bytes);
    if (Console_Queue(bytes, size)) {
        ++tx_sequence;
    }
}

/* Validate the PWM bounds for a position move. */
static int App_IsPositionDutyValid(float max_duty, float min_duty) {
    return max_duty >= DUTY_MIN && max_duty <= DUTY_MAX &&
           min_duty >= DUTY_MIN && min_duty <= max_duty;
}

typedef enum {
    POSITION_REFERENCE_RELATIVE,
    POSITION_REFERENCE_ABSOLUTE
} PositionReference;

/* Convert signed output-shaft degrees to the closest calibrated raw count. */
static int64_t App_DegreesToRawCounts(const MotorState *motor, int32_t degrees) {
    int64_t scaled = (int64_t)degrees * motor->counts_per_rev;
    return ((scaled + (scaled < 0 ? -180 : 180)) / 360) * motor->encoder_sign;
}

/* Resolve the target in raw encoder counts and arm the shared position controller. */
static MotorResult App_StartPositionMove(unsigned i, int32_t degrees, PositionReference reference,
                                       uint32_t max_rpm_x100, float max_duty, float min_duty) {
    MotorState *motor_state = &motors[i];
    if (motor_state->fault != MOTOR_FAULT_NONE) {
        return MOTOR_RESULT_FAULT_LATCHED;
    }
    if (motor_state->mode) {
        return MOTOR_RESULT_BUSY;
    }
    if (reference == POSITION_REFERENCE_RELATIVE && degrees == 0) {
        return MOTOR_RESULT_OK;
    }
    if (!motor_state->counts_calibrated || !motor_state->sign_calibrated) {
        return MOTOR_RESULT_NOT_CALIBRATED;
    }
    if (max_rpm_x100 < POSITION_MIN_LIMIT_RPM_X100 ||
        max_rpm_x100 > POSITION_MAX_LIMIT_RPM_X100 || !App_IsPositionDutyValid(max_duty, min_duty)) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }

    int64_t target = App_DegreesToRawCounts(motor_state, degrees);
    if (reference == POSITION_REFERENCE_RELATIVE) {
        int64_t offset = target;
        if (degrees < -POSITION_MAX_ANGLE_DEG || degrees > POSITION_MAX_ANGLE_DEG || offset == 0 ||
            (offset > 0 && motor_state->position > INT64_MAX - offset) ||
            (offset < 0 && motor_state->position < INT64_MIN - offset)) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        target = motor_state->position + offset;
    } else {
        int64_t max_counts = (int64_t)motor_state->counts_per_rev * POSITION_MAX_ANGLE_DEG / 360;
        if (motor_state->position < target - max_counts || motor_state->position > target + max_counts) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
    }

    int64_t delta = target - motor_state->position;
    if (delta == 0) {
        return MOTOR_RESULT_OK;
    }
    uint32_t counts = (uint32_t)(delta < 0 ? -delta : delta);
    int direction = (delta < 0 ? -1 : 1) * motor_state->encoder_sign;
    motor_state->target_count = target;
    uint32_t tolerance = ((uint32_t)motor_state->counts_per_rev * POSITION_TOLERANCE_DEG + 359U) / 360U;
    motor_state->position_tolerance = (uint32_t)(counts / 2U < tolerance ? counts / 2U : tolerance);
    motor_state->max_rpm_x100 = (uint16_t)max_rpm_x100;
    motor_state->duration_ms = 0;
    motor_state->drive_started = false;
    motor_state->move_direction = direction;
    motor_state->position_done = 0;
    motor_state->mode = MOTOR_MODE_POSITION;
    motor_state->integral = motor_state->target_rpm = 0;
    motor_state->position_max_duty = max_duty;
    motor_state->position_min_duty = min_duty;
    motor_state->request_duty = 0;
    motor_state->no_feedback_tick = 0;
    App_BrakeOutput(i);
    motor_state->duty = 0;
    motor_state->direction = 0;
    motor_state->braking = 1;
    motor_state->pending_direction = direction;
    motor_state->brake_tick = Platform_Now();
    motor_state->still_samples = 0;
    motor_state->command_tick = Platform_Now();
    return MOTOR_RESULT_OK;
}

/* Resolve a scenario, validate every step, and arm the first one. */
static MotorResult App_StartDemo(uint8_t id) {
    const PositionDemoScenario *scenario = Democontrol_FindScenario(id);
    if (scenario == NULL) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    if (active_demo != NULL) {
        return MOTOR_RESULT_BUSY;
    }
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (motors[i].fault != MOTOR_FAULT_NONE) {
            return MOTOR_RESULT_FAULT_LATCHED;
        }
        if (motors[i].mode) {
            return MOTOR_RESULT_BUSY;
        }
    }
    for (unsigned step = 0; step < scenario->step_count; ++step) {
        const PositionDemoStep *step_config = &scenario->steps[step];
        if (step_config->motor_id < 1 || step_config->motor_id > MOTOR_COUNT || !step_config->degrees ||
            step_config->degrees < -POSITION_MAX_ANGLE_DEG || step_config->degrees > POSITION_MAX_ANGLE_DEG ||
            !App_IsPositionDutyValid((float)step_config->max_duty_percent,
                                 (float)step_config->min_duty_percent)) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        if (!motors[step_config->motor_id - 1].counts_calibrated || !motors[step_config->motor_id - 1].sign_calibrated) {
            return MOTOR_RESULT_NOT_CALIBRATED;
        }
    }
    demo_step = demo_waiting = 0;
    demo_pause_tick = Platform_Now() - POSITION_DEMO_PAUSE_MS;
    active_demo = scenario;
    return MOTOR_RESULT_OK;
}

/* Apply a duty or RPM setpoint, including the reversal brake interval. */
static MotorResult App_SetDrive(unsigned i, MotorMode mode, int32_t value, uint32_t duration_ms) {
    MotorState *motor_state = &motors[i];
    if (value == 0) {
        App_StopMotor(i);
        motor_state->duration_ms = 0;
        motor_state->max_rpm_x100 = 0;
        return MOTOR_RESULT_OK;
    }
    if (duration_ms == 0U || duration_ms > MOTOR_MAX_DURATION_MS) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    if (motor_state->fault != MOTOR_FAULT_NONE) {
        return MOTOR_RESULT_FAULT_LATCHED;
    }
    float magnitude = fabsf((float)value);
    if ((mode == MOTOR_MODE_DUTY && (magnitude < DUTY_MIN || magnitude > DUTY_MAX)) ||
        (mode == MOTOR_MODE_SPEED && magnitude > 60.0f)) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    if (mode == MOTOR_MODE_SPEED && (!motor_state->counts_calibrated || !motor_state->sign_calibrated)) {
        return MOTOR_RESULT_NOT_CALIBRATED;
    }
    motor_state->integral = 0;
    motor_state->mode = mode;
    motor_state->duration_ms = duration_ms;
    motor_state->max_rpm_x100 = 0;
    motor_state->drive_started = false;
    motor_state->request_duty = mode == MOTOR_MODE_DUTY ? magnitude :
        App_Clamp(magnitude * 100.0f / MOTOR_NOMINAL_OUTPUT_RPM, DUTY_MIN, DUTY_MAX);
    motor_state->target_rpm = mode == MOTOR_MODE_SPEED ? (float)value : 0;
    int next = App_SignOf((float)value);
    if (next != motor_state->direction) {
        App_BrakeOutput(i);
        motor_state->duty = 0;
        motor_state->direction = 0;
        motor_state->braking = 1;
        motor_state->pending_direction = next;
        motor_state->brake_tick = Platform_Now();
        motor_state->still_samples = 0;
    }
    motor_state->command_tick = Platform_Now();
    motor_state->no_feedback_tick = 0;
    return MOTOR_RESULT_OK;
}

/* Apply the fields at one motor position after checking that motor's state. */
static MotorResult App_ApplyMotorCommand(MotorMessageId id, unsigned i, const MotorCommandAxis *axis) {
    if (active_demo != NULL) {
        return MOTOR_RESULT_BUSY;
    }
    MotorState *motor_state = &motors[i];
    int32_t value = axis->value;
    switch (id) {
    case MOTOR_MSG_SET_DUTY:
        return App_SetDrive(i, MOTOR_MODE_DUTY, value, axis->parameter);
    case MOTOR_MSG_SET_SPEED:
        return App_SetDrive(i, MOTOR_MODE_SPEED, value, axis->parameter);
    case MOTOR_MSG_MOVE_RELATIVE:
    case MOTOR_MSG_MOVE_ABSOLUTE:
        return App_StartPositionMove(i, value,
                                   id == MOTOR_MSG_MOVE_ABSOLUTE ? POSITION_REFERENCE_ABSOLUTE : POSITION_REFERENCE_RELATIVE,
                                   axis->parameter, POSITION_FAST_DUTY, POSITION_SLOW_DUTY);
    default:
        break;
    }
    if (motor_state->mode) {
        return MOTOR_RESULT_BUSY;
    }
    switch (id) {
    case MOTOR_MSG_ZERO_ENCODER:
        motor_state->position = motor_state->target_count = 0;
        motor_state->position_done = 0;
        break;
    case MOTOR_MSG_SET_ENCODER_COUNTS:
        if (value < 100 || value > 20000) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        motor_state->counts_per_rev = (unsigned)value;
        motor_state->counts_calibrated = 1;
        break;
    case MOTOR_MSG_SET_ENCODER_SIGN:
        if (value != -1 && value != 1) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        motor_state->encoder_sign = (int)value;
        motor_state->sign_calibrated = 1;
        break;
    default:
        return MOTOR_RESULT_UNSUPPORTED_ID;
    }
    return MOTOR_RESULT_OK;
}

/* Map the shared fault latched at ACK time to its protocol bit. */
static uint16_t App_SystemErrorFlags(MotorFault fault) {
    return fault > MOTOR_FAULT_NONE && fault <= MOTOR_FAULT_DEMO_START_FAILED
        ? (uint16_t)(1U << (fault - 1U)) : 0U;
}

/* Apply global commands once and each selected motor independently under the state lock. */
static void App_ApplyControl(const MotorCommand *command, MotorAck *ack) {
    auto_armed = 0;
    if (MotorMessage_IsBatch(command->id)) {
        ack->has_axis_results = true;
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            ack->axis_results[i] = (command->axis_mask & (1U << i)) != 0U
                ? App_ApplyMotorCommand(command->id, i, &command->axes[i])
                : MOTOR_RESULT_NOT_SELECTED;
        }
        ack->system_error_flags = App_SystemErrorFlags(motors[0].fault);
        return;
    }
    switch (command->id) {
    case MOTOR_MSG_STOP:
        App_StopAllMotors();
        break;
    case MOTOR_MSG_CLEAR_FAULT:
        App_StopAllMotors();
        fault_source = 0;
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            motors[i].fault = MOTOR_FAULT_NONE;
        }
        break;
    case MOTOR_MSG_START_DEMO:
        ack->result = App_StartDemo(command->scenario);
        break;
    default:
        ack->result = MOTOR_RESULT_UNSUPPORTED_ID;
        break;
    }
}

/* Match every decoded value so a retry cannot change one motor and reuse a reply. */
static bool App_MatchesControlRequest(const MotorCommand *first, const MotorCommand *second) {
    if (first->id != second->id || first->scenario != second->scenario ||
        first->axis_mask != second->axis_mask) {
        return false;
    }
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (first->axes[i].value != second->axes[i].value ||
            first->axes[i].parameter != second->axes[i].parameter) {
            return false;
        }
    }
    return true;
}

/* Return the cached reply for retries and reject older mutating requests. */
static void App_HandleControlRequest(const MotorCommand *command, MotorAck *ack) {
    uint32_t sequence = ack->request_sequence;
    uint32_t advance = sequence - latest_control_sequence;
    bool newer = control_history_count == 0U || (advance != 0U && advance < 0x80000000U);
    if (command->id != MOTOR_MSG_STOP && !newer) {
        for (unsigned i = 0; i < control_history_count; ++i) {
            const ControlReply *reply = &control_history[i];
            if (reply->ack.request_sequence == sequence) {
                if (App_MatchesControlRequest(command, &reply->command)) {
                    *ack = reply->ack;
                } else {
                    ack->result = MOTOR_RESULT_SEQUENCE_CONFLICT;
                }
                return;
            }
        }
        ack->result = MOTOR_RESULT_STALE_SEQUENCE;
        return;
    }

    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    App_ApplyControl(command, ack);
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);

    if (newer) {
        control_history[control_history_next] = (ControlReply){.command = *command, .ack = *ack};
        control_history_next = (control_history_next + 1U) % CONTROL_HISTORY_CAPACITY;
        if (control_history_count < CONTROL_HISTORY_CAPACITY) {
            ++control_history_count;
        }
        latest_control_sequence = sequence;
    }
}

/* Queue one acknowledgement with the result of processing the request. */
static void App_SendReply(const MotorAck *ack) {
    ProtocolFrame frame;
    uint8_t bytes[PROTOCOL_FRAME_OVERHEAD + MOTOR_BATCH_ACK_LENGTH];
    MotorMessage_EncodeAck(ack, tx_sequence, &frame);
    size_t size = Protocol_Encode(&frame, bytes, sizeof bytes);
    configASSERT(size == PROTOCOL_FRAME_OVERHEAD + frame.length);
    if (Console_Queue(bytes, size)) {
        ++tx_sequence;
    }
}

/* Dispatch a verified request and send its binary response. */
static void App_ProcessFrame(const ProtocolFrame *frame) {
    if (frame->id >= MOTOR_RESPONSE_ID_MIN) {
        return;
    }
    MotorCommand command;
    MotorAck ack = {
        .request_sequence = frame->sequence,
        .request_id = frame->id,
        .result = MotorMessage_DecodeCommand(frame, &command)
    };
    if (ack.result == MOTOR_RESULT_OK && command.id != MOTOR_MSG_KEEPALIVE) {
        App_HandleControlRequest(&command, &ack);
    }
    App_SendReply(&ack);
}

/* Calculate signed encoder movement across 16-bit or 32-bit rollover. */
static int32_t App_CounterDelta(uint32_t current, uint32_t previous, unsigned bits) {
    if (bits == 16) {
        uint32_t diff = (current - previous) & 65535U;
        return diff <= 32767U ? (int32_t)diff : (int32_t)diff - 65536;
    }
    uint32_t diff = current - previous;
    return diff <= 0x7fffffffU ? (int32_t)diff : (int32_t)((int64_t)diff - 4294967296LL);
}

/* Start every PWM/encoder pair only after board GPIO and timer initialization. */
static void App_InitializeMotors(void) {
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        MotorState *motor_state = &motors[i];
        motor_state->counts_per_rev = initial_encoder_calibration[i].counts_per_rev ?
            initial_encoder_calibration[i].counts_per_rev : 2096U;
        motor_state->encoder_sign = initial_encoder_calibration[i].encoder_sign ?
            initial_encoder_calibration[i].encoder_sign : 1;
        motor_state->counts_calibrated = initial_encoder_calibration[i].counts_per_rev >= 100U &&
            initial_encoder_calibration[i].counts_per_rev <= 20000U;
        motor_state->sign_calibrated = initial_encoder_calibration[i].encoder_sign == 1 ||
            initial_encoder_calibration[i].encoder_sign == -1;
#if APP_DRY_RUN
        /* Use virtual calibration on axes without a measured hardware entry. */
        if (!motor_state->counts_calibrated) {
            motor_state->counts_per_rev = 2096U;
        }
        if (!motor_state->sign_calibrated) {
            motor_state->encoder_sign = 1;
        }
        motor_state->counts_calibrated = motor_state->sign_calibrated = 1;
        MotorSim_Configure((MotorId)i, (uint16_t)motor_state->counts_per_rev, motor_state->encoder_sign);
#endif
        motor_state->fault = MOTOR_FAULT_NONE;
        App_StopMotor(i);
        if (!Motor_Start(i)) {
            Error_Handler();
        }
        motor_state->previous_counter = Motor_ReadEncoder(i);
        motor_state->command_tick = Platform_Now();
    }
    auto_start_tick = Platform_Now();
    auto_armed = POSITION_AUTO_RUN;
}

/* Detect stalled feedback after PWM is applied to a closed-loop motor. */
static void App_WatchEncoder(unsigned i, int32_t delta, uint32_t now) {
    MotorState *motor_state = &motors[i];
    if (motor_state->duty < DUTY_MIN || delta != 0) {
        motor_state->no_feedback_tick = 0;
    } else if (motor_state->no_feedback_tick == 0U) {
        motor_state->no_feedback_tick = now;
    } else if (now - motor_state->no_feedback_tick >= POSITION_STALL_TIMEOUT_MS) {
        App_LatchMotorFault(i, MOTOR_FAULT_NO_ENCODER_MOTION);
    }
}

/* Limit position-mode speed and slow the target near the encoder goal. */
static void App_RegulatePositionSpeed(unsigned i, int64_t remaining, uint32_t now) {
    MotorState *motor_state = &motors[i];
    float limit_rpm = (float)motor_state->max_rpm_x100 / 100.0f;
    float measured = motor_state->rpm * (float)motor_state->move_direction;
    if (measured >= limit_rpm) {
        motor_state->duty = motor_state->request_duty = 0;
        App_WriteOutput(i, 0, now);
        return;
    }
    float slow_counts = (float)motor_state->counts_per_rev * POSITION_SLOW_WINDOW_DEG / 360.0f;
    float distance = (float)llabs(remaining);
    float duty_limit = distance <= slow_counts ? motor_state->position_min_duty : motor_state->position_max_duty;
    float demand = App_Clamp(distance / slow_counts * limit_rpm, fminf(limit_rpm, 5.0f), limit_rpm);
#if APP_DRY_RUN
    /* Match the virtual plant's PWM-to-speed scale before applying PWM. */
    duty_limit = fminf(duty_limit, limit_rpm * 100.0f / MOTOR_NOMINAL_OUTPUT_RPM);
#endif
    float feed_forward = demand * 100.0f / MOTOR_NOMINAL_OUTPUT_RPM;
    motor_state->request_duty = App_Clamp(feed_forward + KP * (demand - measured), DUTY_MIN, duty_limit);
}

/* Update encoder position and speed, then apply feedback for the active mode. */
static void App_SampleMotor(unsigned i, uint32_t now, uint32_t elapsed) {
    MotorState *motor_state = &motors[i];
    uint32_t counter = Motor_ReadEncoder(i);
    int32_t delta = App_CounterDelta(counter, motor_state->previous_counter, Motor_CounterBits(i));
    motor_state->previous_counter = counter;
    motor_state->position += delta;
    motor_state->rpm = (float)delta * (float)motor_state->encoder_sign * 60000.0f /
             ((float)motor_state->counts_per_rev * (float)elapsed);
    if (motor_state->braking) {
        motor_state->still_samples = delta >= -2 && delta <= 2 ? motor_state->still_samples + 1 : 0;
        if (now - motor_state->brake_tick >= 300U && motor_state->still_samples >= 3) {
            motor_state->braking = 0;
            App_SetDirection(i, motor_state->pending_direction);
            motor_state->integral = 0;
        } else if (now - motor_state->brake_tick > 2000U) {
            App_LatchMotorFault(i, MOTOR_FAULT_SHAFT_NOT_STOPPED);
        }
    }
    if (motor_state->mode == MOTOR_MODE_POSITION && !motor_state->braking) {
        int64_t remaining = (motor_state->target_count - motor_state->position) * motor_state->encoder_sign;
        int64_t tolerance = motor_state->position_tolerance;
        if ((motor_state->move_direction > 0 && remaining <= tolerance) ||
            (motor_state->move_direction < 0 && remaining >= -tolerance)) {
            App_StopMotor(i);
            motor_state->position_done = 1;
            return;
        }
        if ((int64_t)delta * motor_state->encoder_sign * motor_state->move_direction < -2) {
            App_LatchMotorFault(i, MOTOR_FAULT_ENCODER_DIRECTION);
            return;
        }
        App_RegulatePositionSpeed(i, remaining, now);
        App_WatchEncoder(i, delta, now);
        return;
    }
    if (motor_state->mode != MOTOR_MODE_SPEED || motor_state->braking) {
        return;
    }
    float measured = motor_state->rpm * (float)motor_state->direction;
    if (measured < -3.0f) {
        App_LatchMotorFault(i, MOTOR_FAULT_ENCODER_DIRECTION);
        return;
    }
    float target = fabsf(motor_state->target_rpm);
    float error = target - measured;
    float feed_forward = target * 100.0f / MOTOR_NOMINAL_OUTPUT_RPM;
    float candidate = App_Clamp(motor_state->integral + KI * error * ((float)elapsed / 1000.0f), 0, DUTY_MAX);
    float output = feed_forward + KP * error + candidate;
    if ((output >= 0 && output <= DUTY_MAX) ||
        (output > DUTY_MAX && error < 0) ||
        (output < 0 && error > 0)) {
        motor_state->integral = candidate;
    }
    motor_state->request_duty = App_Clamp(feed_forward + KP * error + motor_state->integral, 0, DUTY_MAX);
    if (measured < target && motor_state->request_duty > 0.0f && motor_state->request_duty < DUTY_MIN) {
        motor_state->request_duty = DUTY_MIN;
    }
    App_WatchEncoder(i, delta, now);
}

/* Clear a broken UART stream and stop all motors on a transport fault. */
static bool App_StopOnRxFault(void) {
    if (!Console_TakeRxFault()) {
        return false;
    }
    Protocol_Reset(&rx_parser);
    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    App_LatchSystemFault(MOTOR_FAULT_UART_RX);
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
    return true;
}

/* Read a bounded byte batch and discard a partial frame after an idle gap. */
static void App_ReadCommands(void) {
    if (App_StopOnRxFault()) {
        return;
    }
    for (unsigned read = 0; read < RX_BUDGET; ++read) {
        uint8_t byte;
        if (!Console_Read(&byte)) {
            if (Platform_Now() - last_rx_tick >= RX_FRAME_TIMEOUT_MS) {
                Protocol_Reset(&rx_parser);
            }
            break;
        }
        last_rx_tick = Platform_Now();
        if (Protocol_PushByte(&rx_parser, byte)) {
            if (App_StopOnRxFault()) {
                return;
            }
            App_ProcessFrame(&rx_parser.frame);
        }
    }
}

/* Run the selected angle sequence and advance after each completed move. */
static void App_ServiceDemo(uint32_t now) {
    if (auto_armed && now - auto_start_tick >= POSITION_AUTO_START_DELAY_MS) {
        auto_armed = 0;
        App_StartDemo(MOTOR_DEMO_DEFAULT_SCENARIO);
    }
    if (active_demo != NULL) {
        const PositionDemoStep *step = &active_demo->steps[demo_step];
        MotorState *motor_state = &motors[step->motor_id - 1];
        if (demo_waiting && motor_state->position_done) {
            motor_state->position_done = 0;
            demo_waiting = 0;
            demo_pause_tick = now;
            if (++demo_step == active_demo->step_count) {
                active_demo = NULL;
            }
        } else if (!demo_waiting && now - demo_pause_tick >= POSITION_DEMO_PAUSE_MS) {
            if (App_StartPositionMove(step->motor_id - 1, step->degrees, POSITION_REFERENCE_RELATIVE,
                                    POSITION_DEMO_LIMIT_RPM_X100,
                                    (float)step->max_duty_percent,
                                    (float)step->min_duty_percent) != MOTOR_RESULT_OK) {
                App_LatchSystemFault(MOTOR_FAULT_DEMO_START_FAILED);
            } else {
                demo_waiting = 1;
            }
        }
    }
}

/* Update one motor under the state lock so an all-motor stop is atomic. */
void App_RunMotorCycle(MotorId motor) {
    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    MotorState *motor_state = &motors[motor];
    MotorTiming *timing = &motor_timing[motor];
    uint32_t now = Platform_Now();
    if (motor_state->mode == MOTOR_MODE_POSITION && now - motor_state->command_tick > POSITION_MOVE_TIMEOUT_MS) {
        App_LatchMotorFault(motor, MOTOR_FAULT_POSITION_TIMEOUT);
    } else if (motor_state->mode && !motor_state->drive_started && now - motor_state->command_tick >= MOTOR_START_TIMEOUT_MS) {
        App_LatchMotorFault(motor, MOTOR_FAULT_START_TIMEOUT);
    } else if ((motor_state->mode == MOTOR_MODE_DUTY || motor_state->mode == MOTOR_MODE_SPEED) &&
               motor_state->drive_started && now - motor_state->started_tick >= motor_state->duration_ms) {
        App_StopMotor(motor);
    }
    uint32_t elapsed = now - timing->sample_tick;
    /* Keep the existing stillness window during braking and sample position control faster once driving. */
    uint32_t sample_period = motor_state->mode == MOTOR_MODE_POSITION && !motor_state->braking
        ? MOTOR_WORKER_PERIOD_MS : MOTOR_SAMPLE_PERIOD_MS;
    if (elapsed >= sample_period) {
        timing->sample_tick = now;
        App_SampleMotor(motor, now, elapsed);
    }
    float step = App_Clamp((float)(now - timing->ramp_tick) * 0.1f, 0, 10);
    timing->ramp_tick = now;
    if (motor_state->mode && !motor_state->braking) {
        motor_state->duty = App_Clamp(motor_state->duty + App_Clamp(motor_state->request_duty - motor_state->duty, -step, step),
                        0, DUTY_MAX);
        App_WriteOutput(motor, motor_state->duty, now);
    }
    timing->heartbeat = now;
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
}

/* Require a recent heartbeat from all six motor workers. */
static bool App_AreWorkersAlive(uint32_t now) {
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (now - motor_timing[i].heartbeat > MOTOR_WORKER_STALE_MS) {
            return false;
        }
    }
    return true;
}

/* Process commands, advance the demo, supervise workers, and send UART frames. */
static void App_ServiceTaskEntry(void *argument) {
    const ApplicationService *settings = argument;
    TickType_t wake = xTaskGetTickCount();
    MotorMotionEvent batch[MOTION_EVENT_CAPACITY - 1U];
    MotorTelemetry telemetry = {0};
    for (;;) {
        App_ReadCommands();
        configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
        uint32_t now = Platform_Now();
        bool healthy = App_AreWorkersAlive(now);
        if (!healthy) {
            App_LatchSystemFault(MOTOR_FAULT_WORKER_TIMEOUT);
        }
        App_ServiceDemo(now);
        unsigned event_count = App_DrainMotionEvents(batch);
        bool telemetry_due = now - telemetry_tick >= MOTOR_TELEMETRY_PERIOD_MS;
        if (telemetry_due) {
            telemetry_tick = now;
            App_CaptureTelemetry(&telemetry);
        }
        configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
        if (healthy) {
            Platform_RefreshWatchdog();
        }
        App_ReportMotionEvents(batch, event_count);
        if (telemetry_due) {
            App_ReportTelemetry(&telemetry);
        }
        Console_Flush();
        if (xTaskDelayUntil(&wake, settings->period) == pdFALSE) {
            wake = xTaskGetTickCount();
        }
    }
}

/* Create the state lock and start each channel before the scheduler runs. */
void App_Init(void) {
    control_mutex = xSemaphoreCreateMutexStatic(&control_mutex_storage);
    configASSERT(control_mutex != NULL);
    App_InitializeMotors();
    uint32_t now = Platform_Now();
    telemetry_tick = now;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        motor_timing[i] = (MotorTiming){now, now, now};
    }
}

/* Start the shared service with the task settings for the selected mode. */
void App_CreateServiceTask(const char *name, unsigned priority, uint32_t period_ms) {
    TickType_t period = pdMS_TO_TICKS(period_ms);
    configASSERT(service.period == 0 && period != 0);
    configASSERT(priority < configMAX_PRIORITIES);
    service.period = period;
    TaskHandle_t task = xTaskCreateStatic(App_ServiceTaskEntry, name,
                                         APPLICATION_STACK_WORDS, &service, priority,
                                         service_stack, &service_task);
    configASSERT(task != NULL);
}
