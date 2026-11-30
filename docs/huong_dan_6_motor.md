# Cánh tay robot: kết nối trực tiếp, chỉ ba loại thiết bị

Bản hiện tại: NUCLEO-F446RE cấp qua USB, ba DRI0041 và sáu FIT0185. Bỏ cả đệm điều khiển và IC chuyển mức encoder. Pinout motor giữ nguyên; đây là phương án prototype cần đo điện áp/dòng thực tế.

- [Sơ đồ driver 1](day_driver_1.png)
- [Sơ đồ driver 2](day_driver_2.png)
- [Sơ đồ driver 3](day_driver_3.png)
- [Toàn bộ sơ đồ PNG](so_do_6_motor_tung_day.png)
- [Danh sách 68 dây](wiring_68_wires_en.csv)
- [Hướng dẫn đấu nối tiếng Anh đầy đủ](WIRING_DIRECT_CONTROL_EN.md)
- [Mở project hiện có](CUBEIDE_1_17.md)
- [Tạo project CubeIDE từ đầu](TAO_PROJECT_CUBEIDE_1_17_TU_DAU.md)

Mỗi nét là một dây vật lý riêng. W001-W068 là mã của bản mới, thay cho W001-W101 cũ. Nguồn ngoài được biểu diễn bằng nhãn đầu nối, không phải module thêm vào sơ đồ. Ba trang dùng cùng một Nucleo.

Nucleo dùng USB. Nguồn 12 V ngoài cấp chân công suất driver. Nguồn 5 V ngoài cấp dây xanh dương của encoder. Chân +5V/REF trên driver là đầu vào tham chiếu logic: nối 3V3 của Nucleo, không nối 5 V ngoài khi GPIO điều khiển là 3,3 V.

GND Nucleo, GND tín hiệu driver, GND encoder và âm nguồn công suất có chung tham chiếu theo sơ đồ. Dòng motor phải về PGND bằng dây công suất, không chạy qua dây GND Nucleo. Liên kết W068 chỉ thêm nếu hai nguồn chưa chung âm từ trước.

Thứ tự: USB Nucleo → MCU bắt đầu chạy và chờ 15 giây → bật 5 V encoder → bật 12 V motor trước khi hết thời gian chờ. Trước reset/nạp/debug/rút USB: tắt 12 V motor rồi tắt 5 V encoder. FT/FTf chịu 5 V trong điều kiện cấp nguồn/cấu hình đúng; bản trực tiếp không có mạch bảo vệ thứ tự nguồn hoặc cách ly lỗi.

Hướng dẫn cấu hình bước quay và debug: [DIEU_KHIEN_GOC_DEBUG.md](DIEU_KHIEN_GOC_DEBUG.md).

## 1. Phân chia motor và chân

Driver 1: M1 ở kênh A, M2 ở kênh B. Driver 2: M3/M4. Driver 3: M5/M6. Có thể gán M1–M6 cho các khớp theo cơ khí của bạn; mã chưa giả định khớp nào là vai, khuỷu hoặc cổ tay.

| Motor | Driver/kênh | PWM tới ENA/ENB | Hai chân chiều tới IN1/IN2 hoặc IN3/IN4 | Encoder A/B | Timer encoder |
|---|---|---|---|---|---|
| M1 | 1/A | PB14, TIM12_CH1 | PC0 / PC1 | PA15 / PB3 | TIM2, 32 bit |
| M2 | 1/B | PB15, TIM12_CH2 | PC2 / PC3 | PB4 / PB5 | TIM3, 16 bit |
| M3 | 2/A | PB8, TIM10_CH1 | PC4 / PC5 | PB6 / PB7 | TIM4, 16 bit |
| M4 | 2/B | PB9, TIM11_CH1 | PC10 / PC11 | PA0 / PA1 | TIM5, 32 bit |
| M5 | 3/A | PA6, TIM13_CH1 | PC12 / PD2 | PA8 / PA9 | TIM1, 16 bit |
| M6 | 3/B | PA7, TIM14_CH1 | PB0 / PB1 | PC6 / PC7 | TIM8, 16 bit |

