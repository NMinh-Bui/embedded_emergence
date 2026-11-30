# Commission the six-motor prototype

Use the [direct wiring guide](WIRING_DIRECT_CONTROL_EN.md) for power connections,
header and timer assignments, and the [68-wire list](wiring_68_wires_en.csv).
Each line in the [combined drawing](six_motor_wiring.png) represents one physical
wire. The three panels share one Nucleo. The current labels W001-W068 supersede
the earlier 101-wire design.

## Power and initial checks

The Nucleo runs from ST-LINK USB. External 12 V powers the DRI0041 motor
outputs. External regulated 5 V powers the FIT0185 encoders. Connect each driver
REF input to the Nucleo's 3.3 V supply and connect the grounds as shown. Route
motor current to the external supply through PGND. Add bond W068 only when the
supplies do not already share a negative connection. Measure the drive signals
and input current on the actual boards before using the full assembly.

Driver 1 uses M1 and M2, driver 2 uses M3 and M4, and driver 3 uses M5 and M6.
Motor IDs do not imply a specific arm joint. Use the ST Morpho CN7/CN10 header
locations in the wiring guide. PA13/PA14 are reserved for SWD, and PA2/PA3 carry
USART2 to the ST-LINK Virtual COM Port. JTAG and SWO conflict with encoder pins.
Encoder A/B inputs use digital alternate function with no internal pulls.

Start the Nucleo on USB, then turn on encoder 5 V and finally motor 12 V.
Before resetting, flashing, halting under a debugger, or disconnecting USB,
turn off motor 12 V followed by encoder 5 V. The direct encoder connection
requires the MCU to be powered and configured when encoder signals are live.

## Build, flash, and try one motor

Follow the [project import guide](CUBEIDE_1_17.md) or build on Windows with
`powershell -ExecutionPolicy Bypass -File .\build.ps1` from the clone root.
Pass `-ToolchainBin 'C:\path\to\tools\bin'` if the script cannot find ARM GCC.
The script produces `build/motor_f446re.elf`, `.hex`, and `.bin`.
With both external supplies off, connect to the target over ST-LINK/SWD in
CubeProgrammer, program and verify the HEX file, or load the BIN at
`0x08000000`. See the [wiring and flash PDF](WIRING_AND_FLASH_GUIDE_EN.pdf).

Start over USB with dry run enabled. When the wiring has been verified, set
`MOTOR_DRY_RUN` to `0` and rebuild before testing physical motion. Support the
arm, begin with one isolated or unloaded motor, and verify its direction and
encoder response before combining axes. The source-configured sequence starts
once after 15 seconds by default. See [angle control and debugging](ANGLE_CONTROL_DEBUG.md).

## Serial control and calibration

Use 115200 baud, 8N1, and no flow control. Terminate commands with CR or LF.
`S` is processed as soon as the controller sees the character. Motor commands
use an ID from 1 to 6. See the [command table](../README.md#motor-control-commands).

Duty mode accepts zero or a signed magnitude of 5% through 80%. RPM mode
accepts targets from -60 through 60 RPM. Both modes have a 10-second command
timeout. Send `K` periodically, for example every 2 to 5 seconds, if the motor
should continue running. The `A` angle command accepts signed moves up to
360 degrees and uses a separate 15-second timeout. A latched fault stops all
motors. Correct its cause and use `X` to clear it. `src=3` identifies M3 and
`src=0` indicates a system-wide fault. Ordinary stop commands do not latch faults.

The firmware reports one motor about every 100 ms. `rpm_x100=2000` represents
20 RPM. `raw_count` is the uncorrected A/B count. `cal=1/1` confirms both
encoder calibration fields are set. Applied PWM below 5% is zero.

Measure the count change over one or more gearbox output-shaft revolutions in
the current TI12 encoder mode. Use `Z n` to zero the count while stopped and
avoid forcing a gearbox that cannot be turned by hand. Enter the verified
counts per revolution with `C n <counts>`. With the arm supported, use a
positive duty command to check whether the raw count rises. Stop first, then
set `E n 1` for a rising count or `E n -1` for a falling count. Try RPM mode
after both values are set. Repeat for all six motors. Serial C/E calibration
lives in RAM, while the source values in `Core/Inc/position_demo.h` are built
into firmware. The nominal M1 value of 2096 counts per turn requires validation
on the installed motor.
