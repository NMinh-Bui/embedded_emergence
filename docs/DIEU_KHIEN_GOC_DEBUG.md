# Chỉnh góc và duty trong code rồi build, flash và debug

Firmware điều khiển 6 motor FIT0185 qua 3 driver DRI0041. Bạn **không cần gửi lệnh** hay mở terminal để chạy chuỗi góc. Mỗi lần MCU khởi động, firmware chờ 15 giây rồi tự chạy chuỗi đã khai báo **một lần**. Thời gian chờ được tính khi CPU đang chạy; nếu debugger đang dừng ở breakpoint thì đồng hồ chương trình cũng dừng.

## 1. Chỉnh các con số

Trong STM32CubeIDE 1.17, mở `Core/Inc/position_demo.h` và tìm `position_demo_steps`:

```c
static const PositionDemoStep position_demo_steps[] = {
    {1,  10, 25, 12},
    {1, -10, 25, 12}
};
```

Mỗi dòng là `{motor_id, degrees, duty_max_percent, duty_min_percent}`. Motor ID từ 1 đến 6; góc dương quay theo chiều IN1, góc âm theo chiều IN2. Ví dụ `{2, 20, 30, 10}` cho M2 quay +20° với duty tối đa 30% khi còn xa đích, giảm về duty yêu cầu 10% khi còn cách đích 15°. Các bước chạy lần lượt, tính **tương đối** từ vị trí trục ra của hộp số tại thời điểm bắt đầu từng bước. Góc mỗi bước từ 1° đến 360° theo trị tuyệt đối. Cả hai duty phải trong 5–80%, và `duty_min_percent <= duty_max_percent`; nếu sai, chuỗi sẽ không khởi động. Bạn có thể thêm/bớt dòng, giữ ít nhất một dòng; không cần sửa `app.c`.

**Lưu ý về giới hạn duty:** Firmware hiện chỉ chấp nhận `duty_max_percent` và `duty_min_percent` từ **5% đến 80%**, với `min <= max`. Ví dụ `{1, 30, 80, 5}` hợp lệ, còn `{1, 30, 100, 0}` sẽ bị từ chối và **toàn bộ chuỗi demo không khởi động**. Đây là giới hạn do code đặt, không phải số watt hay giới hạn công suất đã đo của motor/driver. Không cần đặt `duty_min = 0` để dừng: khi tới đích, code tự đưa PWM về **0%**. Khi bắt đầu, PWM cũng tăng dần từ 0; `duty_min` chỉ là mức yêu cầu trong vùng gần đích. Muốn cho phép 100% hoặc 0% trong cấu hình cần thay đổi logic giới hạn và kiểm tra lại hành vi dừng, không chỉ sửa bốn số của bước demo.

`initial_encoder_calibration` trong cùng file chứa `{counts_per_rev, encoder_sign}` cho M1–M6. M1 hiện có `{2096, 1}` để chạy mẫu mà không cần terminal. **2096 là giá trị danh định và dấu +1 mới là giả định**; cần kiểm tra đúng số đếm/vòng trục ra và chiều tăng encoder của motor thực tế trước khi lắp cánh tay có tải. Nếu motor chạy ngược với số đếm dự kiến, firmware sẽ chốt lỗi `encoder_direction`; sau khi tắt nguồn, đổi dấu thành `-1` rồi nạp lại. M2–M6 vẫn `{0, 0}` và sẽ bị từ chối nếu thêm vào chuỗi trước khi điền calibration thực tế. Không có cảm biến gốc, nên góc không phải vị trí tuyệt đối của khớp robot.

