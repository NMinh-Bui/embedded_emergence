/* Six independent motor controllers with relative output-shaft angle moves. */
#include "library.h"

#define DUTY_MAX 80.0f
#define DUTY_MIN 5.0f
#define COMMAND_TIMEOUT_MS 10000U
#define RX_BUDGET 96U
#define RX_FRAME_TIMEOUT_MS 50U
#define MOTION_EVENT_CAPACITY 32U
#define CONTROL_HISTORY_CAPACITY 8U
#define KP 0.60f
#define KI 0.60f
#define MODE_FLAGS (APP_DRY_RUN ? MOTOR_FLAG_DRY_RUN : 0U)

typedef struct {
    uint32_t previous_counter, command_tick, brake_tick, no_feedback_tick;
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

static MotorState motors[MOTOR_COUNT];
static ProtocolParser rx_parser;
static uint32_t last_rx_tick, tx_sequence;
static unsigned active_drives;
static unsigned fault_source;
static unsigned demo_active, demo_step, demo_waiting, auto_armed;
static uint32_t demo_pause_tick, auto_start_tick;

typedef struct {
    uint32_t sample_tick, ramp_tick, heartbeat;
} MotorTiming;

typedef struct {
    TickType_t period;
} ApplicationService;

typedef struct {
    uint32_t sequence;
    MotorCommand command;
    MotorResult result;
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
static float bound(float x, float low, float high) {
    return x < low ? low : x > high ? high : x;
}

/* Convert a signed command into a direction. */
static int sign_of(float x) {
    return x > 0 ? 1 : x < 0 ? -1 : 0;
}

/* Queue a motion transition while the caller holds the state lock. */
static void record_motion(unsigned i, int direction) {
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
static void write_output(unsigned i, float percent) {
    uint32_t compare = percent >= DUTY_MIN
        ? (uint32_t)(percent * ((float)MOTOR_PWM_PERIOD_TICKS / 100.0f))
        : 0U;
    Motor_WritePwm(i, compare);
    unsigned bit = 1U << i;
    if (compare != 0U && !(active_drives & bit)) {
        active_drives |= bit;
        record_motion(i, motors[i].direction);
    }
}

/* Clear PWM and direction and record a stop for an active drive. */
static void pins_brake(unsigned i) {
    Motor_WritePwm(i, 0);
    Motor_WriteDirection(i, 0);
    unsigned bit = 1U << i;
    if (active_drives & bit) {
        active_drives &= ~bit;
        record_motion(i, 0);
    }
}

/* Stop one motor and clear its active command state. */
static void stop(unsigned i) {
    MotorState *m = &motors[i];
    pins_brake(i);
    m->duty = m->request_duty = m->target_rpm = m->integral = 0;
    m->position_max_duty = m->position_min_duty = 0;
    m->direction = m->pending_direction = m->mode = m->braking = 0;
    m->move_direction = m->position_done = 0;
    m->target_count = m->position;
    m->no_feedback_tick = 0;
}

/* Cancel the demo and stop all six motors. */
static void stop_all(void) {
    auto_armed = demo_active = 0;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        stop(i);
    }
}

/* Latch a shared fault and stop all six motors. */
static void trip_all(MotorFault reason) {
    fault_source = 0;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        motors[i].fault = reason;
    }
    stop_all();
}

/* Record which motor triggered an all-motor fault. */
static void trip(unsigned i, MotorFault reason) {
    trip_all(reason);
    fault_source = i + 1;
}

/* Apply the requested direction and update the motion state. */
static void set_direction(unsigned i, int next) {
    Motor_WriteDirection(i, next);
    motors[i].direction = next;
}

/* Copy pending motion events for the application task to report. */
static unsigned drain_motion_events(MotorMotionEvent *batch) {
    unsigned count = 0;
    while (event_read != event_write) {
        batch[count++] = motion_events[event_read];
        event_read = (event_read + 1U) % MOTION_EVENT_CAPACITY;
    }
    return count;
}

/* Queue one encoded motion event and advance the TX sequence if queued. */
static void report_motion_events(const MotorMotionEvent *batch, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        ProtocolFrame frame;
        uint8_t bytes[PROTOCOL_MAX_FRAME_SIZE];
        MotorMessage_EncodeMotionEvent(&batch[i], tx_sequence, &frame);
        size_t size = Protocol_Encode(&frame, bytes, sizeof bytes);
        configASSERT(size != 0U);
        if (Console_Queue(bytes, size)) {
            ++tx_sequence;
        }
    }
}

