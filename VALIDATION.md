# Validation of six-motor update

- Compiled and linked for STM32F446RE with ARM GCC 12.3 from CubeIDE 1.17.
- Six encoder timers are separate from five PWM timers; TIM12 uses two PWM channels.
- CPU/APB clocks: 16 MHz HSI. PWM: 10 kHz, 5..80% nonzero duty.
- Host simulation checked six distinct duty commands, individual stop,
  delayed direction reversal, calibration gating by motor ID, invalid commands,
  signed wrap handling for 16- and 32-bit counters, feedback-loss fault stopping
  all motors, selected keepalive, global keepalive and global stop.
- No hardware was programmed or physically tested.
- Vendor HAL emits unused-parameter warnings for three FLASH helper functions.

Required hardware commissioning: supply capacity, level/current at driver
inputs, actual wire colors, encoder CPR/sign per motor, load-specific PI,
mechanical support, joint homing and angle limits before position control.

## 2026-10-15: English wiring and shared GPIO mapping

- Configuration confirmed by the user: direct PWM/direction connections; six SN74LVC2G17 encoder level shifters retained.
- Four English PNG sheets checked visually; 101 wire IDs and all wire endpoints match the CSV/JSON manifest. All 30 motor GPIO roles and timer/channel assignments are preserved.
- GPIO initialization and control now use one hardware table; PWM initialization and duty conversion share the same period constant.
- Both Debug and Release built with STM32CubeIDE 1.17.0: 0 errors, 3 existing ST HAL unused-Banks warnings per configuration. ELF/HEX/BIN produced for each configuration.
- Existing host behavior checks passed against the updated application: six PWM duties, shared TIM12 channels, individual stop, delayed reversal, invalid commands, calibration gating, 16/32-bit wrap, global fault stop, and individual/global keepalive.
- All other Core/Drivers files retain their previous hashes; vendor sources unchanged. Source comments are English.
- No board was flashed or physically tested. Direct driver-input current/logic-level verification remains required on the actual hardware.

## External 5 V encoder wiring audit (15 October 2026)

- Current firmware matches external regulated 5 V encoders with common Nucleo ground, USB-powered Nucleo, direct A/B inputs, and 3.3 V driver REF. No firmware edit was necessary for this supply arrangement.
- All 30 motor GPIO roles and six PWM/encoder timer assignments match the latest wiring proposal and project manifest. Encoder inputs use no pulls; initial PWM/direction state is stopped.
- Host checks passed for GPIO initialization and the existing six-motor controller behaviors.
- CubeIDE 1.17.0 clean build: Debug and Release each 0 errors and 3 existing ST HAL warnings; ELF/HEX/BIN produced.
- SHA-256 checks confirm all 152 Core/Drivers files remained unchanged in this audit.
- The original 101-wire entry above describes the earlier level-shifter revision; the current direct-input audit supersedes that wiring configuration.
- External supply, ground, power sequencing and driver GPIO loading remain physical commissioning requirements. Firmware has no supply-sense pin; no board was flashed or physically tested.
