# Configure angle moves, flash, and debug

The NUCLEO-F446RE controls six FIT0185 motors through three DRI0041 drivers.
The source-configured demo runs once after 15 seconds of CPU run time by
default. A breakpoint pauses the firmware's tick. The default firmware build
uses dry run, so it runs the controller and sends binary motion events while holding the
motor output pins as inputs.

## Configure the angle sequence

Open `Core/Application/Democontrol/democontrol.h` and edit the rows in
`POSITION_DEMO_STEPS`. Keep the backslash at the end of each continued line.

```c
#define POSITION_DEMO_STEPS { \
    {1,  10, 25, 12}, \
    {1, -10, 25, 12} \
}
```

Each row contains `{motor_id, degrees, max_duty_percent, min_duty_percent}`.
Motor IDs range from 1 to 6. Positive values select the first direction input
and negative values select the second. Each move is relative to the gearbox
output shaft position at the start of that step. Use a nonzero angle with a
magnitude of at most 360 degrees. Keep at least one row in the sequence.

Both duties must be between 5% and 80%, and the minimum may not exceed the
maximum. `{1, 30, 80, 5}` is accepted. `{1, 30, 100, 0}` prevents the whole
sequence from starting. These values are PWM percentages. The firmware ramps
up from 0% and returns to 0% when the move finishes.

The controller requests the minimum duty within `POSITION_SLOW_WINDOW_DEG`
(15 degrees by default), and the maximum outside that window. The default
10-degree steps therefore request 12% throughout. The default encoder tolerance
is 2 degrees. `POSITION_FAST_DUTY` and `POSITION_SLOW_DUTY` apply when the
`MOVE_RELATIVE` message starts a displacement. Use `MOVE_ABSOLUTE` to
move to a target measured from the current encoder zero. The demo uses the
limits in each row.
Set `POSITION_AUTO_RUN` to `0` to disable the automatic start, or change
`POSITION_AUTO_START_DELAY_MS` to adjust the 15-second delay.

`POSITION_ENCODER_CALIBRATION` stores `{counts_per_rev, encoder_sign}` for
M1 through M6. M1 defaults to a nominal 2096 counts per output-shaft revolution
and an assumed sign of +1. Measure both values on the actual motor before
attaching a load. Check the sign if a move reports `encoder_direction`.
Set the measured calibration for M2 through M6 before adding them to the demo.

## Build and run

1. Test over USB with `APP_DRY_RUN = 1` in `Core/config.h`. Save the
   edited configuration, build Debug, and flash following the
   [CubeIDE guide](CUBEIDE_1_17.md).
2. Resume the CPU with F8 if the debugger stops at `main()`. Open the ST-LINK
   Virtual COM Port at 115200 baud, 8N1, with no flow control. Use the
   [USB test guide](../Core/protocols/README.md#usb-dry-run-test) to clear
   faults, run a timed duty test, and watch simulated readings in telemetry.
   The same controller consumes those counts to finish angle moves and demos.
3. For physical motion, support the arm, start with one unloaded motor, and
   follow the [wiring and power sequence](WIRING_DIRECT_CONTROL_EN.md).
   Set `APP_DRY_RUN` to `0`, then rebuild and flash with both external
   supplies off. After initialization, turn on encoder 5 V before motor
   12 V and before the automatic demo starts.
4. After changing angle or duty values, rebuild and flash again. A reset
   reruns the values in the last flashed build.

Switch off motor 12 V before halting or stepping the CPU. Turn off 12 V
and then encoder 5 V before resetting, flashing, or disconnecting USB.

## Inspect the controller

With motor power off, set a breakpoint in `App_StartPositionMove()` or
`App_SampleMotor()`. Inspect `motors[0]` for M1. Useful fields include
`position`, `target_count`, `mode`, `duty`, `position_max_duty`,
`position_min_duty`, and `fault`. Global variables `demo_step` and `auto_armed`
show the sequence state. Mode 0 means stopped and mode 3 means angle control.
Use Live Expressions or serial status to observe a running controller without
halting it. `START_DEMO` accepts an empty payload for the default scenario,
`01` for M1 in both directions, or `02` for all six motors in order.
Telemetry refreshes all six motor snapshots every 2 seconds. A new control
request during the delay cancels the automatic start.

The controller uses relative output-shaft counts. The prototype does not home
the arm, enforce joint limits, measure current, compensate for gearbox backlash,
or support the load after motor power is removed. One motor fault stops all six.
