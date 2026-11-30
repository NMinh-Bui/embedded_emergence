/* Six independent motor controllers with relative output-shaft angle moves. */
#include "app.h"
#include "motor_hw.h"
#include "position_demo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

extern UART_HandleTypeDef huart2;
extern void Error_Handler(void);

#define DUTY_MAX 80.0f
#define DUTY_MIN 5.0f
#define COMMAND_TIMEOUT_MS 10000U
#define RX_MASK 255U
#define KP 0.60f
#define KI 0.60f
#define MODE_DUTY 1
#define MODE_SPEED 2
#define MODE_POSITION 3

typedef struct {
    uint32_t previous_counter, command_tick, brake_tick, no_feedback_tick;
    int64_t position, target_count;
    float rpm, duty, request_duty, target_rpm, integral;
    float position_max_duty, position_min_duty;
    unsigned counts_per_rev;
    int encoder_sign, counts_calibrated, sign_calibrated;
    int direction, pending_direction, braking, still_samples, mode;
    int move_direction, position_done;
    const char *fault;
} MotorState;

static MotorState motors[MOTOR_COUNT];
static uint8_t rx_byte;
static volatile uint8_t ring[256];
static volatile uint32_t wr, rd, rx_fault;
static char line[64];
static unsigned line_len;
static uint32_t sample_tick, print_tick, ramp_tick;
static unsigned print_motor, status_requested;
static unsigned fault_source;
static unsigned demo_active, demo_step, demo_waiting, auto_armed;
static uint32_t demo_pause_tick, auto_start_tick;

static float bound(float x, float low, float high) {
    return x < low ? low : x > high ? high : x;
}

static int sign_of(float x) {
    return x > 0 ? 1 : x < 0 ? -1 : 0;
}

static void send_text(const char *text) {
    HAL_UART_Transmit(&huart2, (uint8_t *)text, (uint16_t)strlen(text), 50);
}

/* Use the same PWM period as timer initialization; no duplicated tick scale. */
static void write_output(unsigned i, float percent) {
    const MotorHardware *h = &motor_hw[i];
    const uint32_t compare = percent >= DUTY_MIN
        ? (uint32_t)(percent * ((float)MOTOR_PWM_PERIOD_TICKS / 100.0f))
        : 0U;
#if MOTOR_DRY_RUN
    const uint32_t previous_compare = __HAL_TIM_GET_COMPARE(h->pwm, h->channel);
#endif
    __HAL_TIM_SET_COMPARE(h->pwm, h->channel, compare);
#if MOTOR_DRY_RUN
    if (compare != previous_compare) {
        char message[80];
        const unsigned long hundredths = compare * 10000UL / MOTOR_PWM_PERIOD_TICKS;
        snprintf(message, sizeof message, "[DRY RUN] M%u PWM %lu.%02lu%% (CCR=%lu)\r\n",
                 i + 1U, hundredths / 100UL, hundredths % 100UL, (unsigned long)compare);
        send_text(message);
    }
#endif
}

