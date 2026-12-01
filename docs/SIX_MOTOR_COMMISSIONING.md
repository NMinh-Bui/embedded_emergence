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
A selection mask identifies the motors to update. Records and ACK results follow M1–M6 order. See the [wire format and command table](../Core/protocols/README.md).

Duty mode accepts zero or a signed magnitude of 5% through 80%. Speed mode
accepts targets from −60 through +60 RPM. Give either command a duration and
the controller stops normally when that duration elapses. `MOVE_RELATIVE`
accepts signed moves up to 360 degrees. `MOVE_ABSOLUTE` accepts a signed
angle from the current encoder zero and permits up to 360 degrees of travel
per command. Both commands use a positive output-shaft speed ceiling in
RPM × 100. A latched fault stops all motors. Correct its cause, then send
`CLEAR_FAULT`. In telemetry, fault source 3 identifies M3 and 0 indicates a
system-wide fault.

The tester refreshes all six rows every 2 seconds. A reported RPM × 100 value
of 2000 represents 20 RPM. The tester displays shaft position in degrees
after counts and encoder sign have been calibrated. Applied PWM below 5% is zero.

Measure the count change over one or more gearbox output-shaft revolutions in
the current TI12 encoder mode. Use `ZERO_ENCODER` to zero the selected motors while stopped and avoid
forcing a gearbox that cannot be turned by hand. Enter the verified counts per
revolution in each slot of `SET_ENCODER_COUNTS`. With the arm supported, use a positive
duty and select only the motor under test and inspect the raw count in the STM32 debugger. Stop first, then send
`SET_ENCODER_SIGN` with +1 for a rising count or −1 for a falling count in the corresponding slot.
Try RPM mode after both values are set. Repeat for all six motors. UART
calibration is stored in RAM. Source values in
`Core/Application/Democontrol/democontrol.h` are built into the firmware.
Validate the nominal M1 value of 2096 counts per turn on the installed motor.
