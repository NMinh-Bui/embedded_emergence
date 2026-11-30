# Direct wiring: only Nucleo, DRI0041 drivers and FIT0185 motors

Current revision: 15 October 2026. One USB-powered NUCLEO-F446RE, three DRI0041 drivers and six FIT0185 motors. All PWM, direction and encoder A/B signals connect directly. No control buffers, encoder level-shifter ICs or distribution modules are drawn.

External power is represented by labelled connection points, not additional device boxes. The three sheets are views of the same physical Nucleo. This revision supersedes the previous 101-wire drawing with encoder level shifters; **W001-W068 are the new wire identifiers**.

- [Driver 1 and motors M1/M2](driver_1_wiring.png)
- [Driver 2 and motors M3/M4](driver_2_wiring.png)
- [Driver 3 and motors M5/M6](driver_3_wiring.png)
- [All three sheets in one PNG](six_motor_wiring.png)
- [68-wire list](wiring_68_wires_en.csv)
- [Connection manifest](wire_manifest.json)

Each line is one separate physical wire. Motor red and black leads, encoder A and B, and supply/return wires are all drawn separately. Crossings without endpoint dots are not junctions. Header numbers identify Nucleo connectors, not MCU package pins. The drawing is a functional layout, not a scale drawing of the boards.

## The three voltage domains

| Function | Supply / connection |
|---|---|
| Nucleo board | ST-LINK USB |
| Driver motor power, labelled 9-24V / + | External +12 V |
| Motor encoder blue wire | External regulated +5 V |
| Driver signal-header +5V / REF pin | Nucleo **3.3 V**, not external 5 V |
| Signal reference | Nucleo GND, driver signal GND and encoder GND share a common reference |

**The DRI0041 +5V pin is a logic-reference input. It is neither the 12 V motor-power input nor a regulated output for the encoders.** Its reference must match the MCU's operating voltage: use 3.3 V with direct Nucleo GPIO control. The external 5 V supply in this revision powers the encoder electronics. See the [DFRobot control reference](https://wiki.dfrobot.com/dri0041/docs/18957).

Do not connect external +5 V to Nucleo's 5V pin while using this USB-only power arrangement. Nucleo USB does not supply the motor windings or six encoders in this drawing. FIT0185 encoder operation at 5 V is specified by [DFRobot](https://wiki.dfrobot.com/fit0185/).

## Signal mapping

| Motor | Driver/channel | PWM | Direction GPIOs | Direct encoder A/B | Encoder timer |
|---|---|---|---|---|---|
| M1 | DR1/A | PB14, TIM12_CH1 | PC0 / PC1 -> IN1/IN2 | PA15 / PB3 | TIM2, 32 bit |
| M2 | DR1/B | PB15, TIM12_CH2 | PC2 / PC3 -> IN3/IN4 | PB4 / PB5 | TIM3, 16 bit |
| M3 | DR2/A | PB8, TIM10_CH1 | PC4 / PC5 -> IN1/IN2 | PB6 / PB7 | TIM4, 16 bit |
| M4 | DR2/B | PB9, TIM11_CH1 | PC10 / PC11 -> IN3/IN4 | PA0 / PA1 | TIM5, 32 bit |
| M5 | DR3/A | PA6, TIM13_CH1 | PC12 / PD2 -> IN1/IN2 | PA8 / PA9 | TIM1, 16 bit |
| M6 | DR3/B | PA7, TIM14_CH1 | PB0 / PB1 -> IN3/IN4 | PC6 / PC7 | TIM8, 16 bit |

| Motor | PWM connector | Direction connectors | Encoder A/B connectors |
|---|---|---|---|
| M1 | CN10-28 | CN7-38 / CN7-36 | CN7-17 / CN10-31 |
| M2 | CN10-26 | CN7-35 / CN7-37 | CN10-27 / CN10-29 |
| M3 | CN10-3 | CN10-34 / CN10-6 | CN10-17 / CN7-21 |
| M4 | CN10-5 | CN7-1 / CN7-2 | CN7-28 / CN7-30 |
| M5 | CN10-13 | CN7-3 / CN7-4 | CN10-23 / CN10-21 |
| M6 | CN10-15 | CN7-34 / CN10-24 | CN10-4 / CN10-19 |

## Why the encoder signals can connect directly