static void write_direction(unsigned i, int direction) {
#if MOTOR_DRY_RUN
    if (direction != motors[i].direction) {
        char message[64];
        snprintf(message, sizeof message, "[DRY RUN] M%u direction=%d\r\n",
                 i + 1U, direction);
        send_text(message);
    }
#else
    const MotorHardware *h = &motor_hw[i];
    HAL_GPIO_WritePin(h->in1_port, h->in1_pin, direction > 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(h->in2_port, h->in2_pin, direction < 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

static void pins_brake(unsigned i) {
    write_output(i, 0);
    write_direction(i, 0);
}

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

static void stop_all(void) {
    auto_armed = demo_active = 0;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        stop(i);
    }
}

static void trip_all(const char *reason) {
    stop_all();
    fault_source = 0;
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        motors[i].fault = reason;
    }
#if MOTOR_DRY_RUN
    char message[80];
    snprintf(message, sizeof message, "[DRY RUN] All motors stopped: %s\r\n", reason);
    send_text(message);
#endif
}

static void trip(unsigned i, const char *reason) {
    trip_all(reason);
    fault_source = i + 1;
}

static void set_direction(unsigned i, int next) {
    write_direction(i, next);
    motors[i].direction = next;
}

static void status(unsigned i) {
    MotorState *m = &motors[i];
    char msg[180];
    snprintf(msg, sizeof msg,
        "M%u mode=%d duty=%ld dir=%d rpm_x100=%ld raw_count=%lld target=%lld cpr=%u cal=%d/%d fault=%s src=%u\r\n",
        i + 1, m->mode, (long)m->duty, m->direction, (long)(m->rpm * 100),
        (long long)m->position, (long long)m->target_count, m->counts_per_rev,
        m->counts_calibrated, m->sign_calibrated, m->fault, fault_source);
    send_text(msg);
}

static void skip_space(const char **p) {
    while (isspace((unsigned char)**p)) {
        ++*p;
    }
}

static int number(const char **p, long *v) {
    skip_space(p);
    if (!**p) {
        return 0;
    }
    errno = 0;
    char *end;
    *v = strtol(*p, &end, 10);
    if (end == *p || errno == ERANGE) {
        return 0;
    }
    *p = end;
    return 1;
}

/* Positive degrees mean IN1 forward; negative degrees mean IN2 reverse.
 * Position is relative to the current encoder count, never an absolute joint angle.
 */
static int valid_position_duty(float max_duty, float min_duty) {
    return max_duty >= DUTY_MIN && max_duty <= DUTY_MAX &&
           min_duty >= DUTY_MIN && min_duty <= max_duty;
}

static int start_position_move(unsigned i, long degrees, float max_duty, float min_duty) {
    MotorState *m = &motors[i];
    if (m->mode || !m->counts_calibrated || !m->sign_calibrated ||
        strcmp(m->fault, "none") || degrees == 0 ||
        degrees < -POSITION_MAX_ANGLE_DEG || degrees > POSITION_MAX_ANGLE_DEG ||
        !valid_position_duty(max_duty, min_duty)) {
        return 0;
    }
    uint64_t counts = ((uint64_t)labs(degrees) * m->counts_per_rev + 180U) / 360U;
    if (!counts) {
        return 0;
    }
    int direction = degrees > 0 ? 1 : -1;
    m->target_count = m->position + (int64_t)counts * direction * m->encoder_sign;
    m->move_direction = direction;
    m->position_done = 0;
    m->mode = MODE_POSITION;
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
    m->brake_tick = HAL_GetTick();
    m->still_samples = 0;
    m->command_tick = HAL_GetTick();
    return 1;
}

static int start_demo(void) {
    if (demo_active) {
        return 0;
    }
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (motors[i].mode || strcmp(motors[i].fault, "none")) {
            return 0;
        }
    }
    for (unsigned step = 0; step < POSITION_DEMO_STEP_COUNT; ++step) {
        const PositionDemoStep *p = &position_demo_steps[step];
        if (p->motor_id < 1 || p->motor_id > MOTOR_COUNT || !p->degrees ||
            p->degrees < -POSITION_MAX_ANGLE_DEG || p->degrees > POSITION_MAX_ANGLE_DEG ||
            !valid_position_duty((float)p->max_duty_percent,
                                 (float)p->min_duty_percent) ||
            !motors[p->motor_id - 1].counts_calibrated ||
            !motors[p->motor_id - 1].sign_calibrated) {
            return 0;
        }
    }
    demo_step = demo_waiting = 0;
    demo_pause_tick = HAL_GetTick() - POSITION_DEMO_PAUSE_MS;
    demo_active = 1;
    return 1;
}

