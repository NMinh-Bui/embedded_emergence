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
`APP_DRY_RUN` to `0` in `Core/config.h` and rebuild before testing physical motion. Support the
arm, begin with one isolated or unloaded motor, and verify its direction and
encoder response before combining axes. The source-configured sequence starts
once after 15 seconds by default. See [angle control and debugging](ANGLE_CONTROL_DEBUG.md).

## Serial control and calibration

Use 115200 baud, 8N1, and no flow control. Send CRC-verified binary frames.
Motor IDs range from 1 to 6. See the [wire format and command table](../Core/protocols/README.md).

Duty mode accepts zero or a signed magnitude of 5% through 80%. RPM mode
accepts targets from −60 through +60 RPM. Both modes have a 10-second command
timeout. Send `KEEPALIVE` periodically with a fresh sequence, for example every
2 to 5 seconds, to keep an active command running. `MOVE_RELATIVE` accepts
signed moves up to 360 degrees and uses a separate 15-second timeout.
A latched fault stops all motors. Correct its cause, then send `CLEAR_FAULT`.
In status, fault source 3 identifies M3 and 0 indicates a system-wide fault.

Use `GET_STATUS` with motor 0 for all motors or 1 for M1. A reported
RPM × 100 value of 2000 represents 20 RPM. Raw position is the uncorrected
A/B count, and the two calibration bits confirm the configured encoder values.
Applied PWM below 5% is zero.

Measure the count change over one or more gearbox output-shaft revolutions in
the current TI12 encoder mode. Use `ZERO_ENCODER` while stopped and avoid
forcing a gearbox that cannot be turned by hand. Enter the verified counts per
revolution with `SET_ENCODER_COUNTS`. With the arm supported, use a positive
duty command to check whether the raw count rises. Stop first, then send
`SET_ENCODER_SIGN` with +1 for a rising count or −1 for a falling count.
Try RPM mode after both values are set. Repeat for all six motors. UART
calibration is stored in RAM. Source values in
`Core/Application/Democontrol/democontrol.h` are built into the firmware.
Validate the nominal M1 value of 2096 counts per turn on the installed motor.
