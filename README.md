# NUCLEO-F446RE: six motors for a robot arm

Hardware: 3 DFRobot DRI0041 drivers, 6 FIT0185 motors with encoders,
direct GPIO-to-driver and direct encoder A/B connections; no interface ICs.
Nucleo uses USB, motor windings use external 12 V, and encoders use external 5 V.

**Current prototype: only Nucleo, DRI0041 drivers and FIT0185 motors. All signals are direct.**

Driver +5V/REF is connected to Nucleo 3.3 V, not the external encoder 5 V rail.
Encoder inputs are FT/FTf alternate-function pins with no internal pulls.
Power up USB before encoders; turn encoder power off before reset, reflash or USB removal.

English wiring sheets and connection list: [WIRING_DIRECT_CONTROL_EN.md](docs/WIRING_DIRECT_CONTROL_EN.md).
The pin table in `Core/Devices/Motor/motor.c` defines GPIO, PWM, and encoder routing.
Direct connection of all 18 driver inputs still requires measured GPIO current/logic-level validation before full-system operation. Driver 3.3 V compatibility alone is not a current-budget guarantee.
Read the [six-motor commissioning guide](docs/SIX_MOTOR_COMMISSIONING.md) before connecting hardware.

### Clone and build on Windows

```powershell
git clone https://github.com/NMinh-Bui/embedded_emergence.git
Set-Location embedded_emergence
```

Place the protocol repository checkout at `Core/protocols` so that
`Core/protocols/protocol.c` is available. Build from the firmware checkout.

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

For STM32CubeIDE 1.17, launch a workspace outside the cloned folder.
Select **File > Import > General > Existing Projects into Workspace**, then
select the cloned folder containing `.project` and `.cproject`. Select
**embedded_stm32**, leave **Copy projects into workspace** unchecked, and
choose **Finish**. Select the **Debug** configuration and build the project.

ARM GCC is found automatically from installed STM32CubeIDE or PATH.
Override the search with `-ToolchainBin 'C:\path\to\ARM\GCC\bin'`.
Flash `build/motor_f446re.hex` using ST-LINK and STM32CubeProgrammer.
Turn off motor 12 V and encoder 5 V before flashing, changing wires, resetting or debugging.

### FreeRTOS motor workers

The firmware runs one FreeRTOS worker per motor (M1–M6) and one application
task for UART commands, demo steps, logging, and watchdog supervision.
`APP_DRY_RUN` in `Core/config.h` selects `Dryrun` or `Democontrol` at build
time. The same file holds task priorities, stack sizes, and periods.
See the [RTOS architecture](docs/RTOS_ARCHITECTURE.md).

### USB-only dry run

The default build uses `APP_DRY_RUN = 1` in `Core/config.h`.
It runs the controller with simulated encoder counts while holding the driver
PWM and direction pins as inputs. The USART2 link reports motion starts and
stops as binary `MOTION_EVENT` frames with the Dry Run flag set.