static void command(const char *text) {
    skip_space(&text);
    if (!*text) {
        return;
    }
    auto_armed = 0; /* A manual command cancels the pending automatic start. */
    char cmd = (char)toupper((unsigned char)*text++);
    skip_space(&text);
    if ((cmd == 'K' || cmd == '?' || cmd == 'X' || cmd == 'P') && !*text) {
        if (cmd == '?') {
            status_requested = 0x3f;
        } else if (cmd == 'P') {
            send_text(start_demo()
                          ? "demo started\r\n"
                          : "demo needs stopped motors, no faults, valid steps and calibration\r\n");
        } else if (cmd == 'X') {
            stop_all();
            fault_source = 0;
            for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
                motors[i].fault = "none";
            }
            send_text("all faults cleared; all stopped\r\n");
        } else {
            for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
                motors[i].command_tick = HAL_GetTick();
            }
        }
        return;
    }
    long id, value = 0;
    if (!number(&text, &id) || id < 1 || id > MOTOR_COUNT) {
        send_text("motor ID must be 1..6\r\n");
        return;
    }
    unsigned i = (unsigned)id - 1;
    MotorState *m = &motors[i];
    int needs_value = cmd == 'D' || cmd == 'R' || cmd == 'A' || cmd == 'C' || cmd == 'E';
    if (needs_value && !number(&text, &value)) {
        send_text("missing/invalid value\r\n");
        return;
    }
    skip_space(&text);
    if (*text) {
        send_text("unexpected trailing argument\r\n");
        return;
    }
    if (cmd == '?') {
        status_requested |= 1U << i;
        return;
    }
    if (cmd == 'K') {
        m->command_tick = HAL_GetTick();
        return;
    }
    if (demo_active) {
        send_text("send S to stop the demo first\r\n");
        return;
    }
    if (cmd == 'Z') {
        if (m->mode) {
            send_text("stop this motor before Z\r\n");
            return;
        }
        m->position = m->target_count = 0;
        m->position_done = 0;
        send_text("motor raw_count zeroed\r\n");
        return;
    }
    if (cmd == 'C' || cmd == 'E') {
        if (m->mode) {
            send_text("stop this motor before calibration\r\n");
            return;
        }
        if (cmd == 'C' && value >= 100 && value <= 20000) {
            m->counts_per_rev = (unsigned)value;
            m->counts_calibrated = 1;
        } else if (cmd == 'E' && (value == 1 || value == -1)) {
            m->encoder_sign = (int)value;
            m->sign_calibrated = 1;
        } else {
            send_text("C range 100..20000; E must be +1/-1\r\n");
            return;
        }
        send_text("motor calibration set (RAM only)\r\n");
        return;
    }
    if (cmd == 'A') {
        if (!start_position_move(i, value, POSITION_FAST_DUTY, POSITION_SLOW_DUTY)) {
            send_text("A: stopped motor, C/E calibration, no fault, angle +/-1..360 required\r\n");
        } else {
            send_text("relative angle move accepted\r\n");
        }
        return;
    }
    if (cmd != 'D' && cmd != 'R') {
        send_text("unknown command\r\n");
        return;
    }
    if (value == 0) {
        stop(i);
        return;
    }
    if (strcmp(m->fault, "none")) {
        send_text("fix cause, then X to clear all\r\n");
        return;
    }
    if ((cmd == 'D' && (value < -80 || value > 80 || labs(value) < 5)) ||
        (cmd == 'R' && (value < -60 || value > 60))) {
        send_text("D: +/-5..80 or 0; R: -60..60\r\n");
        return;
    }
    if (cmd == 'R' && (!m->counts_calibrated || !m->sign_calibrated)) {
        send_text("set C and E for this motor first\r\n");
        return;
    }
    m->integral = 0;
    m->mode = cmd == 'D' ? MODE_DUTY : MODE_SPEED;
    m->request_duty = m->mode == MODE_DUTY ? fabsf((float)value) : 0;
    m->target_rpm = m->mode == MODE_SPEED ? (float)value : 0;
    int next = sign_of((float)value);
    if (next != m->direction) {
        pins_brake(i);
        m->duty = 0;
        m->direction = 0;
        m->braking = 1;
        m->pending_direction = next;
        m->brake_tick = HAL_GetTick();
        m->still_samples = 0;
    }
    m->command_tick = HAL_GetTick();
    m->no_feedback_tick = 0;
    send_text("accepted; K refreshes 10 s timeout\r\n");
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
    if (uart->Instance != USART2) {
        return;
    }
    uint32_t next = (wr + 1U) & RX_MASK;
    if (next == rd) {
        rx_fault = 1;
    } else {
        ring[wr] = rx_byte;
        __DMB();
        wr = next;
    }
    if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
        rx_fault = 1;
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
    if (uart->Instance != USART2) {
        return;
    }
    rx_fault = 1;
    HAL_UART_AbortReceive(uart);
    HAL_UART_Receive_IT(uart, &rx_byte, 1);
}