PWM và các chân chiều nối **trực tiếp** GPIO STM32 tới driver trong bản prototype này. Encoder A/B nối trực tiếp tới các chân FT/FTf của STM32; cấu hình digital AF, không pull-up/pull-down. Pinout và chương trình điều khiển giữ nguyên.

TIM1/2/3/4/5/8 dành cho sáu encoder; PWM dùng các timer khác để không xung đột chế độ. PA13/PA14 vẫn dành cho SWD; PA2/PA3 vẫn là USART2 nối ST-LINK Virtual COM. Không bật SWO trace trên PB3 hoặc JTAG trên PA15/PB4. Mapping timer/AF đối chiếu từ [datasheet STM32F446RE](https://www.st.com/resource/en/datasheet/stm32f446re.pdf).

Phải dùng cả header **ST Morpho CN7/CN10**, không chỉ header Arduino. Bảng dưới chỉ số chân connector, không phải chân của chip LQFP64. Đối chiếu hướng chân 1 và nhãn CN trên board; xem [UM1724, hình NUCLEO-F446RE](https://www.st.com/resource/en/user_manual/um1724-stlinkv21-in-circuit-debuggerprogrammer-for-stm8-and-stm32-stmicroelectronics.pdf).

| Motor | PWM | IN đầu / IN sau | Encoder A / B |
|---|---|---|---|
| M1 | CN10-28 | CN7-38 / CN7-36 | CN7-17 / CN10-31 |
| M2 | CN10-26 | CN7-35 / CN7-37 | CN10-27 / CN10-29 |
| M3 | CN10-3 | CN10-34 / CN10-6 | CN10-17 / CN7-21 |
| M4 | CN10-5 | CN7-1 / CN7-2 | CN7-28 / CN7-30 |
| M5 | CN10-13 | CN7-3 / CN7-4 | CN10-23 / CN10-21 |
| M6 | CN10-15 | CN7-34 / CN10-24 | CN10-4 / CN10-19 |

## 5. Build và chạy tại thư mục mới

Máy đã có CubeIDE 1.17 và ARM GCC. Bộ mã chứa thư viện HAL/CMSIS, không cần tải gói CubeF4 để build bằng script. Mở PowerShell:

```powershell
Set-Location 'D:\MASTER\MDN\Emergence\embedded_stm32'
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Script tìm ARM GCC đã cài; nếu không tìm được, truyền `-ToolchainBin 'C:\duong-dan\tools\bin'`. Bypass chỉ áp dụng cho tiến trình PowerShell này. Kết quả: `build/motor_f446re.hex`, `.bin`, `.elf`.

Tắt 12 V motor và 5 V encoder khi nạp/reset/debug. Cắm USB mini-B có dữ liệu; CN2 giữ hai jumper, JP5 ở U5V, JP6/IDD được gắn. Trong [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html), chọn ST-LINK/SWD, Connect rồi nạp HEX và Verify. Nếu dùng BIN, địa chỉ 0x08000000. Nạp sẽ thay firmware đang có trên MCU. Reset/chạy MCU bằng USB, sau đó bật 5 V encoder rồi 12 V motor trước khi hết 15 giây chờ; chuỗi góc khai báo trong `Core/Inc/position_demo.h` tự chạy một lần. VCP 115200 8N1 chỉ cần nếu muốn xem trạng thái hoặc gửi lệnh thủ công.

Không cấp cả sáu motor trên cánh tay ngay lần đầu. Cố định/đỡ cơ cấu, thử riêng từng motor không tải hoặc tháo liên kết cơ khí phù hợp, xác nhận chiều và encoder, rồi tăng dần số motor chạy cùng lúc. Khi sửa dây/nạp/debug, tắt 12 V; breakpoint có thể giữ PWM ở trạng thái trước khi dừng CPU.

## 6. Câu lệnh mới

Lệnh D/R/A/C/E/Z có **ID motor 1–6**. Lệnh cũ `D20` không còn dùng. Mỗi lệnh gửi một dòng, Enter/CR/LF. `S` dừng tất cả ngay khi ký tự được phần mềm nhận và xử lý.

| Lệnh | Ý nghĩa |
|---|---|
| `D 1 20` | M1 chạy duty 20% |
| `D 6 -20` | M6 chạy ngược duty 20% |
| `D 2 0` | Chỉ dừng M2 |
| `S` | Dừng cả sáu motor |
| `C 1 2096` | Đặt số đếm/vòng trục ra M1, sau khi đo |
| `E 1 1` / `E 1 -1` | Đặt dấu encoder M1 |
| `R 1 20` | M1 giữ mục tiêu 20 RPM, cần C/E trước |
| `A 1 30` / `A 1 -30` | Lệnh serial tùy chọn: quay trục ra M1 tương đối; cần calibration hợp lệ từ code hoặc RAM |
| `P` | Tùy chọn: chạy lại chuỗi trong `Core/Inc/position_demo.h`; chuỗi tự chạy một lần sau khi khởi động |
| `Z 1` | Đặt raw_count M1 về 0, khi M1 đã dừng |
| `K` | Gia hạn timeout cho tất cả motor |
| `K 2` | Chỉ gia hạn motor M2 |
| `?` / `? 2` | Yêu cầu trạng thái tất cả / riêng M2 |
| `X` | Xóa lỗi toàn hệ thống và giữ cả sáu dừng |

Duty: 0 hoặc ±5…80%; RPM mục tiêu: ±60. Lệnh A giới hạn ±360° trục ra, có timeout riêng 15 giây và không cần K. Các chế độ duty/RPM có timeout 10 giây; gửi K mỗi 2–5 giây nếu muốn chạy lâu. Nếu **một** motor đang chạy bị timeout hoặc lỗi phản hồi/đảo chiều, cả sáu dừng và khóa chạy cho tới khi đã sửa nguyên nhân rồi gửi X. `src=3` nghĩa lỗi bắt nguồn từ M3; `src=0` là lỗi chung như UART. Dừng bằng D n 0 hoặc S là lệnh bình thường và không tạo lỗi.

Trạng thái tự in luân phiên một motor mỗi khoảng 100 ms, mỗi motor xuất hiện khoảng 600 ms/lần. `rpm_x100=2000` nghĩa 20 RPM. `raw_count` tích lũy theo dây A/B; E chỉ hiệu chỉnh dấu RPM. `cal=1/1` nghĩa đã đặt số đếm và dấu cho motor đó. Duty dưới 5% cho xung thực bằng 0.

Hiệu chuẩn riêng **cả sáu**: số đếm trên một vòng trục ra phải được đo với chế độ TI12 hiện tại. Không tự nhân 2096 lên bốn lần; quy ước CPR của hãng có thể đã tính cạnh. Gửi Z n khi dừng, đo chênh raw_count trên số vòng đã biết; không cố vặn hộp số nếu khó quay. Có thể chạy chậm để đo, tính cả đoạn đến khi trục dừng. Sau đó C n giá_trị. Chạy D n 20 kiểm tra raw_count: tăng → E n 1, giảm → E n -1. Thử R n 20 sau khi đã dừng và đặt C/E.

Chuỗi demo trong `Core/Inc/position_demo.h` khai báo `{motor_id, degrees, duty_max_percent, duty_min_percent}` cho từng bước. Duty trong khoảng 5–80%; `min <= max`. Ví dụ `{1, 30, 80, 5}` hợp lệ; `{1, 30, 100, 0}` bị từ chối và chuỗi không chạy. Duty_min không cần bằng 0 để dừng, vì code tự đưa PWM về 0 khi tới đích. Với bước mẫu 10° và vùng giảm duty 15°, chỉ duty_min được yêu cầu.

Calibration qua lệnh C/E chỉ lưu RAM; sau reset phải đặt lại cho từng motor nếu dùng lệnh này. M1 có mặc định danh định `{2096, 1}` trong `Core/Inc/position_demo.h` để tự chạy mẫu; cần đo và xác nhận trước khi gắn tải. Với M2–M6, nhập calibration đã đo vào file đó trước khi thêm các motor này vào chuỗi tự chạy. Chưa có lưu Flash, chưa có homing hoặc bù backlash. Các timer 16 bit được xử lý tràn theo modulo; với tốc độ motor này và số đếm dự kiến, chênh lệch giữa hai mẫu 100 ms nằm trong miền có thể giải mã.

