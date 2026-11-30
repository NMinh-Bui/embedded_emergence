# NUCLEO-F446RE: six motors for a robot arm

Hardware: 3 DFRobot DRI0041 drivers, 6 FIT0185 motors with encoders,
direct GPIO-to-driver and direct encoder A/B connections; no interface ICs.
Nucleo uses USB, motor windings use external 12 V, and encoders use external 5 V.

**Current prototype: only Nucleo, DRI0041 drivers and FIT0185 motors. All signals are direct.**

Driver +5V/REF is connected to Nucleo 3.3 V, not the external encoder 5 V rail.
Encoder inputs are FT/FTf alternate-function pins with no internal pulls.
Power up USB before encoders; turn encoder power off before reset, reflash or USB removal.

English wiring sheets and connection list: [WIRING_DIRECT_CONTROL_EN.md](docs/WIRING_DIRECT_CONTROL_EN.md).
GPIO initialization and motor control now share one complete pin table in Core/Src/motor_hw.c; the physical pinout is preserved.
Direct connection of all 18 driver inputs still requires measured GPIO current/logic-level validation before full-system operation. Driver 3.3 V compatibility alone is not a current-budget guarantee.
Read the [six-motor commissioning guide](docs/SIX_MOTOR_COMMISSIONING.md) before connecting hardware.

### Clone and build on Windows

```powershell
git clone https://github.com/NMinh-Bui/embedded_emergence.git
Set-Location embedded_emergence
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

### USB-only dry run

The default build uses `MOTOR_DRY_RUN = 1` in `Core/Inc/motor_hw.h`.
It starts the PWM and encoder timers, accepts serial commands and runs the
configured demo. The PWM timer compares update internally, while the driver
PWM and direction pins stay configured as inputs with pull-downs. The
`[DRY RUN]` log shows changes in PWM and direction and reports faults.

Build and flash in CubeIDE. Open the **STLink Virtual COM Port** at
**115200 baud, 8N1, no flow control** and resume the CPU if the debugger pauses.
With the default source settings, wait 15 seconds for the first angle step, or
send `D 1 20` followed by Enter to exercise the PWM path without encoder feedback.
The command cancels the pending automatic demo. Send `S` to stop.
A complete angle move requires encoder feedback. With a stationary encoder count,
the existing `no_encoder_motion` fault stops the angle step.

When the motor hardware is ready, set `MOTOR_DRY_RUN` to `0`, rebuild and flash
to enable physical motor outputs. The demo timing is configured separately via
`POSITION_AUTO_RUN` in `Core/Inc/position_demo.h`.

### Motor-control commands

Serial: 115200 8N1, no flow control. One command per line:

| Command | Action |
|---|---|
| D 1 20 | Motor 1 at 20% duty |
| D 6 -20 | Motor 6 in reverse at 20% duty |
| D 2 0 | Stop motor 2 only |
| S | Stop all six motors |
| C 1 2096 | Set physically verified encoder counts/output revolution for M1 |
| E 1 1 | Set M1 encoder direction (+1 or -1) |
| R 1 20 | M1 target 20 RPM; C/E required first |
| A 1 30 / A 1 -30 | Optional serial move of M1 output shaft by relative degrees; valid source or RAM calibration required |
| P | Optional serial rerun of the angle sequence in `Core/Inc/position_demo.h` |
| Z 1 | Zero M1 raw count while stopped |
| K / K 1 | Refresh all / selected 10-second timeouts |
| X | Clear all latched faults and remain stopped |
| ? / ? 1 | Request all / selected motor status |

Each motor has independent PWM, direction, encoder, calibration and PI state.
Any motor fault/timeout stops and latches all six motors. S and D n 0 are
ordinary stop commands, not faults. Calibration is RAM only and lost at reset.

Edit `Core/Inc/position_demo.h` to set each step's motor ID, signed
relative output-shaft degrees, maximum PWM duty and near-target minimum duty. The configured sequence runs once, automatically,
15 seconds after startup; no serial terminal or command is needed. The default
example is M1 +10°, then M1 -10°, each with 25% maximum and 12%
near-target duty. Because the default slow window is 15°, these 10° steps
request the near-target 12% duty throughout; PWM still ramps from zero.
The accepted duty range is 5-80%, with minimum no greater than maximum.
A row such as `{1, 30, 100, 0}` is rejected and the sequence does not start;
PWM returns to zero automatically when the move finishes. M1's 2096-count / +1-sign calibration is
nominal and must be checked on the installed motor before loading the arm.
Other motors need their source calibration set before they can be used in the
sequence. `S` cancels a pending or running sequence; `P` can rerun it manually.
See the [angle control and debug guide](docs/ANGLE_CONTROL_DEBUG.md).
See the [wiring and flash guide](docs/WIRING_AND_FLASH_GUIDE_EN.pdf) and [software architecture](docs/SOFTWARE_ARCHITECTURE_EN.pdf). The PDFs cover the hardware setup and controller architecture. For the current dry-run default, follow the README section above. Their editable LaTeX projects are in [latex_wiring_flash_guide](docs/latex_wiring_flash_guide) and [latex_software_architecture](docs/latex_software_architecture).

These relative moves do not provide homing, absolute joint position, joint
limits, current sensing, gravity compensation or coordinated trajectories.
Driver electrical braking is not a guaranteed gravity-holding brake.
Support the arm mechanically during commissioning.

This is now an STM32CubeIDE managed-build C project for version 1.17.
Core/Src and Drivers/HAL/Src are compiled in place. Debug and Release use
STM32F446RETx, Cortex-M4, FPv4-SP-D16 / hard ABI, and the existing linker script.
Standard newlib is selected to support the 64-bit encoder count formatter.

See the [CubeIDE 1.17 import and build guide](docs/CUBEIDE_1_17.md).

An import error saying "overlaps the workspace location" means the workspace
and clone use the same folder. Switch to a separate workspace and import again.

CubeIDE outputs: Debug/embedded_stm32.elf, .hex, .bin.
Release outputs: Release/embedded_stm32.elf, .hex, .bin.
The original PowerShell build remains available and writes build/motor_f446re.*.

This project does not contain a CubeMX .ioc configuration: peripheral setup
is in the existing main.c. CubeIDE can edit/build/debug it; there is no CubeMX
pinout editor for this source project yet. Do not generate another main.c over it.

For debug, select the project and create an STM32 C/C++ Application debug
configuration with ST-LINK/SWD. Turn off motor power before flashing/debugging.

Keep .project, .cproject, .settings and the source files in Git. .metadata,
Debug, Release and build are local generated files and are ignored.
Source licenses are in LICENSE and Licenses/.


To create a separate CubeMX project, see the [CubeIDE 1.17 setup guide](docs/CUBEIDE_1_17_FROM_SCRATCH.md).