static int32_t counter_delta(uint32_t current, uint32_t previous, unsigned bits) {
    if (bits == 16) {
        uint32_t diff = (current - previous) & 65535U;
        return diff <= 32767U ? (int32_t)diff : (int32_t)diff - 65536;
    }
    uint32_t diff = current - previous;
    return diff <= 0x7fffffffU ? (int32_t)diff : (int32_t)((int64_t)diff - 4294967296LL);
}

/* Start every PWM/encoder pair only after board GPIO and timer initialization. */
void App_Init(void) {
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        MotorState *m = &motors[i];
        const MotorHardware *h = &motor_hw[i];
        m->counts_per_rev = initial_encoder_calibration[i].counts_per_rev ?
            initial_encoder_calibration[i].counts_per_rev : 2096U;
        m->encoder_sign = initial_encoder_calibration[i].encoder_sign ?
            initial_encoder_calibration[i].encoder_sign : 1;
        m->counts_calibrated = initial_encoder_calibration[i].counts_per_rev >= 100U &&
            initial_encoder_calibration[i].counts_per_rev <= 20000U;
        m->sign_calibrated = initial_encoder_calibration[i].encoder_sign == 1 ||
            initial_encoder_calibration[i].encoder_sign == -1;
        m->fault = "none";
        stop(i);
        if (HAL_TIM_PWM_Start(h->pwm, h->channel) != HAL_OK ||
            HAL_TIM_Encoder_Start(h->encoder, TIM_CHANNEL_ALL) != HAL_OK) {
            Error_Handler();
        }
        m->previous_counter = __HAL_TIM_GET_COUNTER(h->encoder);
        m->command_tick = HAL_GetTick();
    }
    sample_tick = print_tick = ramp_tick = auto_start_tick = HAL_GetTick();
    auto_armed = POSITION_AUTO_RUN;
    if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
        Error_Handler();
    }
#if MOTOR_DRY_RUN
    send_text("[DRY RUN] Motor PWM and direction pins held as inputs\r\n");
#endif
    send_text(POSITION_AUTO_RUN ?
        "6 motors STOPPED; configured angle sequence starts after delay. S cancels.\r\n" :
        "6 motors STOPPED; P starts configured angle sequence.\r\n");
}

static void sample_motor(unsigned i, uint32_t now, uint32_t elapsed) {
    MotorState *m = &motors[i];
    const MotorHardware *h = &motor_hw[i];
    uint32_t counter = __HAL_TIM_GET_COUNTER(h->encoder);
    int32_t delta = counter_delta(counter, m->previous_counter, h->counter_bits);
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
            trip(i, "shaft_not_stopped");
        }
    }
    if (m->mode == MODE_POSITION && !m->braking) {
        int64_t remaining = (m->target_count - m->position) * m->encoder_sign;
        int64_t tolerance = ((int64_t)m->counts_per_rev * POSITION_TOLERANCE_DEG + 359) / 360;
        if ((m->move_direction > 0 && remaining <= tolerance) ||
            (m->move_direction < 0 && remaining >= -tolerance)) {
            stop(i);
            m->position_done = 1;
            send_text("relative angle move complete\r\n");
            return;
        }
        if ((int64_t)delta * m->encoder_sign * m->move_direction < -2) {
            trip(i, "encoder_direction");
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
                trip(i, "no_encoder_motion");
            }
        } else {
            m->no_feedback_tick = 0;
        }
        return;
    }
    if (m->mode != MODE_SPEED || m->braking) {
        return;
    }
    float measured = m->rpm * (float)m->direction;
    if (measured < -3.0f) {
        trip(i, "encoder_direction");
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
            trip(i, "no_encoder_motion");
        }
    } else {
        m->no_feedback_tick = 0;
    }
}