/* Saturate the truncated wire representation at the signed RPM limits. */
static int32_t rpm_x100(float rpm) {
    float scaled = rpm * 100.0f;
    if (scaled >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (scaled < -2147483648.0f) {
        return INT32_MIN;
    }
    return (int32_t)scaled;
}

/* Capture the encoder and control state while holding the motor lock. */
static MotorStatus capture_status(unsigned i, uint32_t sequence) {
    const MotorState *m = &motors[i];
    return (MotorStatus){
        .request_sequence = sequence,
        .motor = (uint8_t)(i + 1U),
        .mode = m->mode,
        .duty_percent = (uint8_t)m->duty,
        .direction = (int8_t)m->direction,
        .rpm_x100 = rpm_x100(m->rpm),
        .position = m->position,
        .target = m->target_count,
        .counts_per_rev = (uint16_t)m->counts_per_rev,
        .flags = MODE_FLAGS |
                 (m->counts_calibrated ? MOTOR_FLAG_COUNTS_CALIBRATED : 0U) |
                 (m->sign_calibrated ? MOTOR_FLAG_SIGN_CALIBRATED : 0U),
        .fault = m->fault,
        .fault_motor = (uint8_t)fault_source
    };
}

/* Validate the PWM bounds for a relative position move. */
static int valid_position_duty(float max_duty, float min_duty) {
    return max_duty >= DUTY_MIN && max_duty <= DUTY_MAX &&
           min_duty >= DUTY_MIN && min_duty <= max_duty;
}

/* Convert signed output-shaft degrees into a relative encoder target and arm the move. */
static MotorResult start_position_move(unsigned i, long degrees, float max_duty, float min_duty) {
    MotorState *m = &motors[i];
    if (m->fault != MOTOR_FAULT_NONE) {
        return MOTOR_RESULT_FAULT_LATCHED;
    }
    if (m->mode) {
        return MOTOR_RESULT_BUSY;
    }
    if (!m->counts_calibrated || !m->sign_calibrated) {
        return MOTOR_RESULT_NOT_CALIBRATED;
    }
    if (degrees == 0 || degrees < -POSITION_MAX_ANGLE_DEG || degrees > POSITION_MAX_ANGLE_DEG ||
        !valid_position_duty(max_duty, min_duty)) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    uint64_t counts = ((uint64_t)labs(degrees) * m->counts_per_rev + 180U) / 360U;
    if (!counts) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    int direction = degrees > 0 ? 1 : -1;
    m->target_count = m->position + (int64_t)counts * direction * m->encoder_sign;
    m->move_direction = direction;
    m->position_done = 0;
    m->mode = MOTOR_MODE_POSITION;
    m->integral = m->target_rpm = 0;
    m->position_max_duty = max_duty;
    m->position_min_duty = min_duty;
    m->request_duty = max_duty;
    m->no_feedback_tick = 0;
    pins_brake(i);
    m->duty = 0;
    m->direction = 0;
    m->braking = 1;
    m->pending_direction = direction;
    m->brake_tick = Platform_Now();
    m->still_samples = 0;
    m->command_tick = Platform_Now();
    return MOTOR_RESULT_OK;
}

/* Validate the configured angle sequence and arm its first step. */
static MotorResult start_demo(void) {
    if (demo_active) {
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
    for (unsigned step = 0; step < position_demo_step_count; ++step) {
        const PositionDemoStep *p = &position_demo_steps[step];
        if (p->motor_id < 1 || p->motor_id > MOTOR_COUNT || !p->degrees ||
            p->degrees < -POSITION_MAX_ANGLE_DEG || p->degrees > POSITION_MAX_ANGLE_DEG ||
            !valid_position_duty((float)p->max_duty_percent,
                                 (float)p->min_duty_percent)) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        if (!motors[p->motor_id - 1].counts_calibrated || !motors[p->motor_id - 1].sign_calibrated) {
            return MOTOR_RESULT_NOT_CALIBRATED;
        }
    }
    demo_step = demo_waiting = 0;
    demo_pause_tick = Platform_Now() - POSITION_DEMO_PAUSE_MS;
    demo_active = 1;
    return MOTOR_RESULT_OK;
}

/* Apply a duty or RPM setpoint, including the reversal brake interval. */
static MotorResult set_drive(unsigned i, MotorMode mode, int32_t value) {
    MotorState *m = &motors[i];
    if (value == 0) {
        stop(i);
        return MOTOR_RESULT_OK;
    }
    if (m->fault != MOTOR_FAULT_NONE) {
        return MOTOR_RESULT_FAULT_LATCHED;
    }
    float magnitude = fabsf((float)value);
    if ((mode == MOTOR_MODE_DUTY && (magnitude < DUTY_MIN || magnitude > DUTY_MAX)) ||
        (mode == MOTOR_MODE_SPEED && magnitude > 60.0f)) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    if (mode == MOTOR_MODE_SPEED && (!m->counts_calibrated || !m->sign_calibrated)) {
        return MOTOR_RESULT_NOT_CALIBRATED;
    }
    m->integral = 0;
    m->mode = mode;
    m->request_duty = mode == MOTOR_MODE_DUTY ? magnitude : 0;
    m->target_rpm = mode == MOTOR_MODE_SPEED ? (float)value : 0;
    int next = sign_of((float)value);
    if (next != m->direction) {
        pins_brake(i);
        m->duty = 0;
        m->direction = 0;
        m->braking = 1;
        m->pending_direction = next;
        m->brake_tick = Platform_Now();
        m->still_samples = 0;
    }
    m->command_tick = Platform_Now();
    m->no_feedback_tick = 0;
    return MOTOR_RESULT_OK;
}

/* Apply a command targeting one motor after checking its ID. */
static MotorResult apply_motor_command(const MotorCommand *command) {
    if (!command->motor || command->motor > MOTOR_COUNT) {
        return MOTOR_RESULT_INVALID_ARGUMENT;
    }
    if (demo_active) {
        return MOTOR_RESULT_BUSY;
    }
    unsigned i = command->motor - 1U;
    MotorState *m = &motors[i];
    int32_t value = command->value;
    switch (command->id) {
    case MOTOR_MSG_SET_DUTY:
        return set_drive(i, MOTOR_MODE_DUTY, value);
    case MOTOR_MSG_SET_SPEED:
        return set_drive(i, MOTOR_MODE_SPEED, value);
    case MOTOR_MSG_MOVE_RELATIVE:
        return start_position_move(i, value, POSITION_FAST_DUTY, POSITION_SLOW_DUTY);
    default:
        break;
    }
    if (m->mode) {
        return MOTOR_RESULT_BUSY;
    }
    switch (command->id) {
    case MOTOR_MSG_ZERO_ENCODER:
        m->position = m->target_count = 0;
        m->position_done = 0;
        break;
    case MOTOR_MSG_SET_ENCODER_COUNTS:
        if (value < 100 || value > 20000) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        m->counts_per_rev = (unsigned)value;
        m->counts_calibrated = 1;
        break;
    case MOTOR_MSG_SET_ENCODER_SIGN:
        if (value != -1 && value != 1) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        m->encoder_sign = (int)value;
        m->sign_calibrated = 1;
        break;
    default:
        return MOTOR_RESULT_UNSUPPORTED_ID;
    }
    return MOTOR_RESULT_OK;
}

/* Apply a new control request while the caller holds the motor lock. */
static MotorResult apply_control(const MotorCommand *command) {
    auto_armed = 0;
    switch (command->id) {
    case MOTOR_MSG_STOP:
        stop_all();
        break;
    case MOTOR_MSG_CLEAR_FAULT:
        stop_all();
        fault_source = 0;
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            motors[i].fault = MOTOR_FAULT_NONE;
        }
        break;
    case MOTOR_MSG_START_DEMO:
        return start_demo();
    case MOTOR_MSG_KEEPALIVE: {
        if (command->motor > MOTOR_COUNT) {
            return MOTOR_RESULT_INVALID_ARGUMENT;
        }
        uint32_t now = Platform_Now();
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            if ((command->motor == MOTOR_TARGET_ALL || command->motor == i + 1U) &&
                (motors[i].mode == MOTOR_MODE_DUTY || motors[i].mode == MOTOR_MODE_SPEED)) {
                motors[i].command_tick = now;
            }
        }
        break;
    }
    default:
        return apply_motor_command(command);
    }
    return MOTOR_RESULT_OK;
}

