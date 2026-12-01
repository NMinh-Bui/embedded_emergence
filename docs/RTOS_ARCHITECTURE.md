# FreeRTOS architecture

The NUCLEO-F446RE runs FreeRTOS Kernel V11.2.0 using the GCC Cortex-M4F port.
The code follows the layer boundaries of the reference LiDAR project, with
transport handled by Platform. `Core/main.c` initializes the layers, creates
each task explicitly, and starts the scheduler. The application, motor,
console, and platform C files include `Core/library.h`, which loads the
standard, HAL, FreeRTOS, and project headers. `Core/config.h` holds the mode
and task settings.

Each layer stores its C sources and headers together. The startup assembly,
HAL configuration, newlib stubs, and CMSIS system source live in
`Core/Platform/STM32`. `FreeRTOSConfig.h` lives in `Core/Platform`.

| Layer | Main files | Owns |
|---|---|---|
| Application | `Core/Application/app.c`, `Dryrun/`, `Democontrol/` | Motion state, duty and speed control, relative angle demo, command handling, reporting, supervision |
| Devices | `Core/Devices/Motor/motor.c` and `motor.h` | Motor workers, pin table, PWM and encoder timers, directional GPIO, output shutdown |
| Platform | `Core/Platform/platform.c`, `Console/`, `FreeRTOSConfig.h` | HAL, clocks, SysTick, UART receive and transmit, hardware watchdog, startup, fatal errors |

Edit `POSITION_DEMO_STEPS`, `POSITION_DEMO_ALL_MOTORS_STEPS`, and `POSITION_ENCODER_CALIBRATION` in
`Core/Application/Democontrol/democontrol.h`. Both application modes use
the tables defined in `democontrol.c`.

Application calls Devices for motor I/O and Platform for time and console I/O.
Devices uses HAL and the Platform fatal handler. FreeRTOS sources live in
`Middlewares/FreeRTOS` with their upstream license and revision.

## Task layout

| Tasks | Responsibility | Period | Priority | Stack per task |
|---|---|---|---|---|
| `Motor1` through `Motor6` | One motor per worker, including encoder feedback, control calculation, and PWM | 20 ms control, 20 ms position samples or 100 ms otherwise | 2 | 256 words (1 KiB) |
| `Dryrun` or `Democontrol` | UART, angle sequence, status, and worker watchdog checks | 5 ms target | 1 | 1024 words (4 KiB) |

The project creates seven tasks and FreeRTOS creates its idle task.
`APP_DRY_RUN = 1` selects `Dryrun` and `APP_DRY_RUN = 0` selects
`Democontrol`. Both application wrappers use the same service loop and only
the selected wrapper runs. The six workers share one entry point, with
independent sample, ramp, and heartbeat timestamps.

## Command, status, and stop paths

USART2 receives bytes into a bounded ring in its interrupt. The application
task feeds them to the streaming parser in `Core/protocols` and dispatches
complete CRC-verified commands. One priority-inheritance mutex serializes
motor state and output changes. It lets a worker stop and latch all six motors
before another worker applies PWM. The application task captures requested
all six states every 2 seconds and gathers motion events under the mutex. It encodes and queues frames
after releasing it. USART2 transmits in the background using interrupts.
See the [protocol reference](../Core/protocols/README.md).

The service refreshes IWDG only while all motor workers have reported progress
within 150 ms. A stale worker stops all motors once the service can acquire
the mutex. IWDG also covers a deadlocked mutex or an unresponsive service.
SysTick supplies the 1 ms HAL tick and FreeRTOS tick once scheduling starts.
The UART interrupt does not call RTOS APIs.

Use `APP_DRY_RUN = 1` in `Core/config.h` to test with USB only. The controller
passes duty and direction to the software motor simulator while holding the
driver pins as inputs. The same sampling and motion logic consumes simulated
encoder counts. Binary `MOTION_EVENT` frames report start and stop transitions.
A single `MOTOR_TELEMETRY` frame carries all six states. `START_DEMO` selects a scenario from
the registry in `democontrol.c`.

## Pub-sub decision

The LiDAR pipeline shares complex sensor streams among several independent
consumers. Here the console targets individual motor IDs, one service owns the
log, and global stop needs coordinated state changes. The bounded motion event
ring feeds the application task directly.