The selected twelve STM32F446RE encoder pins are FT/FTf digital I/Os: PA15, PB3, PB4, PB5, PB6, PB7, PA0, PA1, PA8, PA9, PC6 and PC7. This includes PA0/PA1; their analog capability does not make them non-FT on this particular MCU. Configure them as timer alternate-function inputs with **GPIO_NOPULL**, not analog mode. Keep the digital input waveform within the specified range, nominally 0-5 V and never above 5.5 V under the stated powered-device conditions. See [ST pin structures, operating limits and I/O pull-resistor conditions](https://www.st.com/resource/en/datasheet/stm32f446re.pdf).

Use only Serial Wire debugging on PA13/PA14. Do not enable JTAG/SWO on PA15/PB3/PB4, USB VBUS sensing on PA9, or other peripherals that conflict with these encoder pins. Measure actual encoder A/B waveforms and verify the motor harness colors; the drawing assumes usable logic outputs. If an encoder variant has open-collector outputs without onboard pull-ups, direct wiring alone will not create a HIGH level: that variant needs an external pull-up/interface change.

The 5 V tolerance is not a promise that a disconnected, unpowered, resetting, or arbitrarily configured MCU can accept a live encoder signal. This simplified arrangement does not provide hardware power sequencing or fault isolation.

## Power and ground connections

Separate Nucleo power-header positions avoid placing several jumper sockets on a single header pin:

| Connection | Nucleo header | Wire |
|---|---|---|
| DR1 REF | 3V3, CN6-4 | W014 |
| DR2 REF | 3V3, CN7-16 | W036 |
| DR3 REF | IOREF = 3.3 V, CN7-12 | W058 |
| DR1 signal GND | CN6-6 | W013 |
| DR2 signal GND | CN6-7 | W035 |
| DR3 signal GND | CN5-7 | W057 |
| External 5 V negative | GND, CN7-20 | W067 |

These 3.3 V/IOREF and GND positions are interconnected on the Nucleo; they are not separate supplies. Header references: [UM1724, NUCLEO-F446RE connector assignments and power outputs](https://www.st.com/resource/en/user_manual/um1724-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf).

Each driver has its own +12 V and PGND power cables. Each encoder has its own external +5 V and 5 V return wires. Repeated EXT +5 V labels mean one shared regulated 5 V rail; repeated negative labels mean the corresponding common return. Use a suitably rated wiring harness/splices for fan-out, not a motor-current path through a logic jumper or breadboard.

W068 bonds external 5 V negative to external 12 V negative. Make this bond once; if the supplies are already bonded internally or by the existing power harness, do not add a redundant bond. The list contains 68 wires when that external bond is required, or 67 new wires if it already exists. W067/W068 are shown once on sheet 1 and apply to all three drivers.

Power supply enclosures, existing fuses and the motor-power disconnect are outside the simplified drawing. Use the labelled motor connections through the protected supply harness. The drawing does not mean those functions have become unnecessary.

## Startup and shutdown

1. Keep external encoder 5 V and motor 12 V OFF while wiring, resetting, flashing or debugging.
2. Connect the Nucleo ST-LINK USB. Wait for firmware initialization and `6 motors STOPPED` on USART2 at 115200 8N1.
3. Turn on external encoder 5 V. Check A/B levels and correct motor-to-counter mapping.
4. Turn on motor 12 V only when ready to test a supported/unloaded joint.
5. Before resetting/reflashing/removing USB, turn motor 12 V OFF, then encoder 5 V OFF. This also avoids applying live 5 V encoder signals while reset-time debug pulls are present.

If encoder power must remain active through arbitrary USB loss or MCU resets, the three-device-only arrangement needs a different power/interface design; firmware comments do not add hardware protection.

## Direct driver control remains conditional on measured current

DRI0041 specifies HIGH >= 3.0 V, LOW <= 0.8 V and 3-11 mA control-input current. Verify the actual loaded GPIO levels and per-pin/total current, starting with one driver, before operating all three. The driver reference remains 3.3 V. Do not set REF to 5 V to compensate for a weak GPIO output. See [DRI0041 specifications](https://wiki.dfrobot.com/dri0041) and the [STM32 electrical limits](https://www.st.com/resource/en/datasheet/stm32f446re.pdf). The direct diagram is a prototype wiring option, not a measurement that all eighteen driver inputs satisfy the MCU budget.

## Firmware

The 30 motor GPIO assignments, timer/channel mapping, PWM frequency and encoder polarity are unchanged. `motor_hw.c` is the shared pin table. Encoder inputs use `MOTOR_ENCODER_INPUT_PULL = GPIO_NOPULL`, with a compile-time check that disallows pull resistors in this direct-5-V configuration. Comments now describe direct encoder wiring, not E1-E6 level shifters.

Clock = HSI 16 MHz, PWM = 10 kHz (PSC 0, ARR 1599), encoder TI1+TI2 with filter 6, USART2 = PA2/PA3 at 115200 8N1. IWDG and motion-control behavior are unchanged. No code can verify external 5 V sequencing without additional hardware feedback.

Test one motor at a time with `D 1 10`, stop with `D 1 0` or `S`, and send `K` while intentionally running longer than the 10-second command timeout. Before RPM mode, measure counts per output-shaft revolution and direction and set C/E for each motor while stopped. The application also supports relative output-shaft angle moves using the encoders after C/E calibration. It has no homing, joint limits, gravity compensation or coordinated trajectories.

The board has not been flashed or physically tested in this update. Software build results cannot establish the electrical behavior of the assembled arm.