Build and flash in CubeIDE. Open the **ST-LINK Virtual COM Port** at
**115200 baud, 8N1, no flow control**, then resume the CPU if the debugger pauses.
Use the [USB test guide](Core/protocols/README.md#usb-dry-run-test) to clear
any latched fault, run a timed duty command, and watch periodic status.
The simulator supplies feedback for duty control, speed control, and angle moves.

When the motor hardware is ready, set `APP_DRY_RUN` to `0`, rebuild and flash
to enable physical motor outputs. The demo timing is configured separately via
`POSITION_AUTO_RUN` in `Core/Application/Democontrol/democontrol.h`.

### Motor-control commands

USART2 uses a point-to-point binary protocol with a 32-bit sequence and CRC
on every frame. See the [message definitions and wire format](Core/protocols/README.md).
Use `SET_DUTY` for open-loop duty, `MOVE_RELATIVE` for a signed angle change,
`MOVE_ABSOLUTE` for a target from encoder zero, and `STOP` to stop all motors. `CLEAR_FAULT` clears the
latched motor fault. STM32 sends one telemetry frame covering all six motors every
2 seconds. Supply a motor selection mask followed by six records in M1–M6 order
for timed duty or speed settings, or relative angles and speed ceilings.
The ACK reports each motor result and the shared system error flags.

Each motor has independent PWM, direction, encoder, calibration and PI state.
Motor faults stop all six motors and latch an error. Commands can stop a
single motor with duty zero or all motors with `STOP`. Calibration set over
USART2 is stored in RAM until reset.

Edit `POSITION_DEMO_STEPS` in `Core/Application/Democontrol/democontrol.h` to set each step's motor ID, signed
relative output-shaft degrees, maximum PWM duty and near-target minimum duty. The configured sequence runs once, automatically,
15 seconds after startup; no serial terminal or command is needed. The default
example is M1 +10°, then M1 -10°, each with 25% maximum and 12%
near-target duty. Because the default slow window is 15°, these 10° steps
request the near-target 12% duty throughout; PWM still ramps from zero.
The accepted duty range is 5-80%, with minimum no greater than maximum.
A row such as `{1, 30, 100, 0}` is rejected and the sequence does not start;
PWM returns to zero automatically when the move finishes. M1's 2096-count / +1-sign calibration is
nominal and must be checked on the installed motor before loading the arm.
Demo 2 runs +10° and -10° on each motor in order. Edit
`POSITION_DEMO_ALL_MOTORS_STEPS` to change that scenario. Hardware runs require
valid encoder calibration on each selected motor, and Dry Run seeds a nominal
calibration for each simulated motor. Send `START_DEMO` with an empty payload
for the default, `01` for demo 1, or `02` for demo 2. `STOP` cancels a pending
or running sequence.
See the [angle control and debug guide](docs/ANGLE_CONTROL_DEBUG.md).
See the [wiring and flash guide](docs/WIRING_AND_FLASH_GUIDE_EN.pdf). The
[software architecture PDF](docs/SOFTWARE_ARCHITECTURE_EN.pdf) describes the
earlier single-loop firmware. The [RTOS architecture](docs/RTOS_ARCHITECTURE.md)
describes the current scheduler, layers, and worker configuration.
The editable LaTeX projects are in [latex_wiring_flash_guide](docs/latex_wiring_flash_guide)
and [latex_software_architecture](docs/latex_software_architecture).

These relative moves do not provide homing, absolute joint position, joint
limits, current sensing, gravity compensation or coordinated trajectories.
Driver electrical braking is not a guaranteed gravity-holding brake.
Support the arm mechanically during commissioning.

This is now an STM32CubeIDE managed-build C project for version 1.17.
Core, Drivers/HAL/Src, and Middlewares/FreeRTOS are compiled in place. Debug and Release use
STM32F446RETx, Cortex-M4, FPv4-SP-D16 / hard ABI, and the existing linker script.
Standard newlib is selected to support the 64-bit encoder count formatter.

See the [CubeIDE 1.17 import and build guide](docs/CUBEIDE_1_17.md).

An import error saying "overlaps the workspace location" means the workspace
and clone use the same folder. Switch to a separate workspace and import again.

CubeIDE outputs: Debug/embedded_stm32.elf, .hex, .bin.
Release outputs: Release/embedded_stm32.elf, .hex, .bin.
The original PowerShell build remains available and writes build/motor_f446re.*.

This project uses hand-written HAL initialization in `Core/Platform` and
`Core/Devices`. The separate CubeMX tutorial covers the peripheral setup.

For debug, select the project and create an STM32 C/C++ Application debug
configuration with ST-LINK/SWD. Turn off motor power before flashing/debugging.

Keep .project, .cproject, .settings and the source files in Git. .metadata,
Debug, Release and build are local generated files and are ignored.
Source licenses are in LICENSE and Licenses/.


To create a separate CubeMX project, see the [CubeIDE 1.17 setup guide](docs/CUBEIDE_1_17_FROM_SCRATCH.md).

## Naming conventions

- Use `Module_Operation` for project-owned C functions, including static
  helpers. For example, `App_Init`, `App_StartPositionMove` and
  `MotorMessage_DecodeCommand` use the module prefix from their headers.
- Use `snake_case` for variables, parameters and struct members, such as
  `motor_state`, `target_count` and `max_rpm_x100`. Include units where
  they clarify the value.
- Use `PascalCase` for project types such as `MotorState` and
  `ProtocolFrame`, and `UPPER_SNAKE_CASE` for macros and enum constants.
- Follow the names required by runtime APIs for entry points and callbacks
  such as `main`, `USART2_IRQHandler` and `HAL_UART_RxCpltCallback`.