`POSITION_AUTO_START_DELAY_MS` là thời gian chờ, mặc định 15000 ms. `POSITION_AUTO_RUN` bằng 1 để tự chạy; đổi thành 0 nếu muốn tắt tính năng này. `POSITION_SLOW_WINDOW_DEG` mặc định 15°: trong khoảng này chương trình yêu cầu duty_min, ngoài khoảng này yêu cầu duty_max. Vì bước mẫu chỉ 10°, **nó yêu cầu duty_min 12% từ đầu**; duty_max 25% chỉ có tác dụng với bước dài hơn 15°. PWM thực tế vẫn tăng dần từ 0 khi khởi động và về 0 khi dừng, nên duty_min không phải mức sàn mọi thời điểm. `POSITION_FAST_DUTY`/`POSITION_SLOW_DUTY` 25%/12% chỉ là mặc định cho lệnh serial `A`, không điều khiển chuỗi demo. `POSITION_TOLERANCE_DEG` là dung sai encoder 2°. Nếu muốn thử một bước duy nhất, giữ một dòng `{1, 10, 25, 12}`. Đừng tăng góc trước khi kiểm tra hành trình cơ khí.

## 2. Build, nạp và chạy

1. Đỡ chắc cánh tay; nên thử M1 chưa gắn tải trước. Tắt nguồn **12 V motor** và **5 V encoder**. Nucleo dùng USB trên cổng ST-LINK; giữ USB cắm.
2. Sửa số trong `position_demo.h`, Save, chọn cấu hình **Debug**, rồi **Project > Build Project**. Kiểm tra không có build error.
3. Chọn **Run > Debug Configurations… > STM32 C/C++ Application**, chọn `Debug/embedded_stm32.elf`, debugger **ST-LINK / SWD**, rồi **Debug**. Nếu dừng ở `main()`, nhấn **Resume (F8)**. Debugger sẽ nạp firmware mới vào flash. Có thể dùng Run thay Debug nếu đã tạo run configuration tương ứng.
4. Sau khi MCU bắt đầu chạy bằng USB, bật **5 V encoder** rồi **12 V driver** trước khi hết 15 giây. Chuỗi tự chạy một lần và dừng. Không cần Virtual COM Port hay lệnh `P`. Nếu chưa bật kịp nguồn, hãy tắt 12 V rồi 5 V, reset/chạy lại Nucleo, rồi cấp nguồn theo đúng thứ tự; không tự thử lại khi quá thời gian.
5. Muốn đổi góc hoặc hai mức duty, sửa các số trong header, build và flash lại. Việc chỉ nhấn Reset sẽ chạy lại chuỗi cũ đã nạp.

**Luôn tắt 12 V trước khi đặt breakpoint hoặc bước từng dòng.** CPU dừng nhưng timer PWM có thể giữ trạng thái cũ. Tắt 12 V rồi 5 V trước khi reset/nạp/rút USB; vì A/B encoder nối thẳng tới chân MCU, không được để encoder 5 V cấp vào Nucleo khi Nucleo mất nguồn USB.

## 3. Quan sát khi debug

Đặt breakpoint trong `start_position_move()` hoặc `sample_motor()` khi **12 V đang tắt**. Trong Expressions, `motors[0]` là M1; xem `position`, `target_count`, `mode`, `duty`, `position_max_duty`, `position_min_duty`, `fault`, `demo_step` và `auto_armed`. `mode=0` là dừng, `mode=3` là chạy góc. Khi muốn theo dõi lúc đang quay, dùng Live Expressions hoặc Virtual COM Port ở 115200 8N1 để xem trạng thái, tránh dừng CPU. Serial là tùy chọn: `S` dừng/hủy chuỗi, `P` chạy lại chuỗi sau khi hoàn tất, `? 1` xem M1. Gửi bất kỳ lệnh serial hoàn chỉnh nào trong thời gian chờ cũng hủy lần tự chạy đang chờ.

## 4. Giới hạn

Điều khiển này dựa trên số đếm encoder của trục ra và giảm PWM gần đích. Chưa có homing, công tắc hành trình, giới hạn góc khớp, cảm biến dòng, bù khe hở hộp số hay cơ cấu giữ tải. Khi một motor chốt lỗi, cả sáu motor đều dừng. Không để cánh tay tự do rơi khi mất lực motor; đo giới hạn và hiệu chỉnh từng motor trước khi chạy đầy đủ sáu motor.