void App_Poll(void) {
    if (rx_fault) {
        trip_all("uart_rx");
        rx_fault = 0;
    }
    while (rd != wr) {
        char c = (char)ring[rd];
        rd = (rd + 1U) & RX_MASK;
        if (c == 'S' || c == 's') {
            stop_all();
            line_len = 0;
            send_text("ALL STOPPED\r\n");
        } else if (c == '\r' || c == '\n') {
            if (line_len) {
                line[line_len] = 0;
                command(line);
                line_len = 0;
            }
        } else if (line_len < sizeof line - 1) {
            line[line_len++] = c;
        } else {
            line_len = 0;
            trip_all("command_too_long");
        }
    }
    uint32_t now = HAL_GetTick();
    if (auto_armed && now - auto_start_tick >= POSITION_AUTO_START_DELAY_MS) {
        auto_armed = 0;
        send_text(start_demo() ? "configured angle sequence started\r\n" :
            "auto-start blocked: check steps, faults and source calibration\r\n");
    }
    for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
        if (motors[i].mode == MODE_POSITION &&
            now - motors[i].command_tick > POSITION_MOVE_TIMEOUT_MS) {
            trip(i, "position_timeout");
        } else if (motors[i].mode && motors[i].mode != MODE_POSITION &&
                 now - motors[i].command_tick > COMMAND_TIMEOUT_MS) {
            trip(i, "command_timeout");
        }
    }
    if (now - sample_tick >= 100U) {
        uint32_t elapsed = now - sample_tick;
        sample_tick = now;
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            sample_motor(i, now, elapsed);
        }
    }
    if (demo_active) {
        const PositionDemoStep *step = &position_demo_steps[demo_step];
        MotorState *m = &motors[step->motor_id - 1];
        if (demo_waiting && m->position_done) {
            m->position_done = 0;
            demo_waiting = 0;
            demo_pause_tick = now;
            if (++demo_step == POSITION_DEMO_STEP_COUNT) {
                demo_active = 0;
                send_text("demo complete\r\n");
            }
        } else if (!demo_waiting && now - demo_pause_tick >= POSITION_DEMO_PAUSE_MS) {
            if (!start_position_move(step->motor_id - 1, step->degrees,
                                     (float)step->max_duty_percent,
                                     (float)step->min_duty_percent)) {
                trip_all("demo_start_failed");
            } else {
                demo_waiting = 1;
            }
        }
    }
    if (now - ramp_tick >= 20U) {
        float step = bound((float)(now - ramp_tick) * 0.1f, 0, 10);
        ramp_tick = now;
        for (unsigned i = 0; i < MOTOR_COUNT; ++i) {
            MotorState *m = &motors[i];
            if (m->mode && !m->braking) {
                m->duty = bound(m->duty + bound(m->request_duty - m->duty, -step, step),
                                0, DUTY_MAX);
                write_output(i, m->duty);
            }
        }
    }
    /* One status line per poll interval: prevents six UART messages stalling control. */
    if (now - print_tick >= 100U) {
        print_tick = now;
        unsigned i = print_motor;
        if (status_requested) {
            for (i = 0; i < MOTOR_COUNT; ++i) {
                if (status_requested & (1U << i)) {
                    break;
                }
            }
            status_requested &= ~(1U << i);
        } else {
            print_motor = (print_motor + 1U) % MOTOR_COUNT;
        }
        status(i);
    }
}