/* Return the cached result for retries and reject older mutating requests. */
static MotorResult control_request(const MotorCommand *command, uint32_t sequence) {
    bool is_stop = command->id == MOTOR_MSG_STOP;
    uint32_t advance = sequence - latest_control_sequence;
    bool newer = control_history_count == 0U || (advance != 0U && advance < 0x80000000U);
    if (!is_stop && !newer) {
        for (unsigned i = 0; i < control_history_count; ++i) {
            const ControlReply *reply = &control_history[i];
            if (reply->sequence == sequence) {
                const MotorCommand *original = &reply->command;
                return command->id == original->id && command->motor == original->motor &&
                       command->value == original->value
                    ? reply->result : MOTOR_RESULT_SEQUENCE_CONFLICT;
            }
        }
        return MOTOR_RESULT_STALE_SEQUENCE;
    }

    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    MotorResult result = apply_control(command);
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);

    if (newer) {
        control_history[control_history_next] = (ControlReply){sequence, *command, result};
        control_history_next = (control_history_next + 1U) % CONTROL_HISTORY_CAPACITY;
        if (control_history_count < CONTROL_HISTORY_CAPACITY) {
            ++control_history_count;
        }
        latest_control_sequence = sequence;
    }
    return result;
}

/* Queue a complete ACK and its optional status snapshots as one TX unit. */
static void send_reply(const MotorAck *ack, const MotorStatus *statuses, unsigned count) {
    uint8_t bytes[(MOTOR_COUNT + 1U) * PROTOCOL_MAX_FRAME_SIZE];
    ProtocolFrame frame;
    uint32_t sequence = tx_sequence;
    MotorMessage_EncodeAck(ack, sequence++, &frame);
    size_t size = Protocol_Encode(&frame, bytes, sizeof bytes);
    configASSERT(size != 0U);
    for (unsigned i = 0; i < count; ++i) {
        MotorMessage_EncodeStatus(&statuses[i], sequence++, &frame);
        size_t written = Protocol_Encode(&frame, &bytes[size], sizeof bytes - size);
        configASSERT(written != 0U);
        size += written;
    }
    if (Console_Queue(bytes, size)) {
        tx_sequence = sequence;
    }
}

