# Tạo project từ đầu: STM32CubeIDE 1.17 + NUCLEO-F446RE + 6 motor

Tài liệu dành cho kit **NUCLEO-F446RE, MCU STM32F446RETx**, ba driver DFRobot DRI0041 và sáu motor FIT0185 có encoder. Các chân và thông số dưới đây khớp với firmware trong `embedded_stm32` và [sơ đồ dây hiện tại](huong_dan_6_motor.md).

Kết quả khi làm hết: một project có file `.ioc` chỉnh được bằng CubeMX tích hợp trong CubeIDE, cấu hình đủ GPIO, PWM, encoder, UART và watchdog; build/nạp qua ST-LINK; có thể dùng lại phần điều khiển sáu motor hiện có.

Project `embedded_stm32` đang có dùng cấu hình HAL viết trực tiếp và chưa có `.ioc`. Hướng dẫn này là cách tạo mới để học hoặc chuyển sang quản lý cấu hình bằng CubeMX. Các đường dẫn project mới trong tài liệu là ví dụ; tài liệu không tự tạo hay thay thế project của bạn.

## 1. Chuẩn bị phần mềm và board

1. Dùng **STM32CubeIDE 1.17.0** đã cài trên máy. Không cần cài CubeMX riêng để dùng trình cấu hình tích hợp của bản này.
2. Chuẩn bị cáp USB có truyền dữ liệu cho cổng USB phía **ST-LINK** trên board. Board MB1136 gốc dùng Mini-B; đối chiếu cổng thực tế nếu board khác revision.
3. Giữ jumper **CN2** nối ST-LINK với MCU trên board. Giữ chọn nguồn USB/U5V theo cấu hình xuất xưởng; không thay jumper khi chưa xác định revision board.
4. Trong Windows Device Manager, kiểm tra có ST-LINK và **STMicroelectronics STLink Virtual COM Port (COMx)** khi cắm board. Ghi lại số COM.
5. Nếu thiếu nhận diện, cài driver **STSW-LINK009** từ ST; nếu IDE yêu cầu cập nhật firmware ST-LINK, dùng công cụ cập nhật của ST.
6. Trong toàn bộ giai đoạn tạo project, build và debug đầu tiên, **ngắt nguồn 12 V motor và 5 V encoder**. USB chỉ cấp Nucleo, không cấp sáu motor.

