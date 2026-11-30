# Mở embedded_stm32 bằng STM32CubeIDE 1.17

Thư mục project là thư mục bạn vừa clone, nơi có `.project` và `.cproject`.

Đã có `.project` và `.cproject` để IDE nhận diện, cùng hai cấu hình Debug/Release cho STM32F446RE. Chương trình điều khiển và thư viện hiện có được dùng trực tiếp.

## Mở workspace và import project

Mở STM32CubeIDE 1.17 rồi chọn một thư mục workspace riêng, nằm ngoài
thư mục đã clone. Nếu lỗi `embedded_stm32 overlaps the workspace location`
xuất hiện, chọn workspace khác qua **File → Switch Workspace → Other…**.

1. Chọn **File → Import… → General → Existing Projects into Workspace → Next**.
2. Ở **Select root directory**, chọn thư mục đã clone.
3. Chọn **embedded_stm32**, để **Copy projects into workspace** không được chọn, rồi **Finish**.

Nếu IDE thông báo project đã tồn tại trong workspace, mở project đó trong Project Explorer. Root directory phải là thư mục chứa `.project`, không phải `Core` hoặc `Debug`.

## Build

Chọn project **embedded_stm32**, chọn cấu hình **Debug** rồi bấm biểu tượng búa hoặc **Project → Build Project**. Đổi cấu hình bằng **Project → Build Configurations → Set Active → Debug/Release**.

| Cấu hình | Kết quả |
|---|---|
| Debug | `Debug/embedded_stm32.elf`, `.hex`, `.bin` |
| Release | `Release/embedded_stm32.elf`, `.hex`, `.bin` |

IDE tự dùng ARM GCC và Make kèm bản CubeIDE đã cài. Thư viện HAL/CMSIS ở ngay trong project. Script `build.ps1` vẫn dùng được và tạo bộ file riêng trong `build/` như trước.

## Các thiết lập đã thêm

- MCU: STM32F446RETx, Cortex-M4, FPU FPv4-SP-D16 và ABI hard.
- Nguồn biên dịch: `Core/Src` và `Drivers/HAL/Src`.
- Header: `Core/Inc`, `Drivers/HAL/Inc`, `Drivers/CMSIS/Device`, `Drivers/CMSIS/Core`.
- Define: `STM32F446xx`, `USE_HAL_DRIVER`; thêm `DEBUG` cho bản Debug.
- Linker: file `STM32F446RE_FLASH.ld` đang có trong project.
- Newlib thường, để định dạng số đếm encoder 64 bit hoạt động.
- `.gitignore` bỏ qua `.metadata`, `Debug`, `Release` và `build`; giữ cấu hình IDE và mã nguồn để đưa vào Git.

Project chưa có `.ioc`: cấu hình GPIO/timer/clock hiện nằm trong `Core/Src/main.c`. Có thể mở, sửa, build và tạo cấu hình debug trong CubeIDE; phần chỉnh chân bằng giao diện CubeMX chưa được tạo. Không cần tạo lại project hoặc sinh lại main.c để mở bản này.

## Debug hoặc nạp board

Sau khi build, chọn project và **Run → Debug Configurations… → STM32 C/C++ Application** để tạo cấu hình ST-LINK/SWD cho file ELF Debug. Chưa có kiểm chứng kết nối board trong lần setup này. Tắt nguồn motor khi nạp hoặc đặt breakpoint.

## Kết quả kiểm tra

Đã import và build bằng chính STM32CubeIDE **1.17.0** trên máy, qua chế độ build không mở cửa sổ GUI và trong workspace kiểm tra riêng. Debug và Release đều tạo ELF/HEX/BIN với **0 lỗi**. Có 3 cảnh báo tham số `Banks` không dùng trong thư viện HAL của ST. Các file mã nguồn trong Core/Drivers được kiểm tra giữ nguyên nội dung sau setup.

Sau khi sửa lỗi import, Debug cũng đã build thành công trong workspace `D:\MASTER\MDN\Emergence\cubeide_workspace`: **0 lỗi, 3 cảnh báo HAL**.

Đã dọn `.metadata` cũ bị tạo nhầm trong thư mục mã nguồn và các thư mục build sinh tự động (`Debug`, `Release`, `build`). Workspace đang dùng nằm riêng tại `D:\MASTER\MDN\Emergence\cubeide_workspace`. Khi build lại, IDE sẽ tạo lại thư mục kết quả cần thiết.