/* Dispatch a CRC-verified request and send its binary response. */
static void process_frame(const ProtocolFrame *frame) {
    if (frame->id >= MOTOR_MSG_ACK) {
        return;
    }
    MotorCommand command;
    MotorAck ack = {
        .request_sequence = frame->sequence,
        .request_id = frame->id,
        .result = MotorMessage_DecodeCommand(frame, &command)
    };
    MotorStatus statuses[MOTOR_COUNT];
    unsigned count = 0;
    if (ack.result == MOTOR_RESULT_OK && command.id == MOTOR_MSG_GET_STATUS) {
        if (command.motor > MOTOR_COUNT) {
            ack.result = MOTOR_RESULT_INVALID_ARGUMENT;
        } else {
            unsigned first = command.motor ? command.motor - 1U : 0U;
            count = command.motor ? 1U : MOTOR_COUNT;
            configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
            for (unsigned i = 0; i < count; ++i) {
                statuses[i] = capture_status(first + i, frame->sequence);
            }
            configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
        }
    } else if (ack.result == MOTOR_RESULT_OK) {
        ack.result = control_request(&command, frame->sequence);
    }
    send_reply(&ack, statuses, count);
}

/* Calculate signed encoder movement across 16-bit or 32-bit rollover. */
static int32_t counter_delta(uint32_t current, uint32_t previous, unsigned bits) {
    if (bits == 16) {
        uint32_t diff = (current - previous) & 65535U;
        return diff <= 32767U ? (int32_t)diff : (int32_t)diff - 65536;
    }
    uint32_t diff = current - previous;
    return diff <= 0x7fffffffU ? (int32_t)diff : (int32_t)((int64_t)diff - 4294967296LL);
}

