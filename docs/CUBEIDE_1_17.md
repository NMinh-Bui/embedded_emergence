# Open embedded_stm32 in STM32CubeIDE 1.17

The cloned directory contains `.project` and `.cproject`, the Debug and Release
configurations for the STM32F446RE, and the HAL/CMSIS and FreeRTOS sources.

## Import the project

1. Open STM32CubeIDE and choose a workspace outside the cloned directory. To
   change an open workspace, choose **File > Switch Workspace > Other**.
2. Choose **File > Import > General > Existing Projects into Workspace > Next**.
3. Set **Select root directory** to the folder containing `.project`. Select
   **embedded_stm32**, leave **Copy projects into workspace** unchecked, and
   choose **Finish**.
4. Open **Window > Show View > Project Explorer** if the project pane is hidden.

If CubeIDE says the project already exists, open it from Project Explorer.
If it reports `embedded_stm32 overlaps the workspace location`, switch to a
separate workspace before importing again.

## Build

Select **Project > Build Configurations > Set Active > Debug** or **Release**,
then choose **Project > Build Project**.

| Configuration | Outputs |
|---|---|
| Debug | `Debug/embedded_stm32.elf`, `.hex`, `.bin` |
| Release | `Release/embedded_stm32.elf`, `.hex`, `.bin` |

CubeIDE uses its bundled ARM GCC and Make. On Windows, `build.ps1` is an
alternative and writes `build/motor_f446re.*`.

The build targets STM32F446RETx with Cortex-M4, FPv4-SP-D16, and the hard-float
ABI. It compiles the project, STM32 HAL, and FreeRTOS sources. The compiler
uses `Core/Platform/STM32` for the HAL configuration and `Core/Platform` for
the FreeRTOS configuration. The shared
defines are `STM32F446xx` and `USE_HAL_DRIVER`. Debug also defines `DEBUG`.
The project uses `STM32F446RE_FLASH.ld` and standard newlib for 64-bit encoder
count formatting.

The repository uses FreeRTOS with hand-written HAL initialization in the Platform and Devices layers and
has no `.ioc`. To create a separate CubeMX project, follow the
[from-scratch guide](CUBEIDE_1_17_FROM_SCRATCH.md).

## Flash and debug

Keep the motor's 12 V supply and the encoder's 5 V supply off. Connect the
Nucleo using its ST-LINK USB port. Select **Run > Debug Configurations >
STM32 C/C++ Application**, choose `Debug/embedded_stm32.elf`, and select
**ST-LINK / SWD**. Choose **Debug**, then press **F8** if execution stops at
`main()`. The repository defaults to dry run. Open the ST-LINK Virtual COM Port
at 115200 baud, 8N1, with no flow control. Use the [binary protocol examples](../Core/protocols/README.md#usb-dry-run-test) to send commands and inspect responses.

A clean clone was imported and built with CubeIDE. The Debug build completed
with zero errors and three unused-parameter warnings in the ST HAL library.