NUCLEO-F446RE có debugger/programmer trên board. USART2 PA2/PA3 nối ST-LINK Virtual COM theo jumper/solder bridge xuất xưởng của MB1136, thường SB13/SB14 ON và SB62/SB63 OFF. Không cần USB-UART riêng cho cấu hình này. Xem [UM1724: ST-LINK, nguồn và USART](https://www.st.com/resource/en/user_manual/um1724-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf).

## 2. Chọn workspace đúng

**Workspace** lưu giao diện và trạng thái IDE. **Project** chứa code, `.ioc`, `.project` và `.cproject`. Hai thư mục này phải khác nhau.

| Mục | Đường dẫn ví dụ |
|---|---|
| Workspace đã chuẩn bị | `D:\MASTER\MDN\Emergence\cubeide_workspace` |
| Project hiện có | `D:\MASTER\MDN\Emergence\embedded_stm32` |
| Project mới để thực hành | `D:\MASTER\MDN\Emergence\nucleo_f446re_6motor_cubemx` |

1. Mở IDE, nhập đường dẫn workspace ở hộp **STM32CubeIDE Launcher**, bấm **Launch**.
2. Nếu IDE đang mở: **File → Switch Workspace → Other…**, chọn workspace trên.
3. Đóng tab **Information Center** bằng dấu ×. Nếu tab chiếm cả màn hình, nhấp đúp tên tab hoặc bấm **Ctrl+M** để khôi phục bố cục.
4. Mở **Window → Show View → Project Explorer**; nếu mục không hiện trực tiếp: **Other… → General → Project Explorer**.

Không chọn `embedded_stm32` làm workspace: lựa chọn đó đã gây lỗi `overlaps the workspace location` khi import trước đây.

## 3. Tạo STM32 Project

1. Chọn **File → New → STM32 Project**. Nếu chỉ hiện menu tổng quát: **File → New → Other… → STM32 Project**.
2. Chờ cửa sổ chọn target tải xong. Nếu yêu cầu đăng nhập ST để tải tài nguyên, đăng nhập tài khoản ST.
3. Chọn tab **Board Selector**.
4. Trong ô tìm kiếm board/Commercial Part Number, nhập **NUCLEO-F446RE**.
5. Chọn đúng board và kiểm tra MCU là **STM32F446RETx**, package **LQFP64**. Bấm **Next**. Nếu board không có trong cơ sở dữ liệu, dùng **MCU/MPU Selector** và chọn **STM32F446RETx**; các bước gán chân bên dưới vẫn áp dụng.
6. Điền **Project Name**: `nucleo_f446re_6motor_cubemx`.
7. Bỏ chọn **Use default location** và điền **Location**: `D:\MASTER\MDN\Emergence\nucleo_f446re_6motor_cubemx`.
8. Chọn **Targeted Language: C**, **Targeted Binary Type: Executable**, **Targeted Project Type: STM32Cube**. Không chọn Empty vì cần file `.ioc`.
9. Bấm **Finish**. Khi hỏi khởi tạo tất cả peripheral về chế độ mặc định của board, chọn **No** để nhập đúng bộ cấu hình dưới đây.
10. Nếu hỏi mở perspective STM32CubeMX, chọn **Yes**. Mở file `.ioc` nếu trình cấu hình chưa tự xuất hiện.

Trình tạo project và các thao tác build/debug được ST mô tả trong [UM2609, phần Project setup](https://www.st.com/resource/en/user_manual/um2609-stm32cubeide-user-manual-stmicroelectronics.pdf). Tên một số ô có thể khác nhẹ theo phiên bản cơ sở dữ liệu; đối chiếu theo giá trị target và project type ở trên.

## 4. Chọn firmware package và cách sinh code

1. Trong `.ioc`, mở **Project Manager → Project**.
2. Kiểm tra **Toolchain / IDE = STM32CubeIDE**.
3. Firmware dùng **STM32Cube FW_F4**. Ưu tiên **V1.28.1** để cùng phiên bản gói CubeF4 đã dùng làm nền cho project hiện tại. Nếu phiên bản khác đã cài, chọn và ghi lại phiên bản đó; HAL có thể sinh thêm trường cấu hình và tên mục hơi khác.
4. Nếu thiếu gói, dùng trình quản lý embedded software packages của IDE/trình cấu hình (thường **Help → Manage Embedded Software Packages**) để tải gói F4. Không cần lấy thư viện Arduino.
5. Trong **Project Manager → Code Generator**, chọn **Copy only the necessary library files** và bật **Keep User Code when re-generating**.
6. Để **Generate peripheral initialization as a pair of .c/.h files per peripheral** ở trạng thái **không chọn** trong hướng dẫn này. Khi đó các handle `htim*`, `huart2`, `hiwdg` và `MX_*_Init()` sẽ ở `main.c`, thuận tiện ghép app hiện có.
7. Chọn **Generate under root** nếu phiên bản trình cấu hình có tùy chọn này để được cấu trúc `Core/`, `Drivers/` ở gốc project.
8. Đặt **Minimum Heap Size = 0x800**, **Minimum Stack Size = 0x1000**. Đây là phần dung lượng dự trữ, không phải cam kết giới hạn stack thực tế.
9. Trong **Advanced Settings**, các peripheral đã chọn đều dùng **HAL**, không chuyển sang LL.

Các lựa chọn sinh code và vùng `USER CODE` được mô tả trong [UM1718, phần Project Manager/Code Generator](https://www.st.com/resource/en/user_manual/dm00104712-stm32cubemx-for-stm32-configuration-and-initialization-c-code-generation-stmicroelectronics.pdf).

## 5. SYS và RCC

Trong tab **Pinout & Configuration**:

1. **System Core → SYS → Debug = Serial Wire**. PA13/PA14 phải giữ cho SWD.
2. **Timebase Source = SysTick**. Không chọn TIM1/TIM2 hay timer khác vì các timer trong thiết kế đã phân công cho motor.
3. **System Core → RCC → High Speed Clock (HSE) = Disable**.
4. **Low Speed Clock (LSE) = Disable**.
5. Giữ **HSI** hoạt động; bật **LSI** nếu mục này xuất hiện. LSI sẽ cần cho IWDG.
6. Không bật FreeRTOS, USB device/host, Ethernet, SPI, I2C hoặc peripheral khác trong cấu hình này.

**Không chọn JTAG hoặc Trace Asynchronous SW**: PA15/PB4 đang dùng encoder, PB3 cũng dùng encoder nên không thể đồng thời dùng SWO.

## 6. Clock Configuration: HSI 16 MHz

Chuyển sang tab **Clock Configuration**:

1. Chọn **HSI** ở bộ chọn nguồn **System Clock Mux**.
2. Để PLL không dùng làm nguồn hệ thống.
3. Đặt **AHB Prescaler = /1**, **APB1 Prescaler = /1**, **APB2 Prescaler = /1**.
4. Kiểm tra các giá trị cuối cùng:

| Thông số | Giá trị |
|---|---:|
| HSI | 16 MHz |
| SYSCLK | 16 MHz |
| HCLK | 16 MHz |
| PCLK1 | 16 MHz |
| PCLK2 | 16 MHz |
| APB1 timer clock | 16 MHz |
| APB2 timer clock | 16 MHz |
| SysTick của HAL | 1 ms |

Với cấu hình này, flash latency sinh ra phải tương ứng **0 wait state**. Để CubeMX tự xử lý power/voltage scaling cho target, không cần đặt 180 MHz.

HSI 16 MHz được chọn để khớp [main.c hiện tại](../Core/Src/main.c), tránh phụ thuộc clock MCO từ ST-LINK. Nếu sau này đổi clock/APB prescaler, phải tính lại PWM và bộ lọc encoder. Khi APB prescaler khác /1, timer clock có thể khác PCLK; xem ô timer clock thực tế trong Clock Configuration thay vì suy ra từ tần số CPU.

## 7. Bảng gán chân đầy đủ

Gán đúng chân sau khi chọn mode của từng peripheral. CubeMX có thể tự chọn chân khác; nếu vậy, bấm chân tự chọn và đưa về **Reset_State**, rồi bấm chân cần dùng và chọn chức năng đúng. Hoặc dùng chuyển vị trí alternate pin khi giao diện hỗ trợ. Đừng giữ hai lựa chọn xung đột cho cùng channel.

### 7.1. PWM và encoder

| Motor | PWM / EN driver | Encoder A | Encoder B | Timer encoder |
|---|---|---|---|---|
| M1 | PB14 — TIM12_CH1 | PA15 — TIM2_CH1 | PB3 — TIM2_CH2 | TIM2, 32 bit |
| M2 | PB15 — TIM12_CH2 | PB4 — TIM3_CH1 | PB5 — TIM3_CH2 | TIM3, 16 bit |
| M3 | PB8 — TIM10_CH1 | PB6 — TIM4_CH1 | PB7 — TIM4_CH2 | TIM4, 16 bit |
| M4 | PB9 — TIM11_CH1 | PA0 — TIM5_CH1 | PA1 — TIM5_CH2 | TIM5, 32 bit |
| M5 | PA6 — TIM13_CH1 | PA8 — TIM1_CH1 | PA9 — TIM1_CH2 | TIM1, 16 bit |
| M6 | PA7 — TIM14_CH1 | PC6 — TIM8_CH1 | PC7 — TIM8_CH2 | TIM8, 16 bit |

Mapping này khớp [motor_hw.c](../Core/Src/motor_hw.c); khả năng alternate function của chip được ST liệt kê trong [datasheet STM32F446xC/E, bảng Alternate function mapping](https://www.st.com/resource/en/datasheet/stm32f446re.pdf).

### 7.2. GPIO chiều quay

Trong hình chip, bấm từng chân và chọn **GPIO_Output**. Mở **System Core → GPIO** rồi nhập thông số cho tất cả 12 chân:

| Motor | Driver/kênh | IN đầu | IN sau | User Label gợi ý |
|---|---|---|---|---|
| M1 | Driver 1/A | PC0 → IN1 | PC1 → IN2 | M1_IN1, M1_IN2 |
| M2 | Driver 1/B | PC2 → IN3 | PC3 → IN4 | M2_IN1, M2_IN2 |
| M3 | Driver 2/A | PC4 → IN1 | PC5 → IN2 | M3_IN1, M3_IN2 |
| M4 | Driver 2/B | PC10 → IN3 | PC11 → IN4 | M4_IN1, M4_IN2 |
| M5 | Driver 3/A | PC12 → IN1 | PD2 → IN2 | M5_IN1, M5_IN2 |
| M6 | Driver 3/B | PB0 → IN3 | PB1 → IN4 | M6_IN1, M6_IN2 |

Thông số chung: **GPIO output level = Low**, **GPIO mode = Output Push Pull**, **Pull = Pull-down**, **Maximum output speed = High**. User Label chỉ để đọc code dễ hơn; app hiện có truy cập port/pin trực tiếp.

### 7.3. UART, SWD và LED kiểm tra

| Chân | Chức năng |
|---|---|
| PA2 | USART2_TX, ST-LINK Virtual COM |
| PA3 | USART2_RX, ST-LINK Virtual COM |
| PA13 | SYS_JTMS-SWDIO |
| PA14 | SYS_JTCK-SWCLK |
| PA5 | GPIO_Output, LED LD2 để thử board, label LD2 |

PA5 đặt **Low / Output Push Pull / No pull / Low speed**. PA5 không trùng tín hiệu motor nên có thể giữ để báo trạng thái. PA2/PA3 dùng **No pull**.

## 8. Cấu hình sáu encoder timer

Thực hiện lần lượt **Timers → TIM2, TIM3, TIM4, TIM5, TIM1, TIM8**:

1. Chọn **Combined Channels = Encoder Mode**, với lựa chọn **TI1 and TI2** nếu giao diện có menu phụ. Một số phiên bản ghi **Encoder Mode TI1 and TI2** trong Parameter Settings.
2. Đảm bảo hai channel 1/2 đã được dành cho encoder; không chọn PWM cho các timer này.
3. Gán lại chân channel đúng bảng ở bước 7.
4. Mở **Configuration → Parameter Settings**, đặt:

| Mục | Giá trị |
|---|---|
| Prescaler | 0 |
| Counter Mode | Up, nếu giao diện cho chọn |
| Counter Period TIM2 và TIM5 | 4294967295, tức 0xFFFFFFFF |
| Counter Period TIM1/TIM3/TIM4/TIM8 | 65535, tức 0xFFFF |
| Clock Division | DIV1 / No Division |
| Auto-reload preload | Disable |
| Encoder Mode | TI1 and TI2 |
| Input Capture 1 Polarity | Rising Edge |
| Input Capture 2 Polarity | Rising Edge |
| IC1 / IC2 Selection | Direct, nếu có ô này |
| IC1 / IC2 Prescaler | DIV1 / No Division |
| IC1 / IC2 Filter | 6 cho cả hai kênh |

5. Trong **GPIO Settings** của encoder: **Alternate Function Push Pull**, **No pull**, **High speed** nếu cho chỉnh speed.
6. Trong **NVIC Settings**, không bật interrupt update/capture của sáu timer. App đọc bộ đếm theo chu kỳ bằng phần mềm.
7. Không thêm DMA cho encoder.

`TI1 and TI2` là mode giải mã quadrature đếm trên cả hai tín hiệu. Lựa chọn polarity **Rising** trong HAL không có nghĩa bộ đếm quadrature chỉ tăng một lần cho mỗi chu kỳ A. Không tự đổi polarity thành Both Edges để lấy x4.

Kiểm tra code sinh ra có `TIM_ENCODERMODE_TI12` và `IC1Filter = IC2Filter = 6`. Filter 6 là mã bộ lọc số của timer, không phải 6 microsecond. Giá trị 65535/4294967295 là độ rộng vòng bộ đếm, không phải số xung mỗi vòng motor.

TIM1/TIM8 có mục riêng cho channel N, break/dead time: giữ các ngõ ra PWM/complementary không dùng ở trạng thái disable; chúng chỉ phục vụ encoder ở đây.

## 9. Cấu hình năm PWM timer, tổng sáu ngõ ra

Thực hiện **Timers → TIM12, TIM10, TIM11, TIM13, TIM14**:

| Timer | Clock Source | Channel bật PWM | Chân cuối cùng |
|---|---|---|---|
| TIM12 | Internal Clock | PWM Generation CH1 và CH2 | PB14, PB15 |
| TIM10 | Internal Clock nếu có ô chọn | PWM Generation CH1 | PB8 |
| TIM11 | Internal Clock nếu có ô chọn | PWM Generation CH1 | PB9 |
| TIM13 | Internal Clock nếu có ô chọn | PWM Generation CH1 | PA6 |
| TIM14 | Internal Clock nếu có ô chọn | PWM Generation CH1 | PA7 |

Các timer đơn giản có thể không hiện menu Clock Source; khi dùng PWM và không chọn nguồn ngoài, chúng dùng clock nội bộ.

Thông số chung trong **Parameter Settings**:

| Mục | Giá trị |
|---|---|
| Prescaler | 0 |
| Counter Mode | Up |
| Counter Period (ARR) | 1599 |
| Clock Division | DIV1 |
| Auto-reload preload | Enable |
| PWM Mode của mỗi channel | PWM mode 1 |
| Pulse / CCR ban đầu | 0 |
| Output polarity | High |
| Fast Mode | Disable |

Trong **GPIO Settings**: **Alternate Function Push Pull**, **Pull-down**, **High speed**. NVIC và DMA của các PWM timer đều không bật.

Tần số ở clock 16 MHz: `16 000 000 / ((0 + 1) × (1599 + 1)) = 10 000 Hz`. Chu kỳ là 100 µs. Với ARR=1599, 20% duty tương ứng CCR=320; khởi động CCR=0 để motor dừng.

Firmware hiện có giới hạn duty khác 0 trong khoảng **5–80%**. 5% ở 10 kHz là 5 µs, tương ứng độ rộng xung tối thiểu driver công bố trong [hướng dẫn DRI0041](https://wiki.dfrobot.com/dri0041/docs/18957). Không đổi ARR thành 999 hoặc tăng clock lên 180 MHz mà giữ nguyên app: app đang dùng hệ số `percent × 16` cho CCR.

## 10. USART2 và NVIC

1. **Connectivity → USART2 → Mode = Asynchronous**.
2. **Hardware Flow Control = Disable**.
3. Đảm bảo **TX = PA2**, **RX = PA3**.
4. **Parameter Settings**:

| Mục | Giá trị |
|---|---|
| Baud Rate | 115200 Bits/s |
| Word Length | 8 Bits |
| Parity | None |
| Stop Bits | 1 |
| Data Direction | Receive and Transmit |
| Over Sampling | 16 Samples |

5. **NVIC Settings → USART2 global interrupt = Enable**.
6. Trong **System Core → NVIC**, đặt USART2 **Preemption Priority = 2**, **Sub Priority = 0**.
7. Giữ priority grouping **4 bits preemption / 0 bits subpriority**, thường HAL tạo sẵn `NVIC_PRIORITYGROUP_4`. SysTick giữ priority **15** như HAL configuration hiện tại.
8. Không bật DMA cho UART trong phiên bản này. App đang nhận từng byte bằng `HAL_UART_Receive_IT()`.

Sau sinh code, kiểm tra `USART2_IRQHandler()` trong `Core/Src/stm32f4xx_it.c` gọi `HAL_UART_IRQHandler(&huart2)`. Chỉ có một định nghĩa hàm ngắt này trong toàn project.

## 11. IWDG: watchdog độc lập

1. **System Core → IWDG → Activated**.
2. **Prescaler = 64**; **Reload / Down-counter reload value = 999**.
3. Đảm bảo **LSI** hoạt động; nếu Clock Configuration có cảnh báo LSI, bật nguồn LSI theo đề xuất của trình cấu hình.
4. IWDG không cần chân GPIO, NVIC hay DMA.

Với LSI danh định khoảng 32 kHz, timeout xấp xỉ `(999 + 1) × 64 / 32000 = 2 giây`; tần số LSI có sai số nên đây không phải bộ định thời chính xác.

Sau `MX_IWDG_Init()`, watchdog đã chạy. Mọi vòng lặp thử board và vòng điều khiển cuối cùng phải gọi `HAL_IWDG_Refresh(&hiwdg)` thường xuyên. Không bật hardware watchdog bằng option bytes cho bài setup này; dùng chế độ watchdog khởi động bằng phần mềm, mặc định thường là vậy.

Để tránh reset khi dừng ở breakpoint, đặt đoạn sau trong `main.c`, vùng **USER CODE BEGIN SysInit** trước các lệnh `MX_*_Init()`:

```c
/* USER CODE BEGIN SysInit */
#ifdef DEBUG
__HAL_DBGMCU_FREEZE_IWDG();
#endif
/* USER CODE END SysInit */
```

Kiểm tra cấu hình Debug có define `DEBUG`. Freeze chỉ phục vụ debug khi CPU halt; không thay việc refresh khi chương trình đang chạy.

## 12. Kiểm tra cấu hình rồi Generate Code

1. So bảng pin ở bước 7 với Pinout. Phải có **6 PWM, 12 ngõ encoder, 12 GPIO chiều quay, 2 UART, 2 SWD**, thêm PA5 nếu dùng LED.
2. Đảm bảo **TIM1/2/3/4/5/8 = encoder**, **TIM10/11/12/13/14 = PWM**; không dùng cùng timer cho cả hai nhiệm vụ.
3. Clock tree không có cảnh báo đỏ; timer clocks đều là **16 MHz**.
4. USART2 interrupt bật; timer interrupt và DMA không bật.
5. Lưu `.ioc` bằng **Ctrl+S**. Nếu IDE hỏi sinh code, chọn **Yes**; hoặc dùng nút **Generate Code** của trình cấu hình.
6. Chuyển về **C/C++ perspective** nếu IDE hỏi.
7. Trong Project Explorer, kiểm tra xuất hiện `.ioc`, `Core/Inc/main.h`, `Core/Src/main.c`, `Core/Src/stm32f4xx_it.c`, `Core/Src/stm32f4xx_hal_msp.c`, `Drivers/` và linker script cho F446RE.
8. Trong `main.c`, kiểm tra có các handle `htim1/2/3/4/5/8/10/11/12/13/14`, `huart2`, `hiwdg`, cùng các hàm `MX_*_Init()` tương ứng.

CubeMX tạo hàm khởi tạo peripheral, nhưng không tự chạy PWM/encoder hoặc tạo thuật toán điều khiển motor. Chúng sẽ được khởi động ở bước ghép app.

## 13. Cấu hình build Debug và Release

Nhấp phải project → **Properties → C/C++ Build → Settings**. Chọn cấu hình **Debug** trước, sau đó lặp lại cho **Release** hoặc dùng **All configurations** với các thông số chung.

| Thiết lập | Giá trị |
|---|---|
| MCU | STM32F446RETx |
| CPU | Cortex-M4 |
| Floating-point unit | FPv4-SP-D16 |
| Floating-point ABI | Hard |
| Define | USE_HAL_DRIVER, STM32F446xx; thêm DEBUG ở Debug |
| Debug optimization | -Og |
| Debug symbols | -g3 |
| Release optimization | -Os |
| C standard | C11 hoặc GNU11 |
| Runtime library | Standard C / newlib thường |
| Linker system calls | nosys.specs |
| Math library | m, khi ghép app hiện có |

Các tên CPU/FPU thường ở **MCU Settings**; optimization ở **MCU GCC Compiler → Optimization**. Runtime library thường ở **MCU/MPU Settings → Runtime library**; nếu bản IDE hiển thị lựa chọn nano trong linker, chọn newlib thường thay cho nano. Kiểm tra lệnh link trong Console **không còn `--specs=nano.specs`**. App dùng `snprintf("%lld", ...)` cho encoder 64 bit; bật tùy chọn printf float không thay thế hỗ trợ số nguyên 64 bit này.

Trong **MCU GCC Linker → Libraries**, kiểm tra có **m** nếu cần; không thêm thư viện cùng tên nhiều lần. Không cần `-u _printf_float` vì firmware hiện có in RPM bằng số nguyên `rpm_x100`.

Giữ startup và linker script **do project mới sinh ra**. Kiểm tra vùng Flash **512 KB**, RAM chính **128 KB**, Flash origin `0x08000000`, RAM origin `0x20000000`. Không thay bằng startup/linker của project cũ khi ghép app.

Trong **MCU Post build outputs**, bật tạo **Intel Hex** và **Binary** nếu cần. Build luôn tạo ELF; file HEX/BIN là bản bổ sung để nạp bằng công cụ khác.

## 14. Build và thử board chưa ghép app

Trước tiên kiểm tra cấu hình cơ bản với motor power tắt:

1. Trong `main.c`, sau toàn bộ `MX_*_Init()`, thêm đoạn dưới trong **USER CODE BEGIN 2**:

```c
/* USER CODE BEGIN 2 */
const uint8_t hello[] = "NUCLEO-F446RE ready; motor power OFF\r\n";
HAL_UART_Transmit(&huart2, (uint8_t *)hello, sizeof(hello) - 1, 100);
/* USER CODE END 2 */
```

2. Trong vòng `while (1)`, thêm vào vùng **USER CODE BEGIN 3**:

```c
/* USER CODE BEGIN 3 */
HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
HAL_IWDG_Refresh(&hiwdg);
HAL_Delay(200);
/* USER CODE END 3 */
```

3. Chọn **Project → Build Configurations → Set Active → Debug**.
4. Bấm biểu tượng búa hoặc **Project → Build Project**. Console phải báo **0 errors**.
5. Nếu bật post-build output, kiểm tra `Debug/<ten_project>.elf`, `.hex`, `.bin`.

Hai đoạn trên chỉ thử LED/UART/watchdog. PWM chưa được Start nên không có lệnh quay motor. Khi ghép app ở bước 16, thay chúng bằng `App_Init()`/`App_Poll()`.

## 15. Nạp và debug bằng ST-LINK

1. Cắm USB ST-LINK; đóng ứng dụng khác đang giữ ST-LINK nếu có. Motor 12 V vẫn tắt.
2. Chọn project → **Run → Debug Configurations… → STM32 C/C++ Application**, tạo cấu hình mới.
3. Tab **Main**: project đúng; **C/C++ Application = Debug/<ten_project>.elf**.
4. Tab **Debugger**: chọn **ST-LINK (ST-LINK GDB server)**, **Interface = SWD**. Tốc độ khởi đầu khoảng **1000 kHz** hoặc giá trị tương đương 1 MHz nếu giao diện có ô chọn.
5. Chọn reset bằng **hardware reset** nếu có và cấu hình **Connect under reset** khi cần phục hồi một firmware đang reset liên tục. Không thay option bytes chỉ để debug.
6. Tab **Startup**: bật tải executable xuống target; dùng breakpoint tại `main` cho lần kiểm tra đầu.
7. Bấm **Apply → Debug**. Nếu dừng ở đầu `main`, bấm **Resume (F8)**.
8. LED LD2 phải đổi trạng thái mỗi khoảng 200 ms. Nếu cứ reset, kiểm tra refresh IWDG và freeze khi halt.
9. Mở terminal serial tới COM đã ghi: **115200, 8 data bits, no parity, 1 stop bit, no flow control**. Reset board sau khi mở terminal để thấy dòng `ready`.
10. Khi xong debug, bấm **Terminate**. Để chạy bình thường, dùng cấu hình **Run** tương ứng hoặc reset board để chạy firmware đã nạp.

UART thử ở bước 14 chỉ phát một dòng khi khởi động, chưa xử lý lệnh nhận. Gửi lệnh motor chỉ hoạt động sau bước 16.

## 16. Ghép phần điều khiển sáu motor hiện có

Phần này cho project vừa tạo sử dụng app hiện tại mà vẫn giữ `.ioc` và code khởi tạo do CubeMX quản lý.

1. Chép **năm file** sau từ project `embedded_stm32` vào cùng vị trí trong project mới:

| Từ project hiện tại | Đến project mới |
|---|---|
| `Core/Inc/app.h` | `Core/Inc/app.h` |
| `Core/Inc/motor_hw.h` | `Core/Inc/motor_hw.h` |
| `Core/Inc/position_demo.h` | `Core/Inc/position_demo.h` |
| `Core/Src/app.c` | `Core/Src/app.c` |
| `Core/Src/motor_hw.c` | `Core/Src/motor_hw.c` |

2. Giữ `main.c`, startup assembly, HAL/CMSIS, `syscalls.c`, `sysmem.c` nếu được sinh, `stm32f4xx_it.c`, `stm32f4xx_hal_msp.c` và linker script của project mới. Không chép `main.c` cũ: file đó có cả cấu hình thủ công lẫn hàm ngắt và sẽ gây trùng định nghĩa.
3. Trong `main.c`, vùng **USER CODE BEGIN Includes**, thêm:

```c
/* USER CODE BEGIN Includes */
#include "app.h"
#include "motor_hw.h"
/* USER CODE END Includes */
```

4. Thay đoạn `hello` ở bước 14 bằng:

```c
/* USER CODE BEGIN 2 */
App_Init();
/* USER CODE END 2 */
```

`App_Init()` phải nằm **sau tất cả các `MX_*_Init()`**. Hàm này đã Start sáu PWM, Start sáu encoder, đặt motor dừng và bật nhận UART interrupt. Không Start lại cùng peripheral trong `main.c`.

5. Thay code nháy LED/Delay trong vòng lặp bằng:

```c
/* USER CODE BEGIN 3 */
App_Poll();
HAL_IWDG_Refresh(&hiwdg);
/* USER CODE END 3 */
```

Không giữ `HAL_Delay(200)` trong vòng điều khiển: app cần lấy mẫu encoder mỗi khoảng 100 ms và cập nhật duty mỗi khoảng 20 ms.

6. Trong `Error_Handler()`, vùng **USER CODE BEGIN Error_Handler_Debug**, đặt `Board_OutputsOff();` **trước** `__disable_irq()` và vòng lặp chờ. Giữ một định nghĩa Error_Handler do project mới tạo.
7. Nếu muốn lỗi CPU cũng tắt đầu ra ngay, trong vùng USER CODE đầu các hàm `HardFault_Handler`, `MemManage_Handler`, `BusFault_Handler`, `UsageFault_Handler` ở `stm32f4xx_it.c`, thêm `Board_OutputsOff();`; thêm include `motor_hw.h` trong vùng Includes của file đó. Giữ cấu trúc handler sinh sẵn, không chép định nghĩa handler từ `main.c` cũ.
8. Kiểm tra `SysTick_Handler()` sinh sẵn có `HAL_IncTick()`. Không thêm một SysTick_Handler thứ hai.
9. Kiểm tra `USART2_IRQHandler()` sinh sẵn gọi HAL; `HAL_UART_RxCpltCallback()` và `HAL_UART_ErrorCallback()` đã có trong `app.c`, không tạo bản thứ hai.
10. Bấm **Refresh (F5)** project rồi Build. Nếu có lỗi `htim*` chưa định nghĩa, kiểm tra timer đã bật và code được sinh. Nếu có lỗi multiple definition, tìm file nguồn bị chép trùng; không xóa startup/HAL để chữa lỗi này.
11. Build cả Debug và Release sau khi áp dụng runtime library ở bước 13. Nạp Debug, mở terminal và reset board. Dòng khởi động phải bắt đầu bằng **`6 motors STOPPED`**.

## 17. Thử encoder và motor theo thứ tự

Đây là thử nghiệm PWM/RPM và quay góc tương đối của firmware hiện có. Việc cấu hình peripheral đủ không tự tạo homing, giới hạn góc khớp, bù trọng lực hoặc quỹ đạo cánh tay. Kê/đỡ cánh tay cơ khí khi thử; tắt công suất trước khi nạp, reset hoặc đặt breakpoint.

### 17.1. Chỉ đọc encoder

1. Giữ 12 V motor tắt. Sau khi Nucleo đã khởi tạo, cấp 5 V encoder như [sơ đồ dây trực tiếp](WIRING_DIRECT_CONTROL_EN.md).
2. Terminal đặt **115200 8N1, no flow control**, kết thúc lệnh bằng CR, LF hoặc CRLF.
3. Gửi `? 1` để xem motor 1. Các dòng trạng thái cũng có thể xuất hiện định kỳ.
4. Nếu cơ cấu cho phép quay trục mà không ép hộp số, quay nhẹ và kiểm tra `raw_count` thay đổi. Nếu không thể quay tay, kiểm tra encoder khi chạy motor ở bước kế tiếp, không cố vặn ngược hộp số.
5. Lặp lại `? 2` đến `? 6`. Mỗi bộ đếm phải ứng với đúng motor.

Bản hiện tại nối encoder 5 V trực tiếp vào các chân FT/FTf đã chọn. Bắt buộc digital AF, No pull và cấp nguồn Nucleo trước encoder; tắt 5 V encoder trước reset/nạp/debug/rút USB. Xem điều kiện đầy đủ trong [hướng dẫn đấu trực tiếp](WIRING_DIRECT_CONTROL_EN.md).

### 17.2. PWM một motor mỗi lần

1. Đảm bảo arm được đỡ, chân driver đã đấu đúng, PWM ban đầu bằng 0. Cấp 12 V sau khi terminal báo STOPPED.
2. Gửi `D 1 10` để thử M1 ở 10% duty. Gửi `D 1 0` để dừng M1; gửi `S` để dừng cả sáu.
3. Nếu 10% chưa thắng tải, không tăng ngay lên 80%; kiểm tra tải, đấu dây và thử khi cơ cấu được giải phóng phù hợp.
4. Gửi `D 1 -10` để thử chiều ngược khi điều kiện cơ khí cho phép. Firmware chờ dừng trước khi đổi chiều; đây không phải dừng tức thời cơ khí.
5. Theo dõi `? 1`, rồi dừng và lặp lại từng motor 2–6.
6. Khi motor đang ở mode điều khiển, gửi `K` định kỳ, ví dụ mỗi 2–5 giây. Quá 10 giây không có lệnh/keepalive phù hợp, firmware dừng và chốt lỗi timeout cho cả hệ.
7. Nếu lỗi đã chốt, dừng công suất và xử lý nguyên nhân; gửi `X` để xóa lỗi và giữ trạng thái dừng trước khi thử lại.

### 17.3. Hiệu chuẩn rồi thử RPM

1. Đo **số đếm trên một vòng trục ra hộp số**, dùng `raw_count` khi quay đúng một vòng hoặc nhiều vòng rồi chia trung bình. Encoder mode là quadrature; không nhập PPR quảng cáo chưa quy đổi.
2. Dừng motor và gửi `C 1 <so_dem_da_do>`, ví dụ `C 1 2096` **chỉ nếu đã xác nhận** 2096 đếm/vòng. Giá trị 2096 trong app là mặc định tham khảo, không phải phép đo của motor bạn.
3. Khi lệnh duty dương làm count tăng, gửi `E 1 1`; nếu count giảm, gửi `E 1 -1`. Dừng trước khi nhập C/E.
4. Gửi `R 1 10` để thử target 10 RPM; `K` để duy trì; `D 1 0` hoặc `S` để dừng.
5. Lặp lại C/E riêng cho từng motor. Hiệu chuẩn trong app lưu ở RAM và mất khi reset.
6. Hệ số PI hiện tại `KP = KI = 0.60` trong `app.c` là điểm xuất phát của prototype, cần chỉnh theo tải từng khớp. Chưa có xác minh phần cứng hoặc ổn định cơ khí cho arm của bạn.

## 18. Checklist trước khi coi setup hoàn tất

- [ ] Target đúng NUCLEO-F446RE / STM32F446RETx, không chọn F446ZE.
- [ ] Workspace khác thư mục project.
- [ ] `.ioc` mở được; Generate Code hoạt động.
- [ ] SYS = Serial Wire, giữ PA13/PA14; không SWO/JTAG trên chân encoder.
- [ ] HSI/SYSCLK/HCLK/PCLK1/PCLK2 và timer clocks đều 16 MHz.
- [ ] TIM2/TIM5 period 4294967295; bốn encoder còn lại 65535; IC filter 6.
- [ ] TIM12 có hai PWM; TIM10/11/13/14 mỗi timer một PWM; PSC 0, ARR 1599, pulse 0.
- [ ] Mười hai GPIO chiều quay ban đầu Low, Pull-down.
- [ ] USART2 PA2/PA3, 115200 8N1; interrupt bật priority 2.
- [ ] IWDG prescaler 64, reload 999; vòng lặp refresh; debug freeze hoạt động.
- [ ] App khởi động sau đủ MX init; không trùng handle hoặc IRQ/callback.
- [ ] Debug/Release build không lỗi; newlib thường hỗ trợ `%lld`.
- [ ] Nạp/debug qua ST-LINK/SWD, terminal thấy `6 motors STOPPED` sau ghép app.
- [ ] Sáu encoder kiểm tra đúng motor, chiều và số đếm/vòng được đo.
- [ ] S/D n 0 dừng đúng; keepalive/timeout hoạt động trong điều kiện thử có kiểm soát.

## 19. Những lỗi thường gặp

| Biểu hiện | Kiểm tra/cách xử lý |
|---|---|
| `overlaps the workspace location` | Chọn workspace riêng, không dùng thư mục mã nguồn làm workspace. |
| Chỉ thấy Information Center | Đóng tab, Ctrl+M nếu đang phóng to; mở Project Explorer. |
| Không có `.ioc` | Kiểm tra lúc tạo đã chọn STM32Cube, không chọn Empty. Project cũ hiện tại chưa có `.ioc`. |
| Chân encoder bị khóa | SYS chọn Serial Wire; tắt SWO/JTAG; bỏ peripheral mặc định đang giữ chân. |
| PWM ra sai tần số | Kiểm tra timer clock thực tế, PSC và ARR; giữ 16 MHz/0/1599. |
| Encoder luôn 0 | Timer đã Start chưa, hai chân CH1/CH2 đúng chưa, nguồn/ground/tín hiệu A/B trực tiếp đúng chưa; chân phải No pull. |
| Không thấy COM | Kiểm tra cáp dữ liệu, driver ST-LINK, đúng cổng USB ST-LINK và solder bridge board. |
| UART hiện chữ nhưng không nhận lệnh | USART2 IRQ phải bật; handler gọi HAL; app Receive_IT đã chạy; terminal có newline. |
| Reset khi breakpoint | Freeze IWDG trong Debug; không dùng HAL_Delay ở thời điểm tick bị halt. |
| `multiple definition` | Trùng main/IRQ/startup do chép cả project cũ; chỉ ghép bốn file app/hardware ở bước 16. |
| raw_count in sai hoặc bị `%lld` | Kiểm tra cả Debug/Release dùng standard newlib, bỏ nano.specs. |
| `R` bị từ chối | Phải đặt C và E cho đúng motor sau mỗi reset. |
| Quay rồi dừng sau khoảng 10 s | Firmware command timeout; gửi keepalive K khi còn chủ động điều khiển. |
| `.ioc` sinh lại làm mất chỉnh sửa | Chỉ sửa vùng USER CODE, bật Keep User Code; giữ app trong file riêng. |

## 20. Lưu vào Git

Giữ `.ioc`, `.project`, `.cproject`, `.settings`, `Core/`, `Drivers/`, linker script, file `.launch` nếu muốn chia sẻ cấu hình debug, README và tài liệu/license.

Bỏ qua `.metadata/`, `Debug/`, `Release/`, `build/`, các file compiler sinh tự động như `.o`, `.d`, `.su`, `.cyclo`. Workspace riêng không đưa vào repo mã nguồn.

Ghi nhớ phiên bản: **CubeIDE 1.17.0**, phiên bản **STM32CubeF4**, clock và pinout đã dùng. Không đổi tool/firmware package tự động trong lần regenerate nếu chưa chủ động kiểm tra diff.

Tài liệu này đã đối chiếu với pinout, giá trị HAL và app hiện tại; project hiện tại đã từng build Debug/Release bằng CubeIDE 1.17. Các bước tạo `.ioc` mới và thử board là quy trình để bạn thực hiện, chưa phải xác nhận đã tạo/nạp một project mới hoặc kiểm chứng phần cứng.