/* Start every PWM/encoder pair only after board GPIO and timer initialization. */
static void initialize_motors(void) {
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        MotorState *m = &motors[i];
        m->counts_per_rev = initial_encoder_calibration[i].counts_per_rev ?
            initial_encoder_calibration[i].counts_per_rev : 2096U;
        m->encoder_sign = initial_encoder_calibration[i].encoder_sign ?
            initial_encoder_calibration[i].encoder_sign : 1;
        m->counts_calibrated = initial_encoder_calibration[i].counts_per_rev >= 100U &&
            initial_encoder_calibration[i].counts_per_rev <= 20000U;
        m->sign_calibrated = initial_encoder_calibration[i].encoder_sign == 1 ||
            initial_encoder_calibration[i].encoder_sign == -1;
        m->fault = MOTOR_FAULT_NONE;
        stop(i);
        if (!Motor_Start(i)) {
            Error_Handler();
        }
        m->previous_counter = Motor_ReadEncoder(i);
        m->command_tick = Platform_Now();
    }
    auto_start_tick = Platform_Now();
    auto_armed = POSITION_AUTO_RUN;
}

/* Update encoder position and speed, then apply feedback for the active mode. */
static void sample_motor(unsigned i, uint32_t now, uint32_t elapsed) {
    MotorState *m = &motors[i];
    uint32_t counter = Motor_ReadEncoder(i);
    int32_t delta = counter_delta(counter, m->previous_counter, Motor_CounterBits(i));
    m->previous_counter = counter;
    m->position += delta;
    m->rpm = (float)delta * (float)m->encoder_sign * 60000.0f /
             ((float)m->counts_per_rev * (float)elapsed);
    if (m->braking) {
        m->still_samples = delta >= -2 && delta <= 2 ? m->still_samples + 1 : 0;
        if (now - m->brake_tick >= 300U && m->still_samples >= 3) {
            m->braking = 0;
            set_direction(i, m->pending_direction);
            m->integral = 0;
        } else if (now - m->brake_tick > 2000U) {
            trip(i, MOTOR_FAULT_SHAFT_NOT_STOPPED);
        }
    }
    if (m->mode == MOTOR_MODE_POSITION && !m->braking) {
        int64_t remaining = (m->target_count - m->position) * m->encoder_sign;
        int64_t tolerance = ((int64_t)m->counts_per_rev * POSITION_TOLERANCE_DEG + 359) / 360;
        if ((m->move_direction > 0 && remaining <= tolerance) ||
            (m->move_direction < 0 && remaining >= -tolerance)) {
            stop(i);
            m->position_done = 1;
            return;
        }
        if ((int64_t)delta * m->encoder_sign * m->move_direction < -2) {
            trip(i, MOTOR_FAULT_ENCODER_DIRECTION);
            return;
        }
        int64_t slow_counts = ((int64_t)m->counts_per_rev * POSITION_SLOW_WINDOW_DEG + 359) / 360;
        m->request_duty = llabs(remaining) <= slow_counts ?
            m->position_min_duty : m->position_max_duty;
        if (m->duty >= DUTY_MIN && delta == 0) {
            if (!m->no_feedback_tick) {
                m->no_feedback_tick = now;
            }
            if (now - m->no_feedback_tick >= POSITION_STALL_TIMEOUT_MS) {
                trip(i, MOTOR_FAULT_NO_ENCODER_MOTION);
            }
        } else {
            m->no_feedback_tick = 0;
        }
        return;
    }
    if (m->mode != MOTOR_MODE_SPEED || m->braking) {
        return;
    }
    float measured = m->rpm * (float)m->direction;
    if (measured < -3.0f) {
        trip(i, MOTOR_FAULT_ENCODER_DIRECTION);
        return;
    }
    float error = fabsf(m->target_rpm) - measured;
    float candidate = bound(m->integral + KI * error * ((float)elapsed / 1000.0f), 0, DUTY_MAX);
    float output = KP * error + candidate;
    if ((output >= 0 && output <= DUTY_MAX) ||
        (output > DUTY_MAX && error < 0) ||
        (output < 0 && error > 0)) {
        m->integral = candidate;
    }
    m->request_duty = bound(KP * error + m->integral, 0, DUTY_MAX);
    if (m->duty >= 20.0f && delta == 0) {
        if (!m->no_feedback_tick) {
            m->no_feedback_tick = now;
        }
        if (now - m->no_feedback_tick >= 1000U) {
            trip(i, MOTOR_FAULT_NO_ENCODER_MOTION);
        }
    } else {
        m->no_feedback_tick = 0;
    }
}

