# Create the six-motor project in STM32CubeIDE 1.17

This guide creates a separate CubeMX project for the NUCLEO-F446RE
(STM32F446RETx, LQFP64). It uses the same pinout as the hand-configured firmware
in this repository. To build the existing firmware, follow the
[import guide](CUBEIDE_1_17.md). The new project's `.ioc` remains editable.

## 1. Prepare the board and workspace

1. Open STM32CubeIDE 1.17.0 and choose a workspace outside the source repository.
   For example, use `C:\STM32\workspace` for the workspace and
   `C:\STM32\nucleo_f446re_6motor_cubemx` for the new project.
2. Keep both external supplies (motor 12 V and encoder 5 V) off. Connect a
   data-capable USB cable to the ST-LINK side of the board. The original MB1136
   uses Mini-B. Keep the CN2 jumpers and the factory U5V power selection.
3. In Windows Device Manager, find the ST-LINK and its virtual COM port. Install
   ST's STSW-LINK009 driver or update ST-LINK firmware if CubeIDE requests it.
   The factory MB1136 routes USART2 PA2/PA3 to the built-in ST-LINK VCP. Always
   check the board revision before changing solder bridges. [ST UM1724](https://www.st.com/resource/en/user_manual/um1724-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf)
4. If only the Information Center is shown, close that tab or press Ctrl+M.
   Open **Window > Show View > Project Explorer**.

## 2. Create a CubeMX project

1. Choose **File > New > STM32 Project**. Use **Board Selector** and search for
   **NUCLEO-F446RE**. If the board entry is unavailable, use **MCU/MPU Selector**
   and choose **STM32F446RETx**.
2. Name the new project `nucleo_f446re_6motor_cubemx`. Choose **C**,
   **Executable**, and **STM32Cube**. This project type creates the `.ioc`.
   Choose **No** when asked to initialize peripherals to board defaults.
3. Open the `.ioc`. In **Project Manager > Project**, choose the
   **STM32CubeIDE** toolchain and the STM32CubeF4 package. Version **1.28.1**
   was used as the basis for this repository. Record any other package version
   you use. If needed, install it via **Help > Manage Embedded Software Packages**.
4. In **Code Generator**, choose **Copy only the necessary library files** and
   **Keep User Code when re-generating**. Leave separate peripheral `.c/.h`
   generation disabled so timer, UART, and watchdog handles live in `main.c`.
   Choose **Generate under root** if present. Use HAL for all peripherals.
5. Set minimum heap to `0x800` and minimum stack to `0x1000`.

Menu labels can vary by firmware package. [CubeIDE user manual](https://www.st.com/resource/en/user_manual/um2609-stm32cubeide-user-manual-stmicroelectronics.pdf), [CubeMX user manual](https://www.st.com/resource/en/user_manual/dm00104712-stm32cubemx-for-stm32-configuration-and-initialization-c-code-generation-stmicroelectronics.pdf)

## 3. Reserve debug pins and set the clock

In **System Core > SYS**, select **Serial Wire** and **SysTick**. Reserve
PA13/PA14 for SWD. JTAG and SWO share pins used by encoders. In **RCC**, disable
HSE and LSE, keep HSI available, and enable LSI for IWDG as needed.

In **Clock Configuration**, select HSI as SYSCLK and set AHB, APB1, and APB2
prescalers to /1. HSI, SYSCLK, HCLK, PCLK1, PCLK2, and both APB timer clocks
should read **16 MHz**. Expect zero flash wait states and a **1 ms** SysTick.
The PLL is unused for the system clock. Recalculate PWM and encoder filtering
if you change the clock later. With divided APB clocks, check the timer clock
fields rather than assuming they equal the CPU clock.

## 4. Assign the pins

Assign the peripherals and then verify each pin. If CubeMX picks a different
alternate pin for a channel, reset that pin and select the one listed below.

| Motor | PWM pin and channel | First/second direction pins | Encoder A/B and timer |
|---|---|---|---|
| M1 | PB14 TIM12_CH1 | PC0 / PC1 | PA15 / PB3, TIM2 CH1/CH2 |
| M2 | PB15 TIM12_CH2 | PC2 / PC3 | PB4 / PB5, TIM3 CH1/CH2 |
| M3 | PB8 TIM10_CH1 | PC4 / PC5 | PB6 / PB7, TIM4 CH1/CH2 |
| M4 | PB9 TIM11_CH1 | PC10 / PC11 | PA0 / PA1, TIM5 CH1/CH2 |
| M5 | PA6 TIM13_CH1 | PC12 / PD2 | PA8 / PA9, TIM1 CH1/CH2 |
| M6 | PA7 TIM14_CH1 | PB0 / PB1 | PC6 / PC7, TIM8 CH1/CH2 |

Within each driver, use IN1/IN2 for channel A and IN3/IN4 for channel B.
Configure all 12 direction GPIOs as **Output Push Pull, initial Low, Pull-down,
High speed**. Configure PA2/PA3 as USART2 TX/RX with no pull. For the bring-up
test, configure LD2 on PA5 as **Output Push Pull, initial Low, No pull,
Low speed**. The connector pin numbers are in the
[wiring guide](WIRING_DIRECT_CONTROL_EN.md). The firmware pin table is in
[motor_hw.c](../Core/Src/motor_hw.c).

## 5. Configure the six encoder timers

Use **Combined Channels > Encoder Mode** on TIM1, TIM2, TIM3, TIM4, TIM5, and
TIM8. Set the encoder mode to **TI1 and TI2** and map channels 1 and 2 as shown
above. Use these parameters:

| Parameter | Setting |
|---|---|
| Prescaler | 0 |
| Counter mode, clock division | Up, DIV1 |
| Counter period (TIM2 and TIM5) | 4294967295 (`0xFFFFFFFF`) |
| Counter period (TIM1, TIM3, TIM4, TIM8) | 65535 (`0xFFFF`) |
| Auto-reload preload | Disabled |
| Input capture polarity (both channels) | Rising |
| Input capture selection and prescaler | Direct, DIV1 |
| Input capture filter (both channels) | 6 |

Use **Alternate Function Push Pull, No pull, High speed** for encoder GPIO.
The application polls the counters, so leave encoder IRQs and DMA disabled.
Leave complementary outputs disabled on TIM1 and TIM8. Verify the generated
code uses `TIM_ENCODERMODE_TI12` and sets both filters to 6. This is a timer
filter code. The period settings determine the counter wrap, while counts per
shaft revolution come from motor calibration.

## 6. Configure the five PWM timers

Use the internal timer clock. Select **PWM Generation CH1 and CH2** on TIM12.
Select **PWM Generation CH1** on each of TIM10, TIM11, TIM13, and TIM14.

| Parameter | Setting |
|---|---|
| Prescaler | 0 |
| Counter mode, clock division | Up, DIV1 |
| Counter period (ARR) | 1599 |
| Auto-reload preload | Enabled |
| Output compare mode | PWM mode 1 |
| Initial pulse (CCR) | 0 |
| Output polarity | High |
| Fast mode | Disabled |

Use **Alternate Function Push Pull, Pull-down, High speed** for the PWM pins.
Leave PWM IRQs and DMA disabled. At 16 MHz the PWM frequency is
`16,000,000 / ((0 + 1) * (1599 + 1)) = 10,000 Hz`. A 20% duty uses CCR 320.
The firmware uses 5% to 80% nonzero duty. At 10 kHz, a 5% pulse is 5 µs.
Keep the timer period and the conversion in the application consistent.
[DFRobot DRI0041 documentation](https://wiki.dfrobot.com/dri0041)

## 7. Configure USART2 and IWDG

Set **USART2 > Asynchronous** with TX on PA2 and RX on PA3, **115200 baud,
8 data bits, no parity, one stop bit, no flow control**, and 16x oversampling.
Enable the USART2 global IRQ with preemption priority 2 and subpriority 0.
Use priority group 4 and keep SysTick at priority 15. Leave UART DMA disabled.
Verify that the generated `USART2_IRQHandler()` calls
`HAL_UART_IRQHandler(&huart2)`.

Activate IWDG with **prescaler 64** and **reload 999**. Confirm LSI is enabled.
At a nominal 32 kHz LSI, the watchdog interval is about 2 seconds. The loop
must continue to call `HAL_IWDG_Refresh(&hiwdg)` even in Debug.
If needed for breakpoints, add this to the generated `USER CODE BEGIN SysInit`
region:

```c
#ifdef DEBUG
__HAL_DBGMCU_FREEZE_IWDG();
#endif
```

## 8. Generate code and check the build settings

Save the `.ioc` and choose **Generate Code**. Check for one startup file,
one linker script, and the generated `main.c`, `stm32f4xx_it.c`, and
`stm32f4xx_hal_msp.c`. Confirm handles for the six encoder timers, five PWM
timers, USART2, and IWDG. The generated initialization leaves the timers
configured. The application starts them after initialization.

In **Properties > C/C++ Build > Settings**, check both configurations:

| Parameter | Setting |
|---|---|
| Target, CPU, FPU, ABI | STM32F446RETx, Cortex-M4, FPv4-SP-D16, hard |
| Defines | `USE_HAL_DRIVER`, `STM32F446xx`, plus `DEBUG` in Debug |
| Optimization | `-Og` for Debug and `-Os` for Release |
| Debug symbols, C dialect | `-g3`, C11 or GNU11 |
| Runtime and system calls | Standard newlib and `nosys.specs` |
| Math library | `m` when integrating the application |
| Memory | Flash 512 KB at `0x08000000`, RAM 128 KB at `0x20000000` |

Use standard newlib for 64-bit `%lld` encoder logs. Check that the linker
command omits `--specs=nano.specs`. Keep the generated linker script and startup
file. Enable Intel HEX and Binary under **MCU Post build outputs** if needed.

## 9. Check USB, serial, and the debug connection

Keep both external supplies off. In `USER CODE BEGIN 2`, add a startup message:

```c
static const uint8_t hello[] = "NUCLEO-F446RE ready\r\n";
HAL_UART_Transmit(&huart2, hello, sizeof hello - 1U, 100U);
```

In `USER CODE BEGIN 3`, inside the generated loop, add:

```c
HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
HAL_IWDG_Refresh(&hiwdg);
HAL_Delay(200);
```

Build Debug. In **Run > Debug Configurations > STM32 C/C++ Application**,
select the Debug ELF, **ST-LINK GDB server**, and **SWD**. Start at around
1 MHz if needed. Enable downloading the executable and breaking at `main()`.
Choose **Debug**, then **Resume (F8)**. LD2 should toggle about every 200 ms.
Open the ST-LINK VCP at 115200 baud, 8N1, with no flow control and reset the
USB-powered board to see the startup message. Use **Connect under reset**
if an existing firmware causes repeated resets.

## 10. Integrate the motor controller

Copy these five project-owned files to the same paths in the generated project:

- `Core/Inc/app.h`
- `Core/Inc/motor_hw.h`
- `Core/Inc/position_demo.h`
- `Core/Src/app.c`
- `Core/Src/motor_hw.c`

Keep the generated `main.c`, startup, interrupt handlers, HAL/CMSIS, syscalls,
and linker script. Add `app.h` and `motor_hw.h` in `USER CODE BEGIN Includes`
in the generated `main.c`. After all generated `MX_*_Init()` calls, replace the
startup message in `USER CODE BEGIN 2` with:

```c
Board_InitMotorGPIO();
App_Init();
```

`Board_InitMotorGPIO()` applies the firmware pin settings after CubeMX
initialization, including input mode for the motor driver pins when
`MOTOR_DRY_RUN` is enabled. Replace the LED test in `USER CODE BEGIN 3` with:

```c
App_Poll();
HAL_IWDG_Refresh(&hiwdg);
```

The app already starts PWM, encoders, and UART receive. It samples encoders
about every 100 ms and ramps duty about every 20 ms. Keep blocking delays out
of this loop.

In `Error_Handler()`, add `Board_OutputsOff();` to the user code section
before interrupts are disabled. To use the same output shutdown for processor
faults, add that call at the start of the generated HardFault, MemManage,
BusFault, and UsageFault user code regions and include `motor_hw.h` there.
Keep one `SysTick_Handler()` with `HAL_IncTick()` and one USART2 IRQ handler.
The UART callbacks live in `app.c`.

Refresh the project, then build Debug and Release. Flash Debug and open the
serial terminal. After reset, look for the `6 motors STOPPED` status and the
dry-run notice when that mode is selected.

## 11. Bring up hardware one axis at a time

Start with `MOTOR_DRY_RUN = 1` to exercise duty commands and logs over USB.
To test encoders, power the Nucleo first, then encoder 5 V, and keep 12 V off.
Send `? 1` through `? 6` and check whether each `raw_count` changes when its
shaft moves. Use no internal pulls on the FT/FTf encoder pins.

Follow the [commissioning guide](SIX_MOTOR_COMMISSIONING.md) for physical
motion, counts per revolution, encoder sign, low-duty and RPM testing,
stop behavior, and the 10-second keepalive. The default PI gains are a starting
point. Verify the actual load, limits, and encoder calibration before running
the source-configured angle demo.

## Troubleshooting

| Symptom | Check |
|---|---|
| Workspace overlap or missing project pane | Use a distinct workspace and open Project Explorer. |
| Missing `.ioc` in a newly created project | Choose the STM32Cube project type. |
| Encoder pins unavailable | Select Serial Wire, disable JTAG and SWO, and resolve conflicting pins. |
| Incorrect PWM frequency | Verify 16 MHz timer clock, PSC 0, and ARR 1599. |
| Encoder count never changes | Verify timer start, channel wiring, supply and ground, and GPIO no pull. |
| Missing virtual COM port | Check the data cable, ST-LINK USB driver, and board routing. |
| Serial output works but commands fail | Check the USART2 IRQ, app receive startup, and terminal newline. |
| Reset during a breakpoint | Check watchdog refresh and Debug freeze settings. |
| Duplicate symbols | Keep the generated handlers and one set of application sources. |
| Incorrect `raw_count` output | Select standard newlib and verify `%lld` support. |
| RPM command is rejected | Set counts per revolution and sign for that motor. |
| Duty or RPM stops after 10 seconds | Send the keepalive while testing. |
| Regeneration drops custom code | Use the `USER CODE` regions and keep user code retention enabled. |

Keep the `.ioc`, project settings, sources, drivers, linker script, and licenses
in Git. Exclude the workspace directory and generated build outputs. The pin
assignments and values in this guide follow the repository. The generated
project procedure and hardware tests require a separate local check.