/* Clear a broken UART stream and stop all motors on a transport fault. */
static bool stop_on_rx_fault(void) {
    if (!Console_TakeRxFault()) {
        return false;
    }
    Protocol_Reset(&rx_parser);
    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    trip_all(MOTOR_FAULT_UART_RX);
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
    return true;
}

/* Read a bounded byte batch and discard a partial frame after an idle gap. */
static void read_commands(void) {
    if (stop_on_rx_fault()) {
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
            if (stop_on_rx_fault()) {
                return;
            }
            process_frame(&rx_parser.frame);
        }
    }
}

/* Run the configured angle sequence and advance after each completed move. */
static void service_app(uint32_t now) {
    if (auto_armed && now - auto_start_tick >= POSITION_AUTO_START_DELAY_MS) {
        auto_armed = 0;
        start_demo();
    }
    if (demo_active) {
        const PositionDemoStep *step = &position_demo_steps[demo_step];
        MotorState *m = &motors[step->motor_id - 1];
        if (demo_waiting && m->position_done) {
            m->position_done = 0;
            demo_waiting = 0;
            demo_pause_tick = now;
            if (++demo_step == position_demo_step_count) {
                demo_active = 0;
            }
        } else if (!demo_waiting && now - demo_pause_tick >= POSITION_DEMO_PAUSE_MS) {
            if (start_position_move(step->motor_id - 1, step->degrees,
                                    (float)step->max_duty_percent,
                                    (float)step->min_duty_percent) != MOTOR_RESULT_OK) {
                trip_all(MOTOR_FAULT_DEMO_START_FAILED);
            } else {
                demo_waiting = 1;
            }
        }
    }
}

/* Update one motor under the state lock so an all-motor stop is atomic. */
void App_RunMotorCycle(MotorId motor) {
    configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
    MotorState *m = &motors[motor];
    MotorTiming *timing = &motor_timing[motor];
    uint32_t now = Platform_Now();
    if (m->mode == MOTOR_MODE_POSITION && now - m->command_tick > POSITION_MOVE_TIMEOUT_MS) {
        trip(motor, MOTOR_FAULT_POSITION_TIMEOUT);
    } else if (m->mode && m->mode != MOTOR_MODE_POSITION && now - m->command_tick > COMMAND_TIMEOUT_MS) {
        trip(motor, MOTOR_FAULT_COMMAND_TIMEOUT);
    }
    uint32_t elapsed = now - timing->sample_tick;
    if (elapsed >= MOTOR_SAMPLE_PERIOD_MS) {
        timing->sample_tick = now;
        sample_motor(motor, now, elapsed);
    }
    float step = bound((float)(now - timing->ramp_tick) * 0.1f, 0, 10);
    timing->ramp_tick = now;
    if (m->mode && !m->braking) {
        m->duty = bound(m->duty + bound(m->request_duty - m->duty, -step, step),
                        0, DUTY_MAX);
        write_output(motor, m->duty);
    }
    timing->heartbeat = now;
    configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
}

/* Require a recent heartbeat from all six motor workers. */
static bool all_workers_alive(uint32_t now) {
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (now - motor_timing[i].heartbeat > MOTOR_WORKER_STALE_MS) {
            return false;
        }
    }
    return true;
}

/* Process commands, advance the demo, supervise workers, and send UART frames. */
static void service_task_entry(void *argument) {
    const ApplicationService *settings = argument;
    TickType_t wake = xTaskGetTickCount();
    MotorMotionEvent batch[MOTION_EVENT_CAPACITY - 1U];
    for (;;) {
        read_commands();
        configASSERT(xSemaphoreTake(control_mutex, portMAX_DELAY) == pdTRUE);
        uint32_t now = Platform_Now();
        bool healthy = all_workers_alive(now);
        if (!healthy) {
            trip_all(MOTOR_FAULT_WORKER_TIMEOUT);
        }
        service_app(now);
        unsigned event_count = drain_motion_events(batch);
        configASSERT(xSemaphoreGive(control_mutex) == pdTRUE);
        if (healthy) {
            Platform_RefreshWatchdog();
        }
        report_motion_events(batch, event_count);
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
    initialize_motors();
    uint32_t now = Platform_Now();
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
    TaskHandle_t task = xTaskCreateStatic(service_task_entry, name,
                                         APPLICATION_STACK_WORDS, &service, priority,
                                         service_stack, &service_task);
    configASSERT(task != NULL);
}
