# Firmware STM32F401 (Black Pill) – RC Controller v1.5

Chức năng:
- **Nguồn:** chốt nguồn (PB10), bật/tắt Pi (PB1), bắt tay tắt máy với Pi (PB6 → GPIO17, PB7 ← GPIO27). Logic nằm ở `../power_ctrl.c`.
- **Đầu vào:** đọc 2 joystick, 2 biến trở (ADC + DMA, trung bình 16 mẫu, có hiệu chỉnh VDDA), 2 switch, nút KEY và nút nguồn.
- **Pin 2S:** đo áp tổng và từng cell, báo LOW/CRITICAL, LED D6, tự tắt máy khi pin cạn.
- **Giao tiếp:** gửi dữ liệu nhị phân sang Pi qua USART1. Có console test qua USB CDC (cùng cổng USB-C dùng để nạp DFU).
- **Bảo vệ:** watchdog 2 s. Sau reset mềm, trạng thái nguồn được giữ nguyên (lệnh `reset`, `dfu`, watchdog, NRST).
- **Test RF không cần Pi:** có chế độ xuất CRSF thẳng sang E77.

## Build
Mở Git Bash trong thư mục này:
```
make                      # build/rc_stm32.elf .hex .bin
make test HOSTCC=/c/Qt/Tools/mingw1310_64/bin/gcc.exe   # unit test trên PC
```
Yêu cầu: `arm-none-eabi-gcc` (đã có bản 10.3) và STM32CubeF4 V1.28.3 trong `%USERPROFILE%/STM32Cube/Repository`. Nếu Cube nằm chỗ khác thì đổi biến `CUBE=`.

Phân vùng flash:
- Sector 0: bảng vector.
- **Sector 1 (0x08004000): lưu cấu hình và hiệu chỉnh.**
- Từ sector 2 (0x08008000) trở đi: code.

## Nạp qua USB DFU
1. Đưa Black Pill vào DFU bằng một trong hai cách:
   - Giữ **BOOT0**, bấm thả **NRST**, rồi thả BOOT0.
   - Nếu firmware này đang chạy: gõ `dfu` trong console.
2. Nạp bằng một trong hai công cụ:
   - **STM32CubeProgrammer** (khuyên dùng): chọn kết nối USB, mở `build/rc_stm32.elf` hoặc `.hex`, bấm Download. Cách này **giữ nguyên hiệu chỉnh**, vì chỉ xóa sector 0 và từ sector 2 trở đi.
   - **dfu-util**: `make flash-dfu`, dùng file `.bin`. File .bin phủ cả sector 1 nên **mất hiệu chỉnh**.

Một số Black Pill F401 lần đầu khó vào DFU. Nếu không vào được thì thử giữ BOOT0 rồi mới cắm cáp USB, hoặc thử lại vài lần.

Lưu ý khi nạp lúc board đang chạy bằng pin:
- Lệnh `dfu` vẫn giữ PB1 nên Pi không bị mất điện.
- Bootloader ROM có thể nhả PB10. Vì vậy **luôn cắm USB khi nạp**, để Black Pill được cấp điện từ USB.

## Console test (USB CDC)
Cắm USB-C của Black Pill. Máy tính sẽ nhận thêm một cổng COM (Windows 10+ không cần cài driver). Mở bằng PuTTY, Tera Term hoặc Serial Monitor của VS Code, tốc độ baud nào cũng được.

| Lệnh | Tác dụng |
|---|---|
| `help` | danh sách lệnh |
| `test` | tự kiểm tra: thạch anh, VDDA, các trục ADC, switch, PB5/PB7, pin, nguồn, cấu hình |
| `mon [ms]` | in liên tục kênh, switch, pin, trạng thái nguồn. Nhấn Enter để dừng |
| `status`, `rc`, `adc`, `bat`, `power`, `ver` | xem nhanh từng phần |
| `cal start` → gạt hết cỡ mọi trục → để stick ở giữa → `cal center` → `save` | hiệu chỉnh joystick và biến trở |
| `cal show`, `cal reset`, `inv <1-6> on/off`, `deadband <us>` | xem và chỉnh hiệu chỉnh |
| `bat cal <mV>` / `bat cellcal <mV>` | chỉnh áp tổng / cell dưới theo số đo đồng hồ |
| `bat low <mV>` / `bat crit <mV>` / `autooff on/off` | ngưỡng pin yếu, pin cạn, và tự tắt máy |
| `pin hold/pien/shdn/led/bpled on/off/auto` | ép mức chân ra bằng tay. Chạy pin mà `pin hold off` thì board tự tắt |
| `test led` | lần lượt sáng D6 (đỏ, pin yếu) và PC13 (xanh trên Black Pill) |
| `test shdn` | PB6 lên mức cao 1 s. Đo ở J6 chân 11 |
| `test uart` | loopback USART1. **Không cắm Pi**, nối tắt J6 chân 8 với chân 10 |
| `uart bin/text/e77` | chế độ USART1 (mặc định `bin` cho Pi) |
| `power off` | tắt máy, giống giữ nút 6 s |
| `nopi on` | khi chưa lắp Pi: tắt máy sau 1 s, không phải chờ 30 s |
| `save` / `defaults` / `reset` / `dfu` | lưu cấu hình, về mặc định, khởi động lại, vào DFU |

Mọi thay đổi chỉ được ghi vào flash khi gõ `save`.

## Thứ tự test (chưa có CM5, chưa có E77)
1. **Chỉ có Black Pill, cấp điện bằng USB:**
   - `test` để tự kiểm tra.
   - `test led`.
   - `mon` rồi gạt joystick, biến trở, switch.
   - `cal start` … `cal center`, sau đó `save`.
2. **Thêm phần nguồn (F1, Q1, D1, Q2, AMS1117…), cấp nguồn bàn 7.4–8.4 V có giới hạn dòng:**
   - Gõ `nopi on`, `save`.
   - Giữ nút 3 s: board có điện và tự chốt, LED xanh trên Black Pill nháy 1 Hz.
   - Giữ 6 s rồi thả nút: board tắt trong khoảng 2 s.
   - Gõ `bat` rồi so với đồng hồ đo, chỉnh bằng `bat cal`.
3. **Thêm Q4, Q3, Mini560:**
   - Khi ở trạng thái ON, đo J6 chân 2/4 phải có 5 V.
   - `pin pien off` / `pin pien auto` để bật tắt thủ công.
4. **USART1:** nối tắt J6 chân 8 với chân 10, chạy `test uart`.
5. **Khi lắp Pi:** chạy `nopi off`, `save`.

## Giao thức với Pi (USART1 115200 8N1, chế độ `bin`)
Định dạng frame:
```
A5 5A type len payload crc8
```
crc8 là CRC-8/DVB-S2 (đa thức 0xD5), tính trên type, len và payload. Mọi số là little-endian.

STM32 gửi sang Pi:
- `0x01 RC` (50 Hz, chỉnh bằng `rate`): `u16 ch[8]` (µs), `u16 raw[6]`, `u8 sw`, `u8 seq`.
  - Thứ tự `ch`: JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2.
  - Bit của `sw`: 0 SW1, 1 SW2, 2 KEY, 3 nút nguồn.
- `0x02 STATUS` (5 Hz): `u16 pack, cell1, cell2, vdda (mV)`, `u8 bat_state`, `u8 pwr_state`, `u8 flags`, `u8 reset`, `u32 uptime_ms`, `u16 fw`, 2 byte dự phòng.
  - Bit của `flags`: 0 pi_running, 1 shdn_req, 2 pi_en, 3 hold, 4 usb, 5 hse_ok, 6 cal, 7 imbalance.
- `0x03 TEXT`: kết quả trả về của lệnh console.

Pi gửi sang STM32:
- `0x10 PING`: STM32 trả STATUS ngay.
- `0x11 CMD`: một dòng lệnh console, ví dụ `cal start`.

Công cụ đọc (chạy trên Pi hoặc PC):
```
python3 tools/rcb_monitor.py /dev/ttyAMA0 [--cmd "test"]
```

## Test RF thẳng sang E77 (không có Pi)
1. Gõ `uart e77`. Từ đây PA9 (J6 chân 10) phát CRSF RC_CHANNELS_PACKED ở 400 kbaud, 100 Hz.
2. Câu dây **J6 chân 10 → J6 chân 7**. Chân 7 nối tới E77_U1_RX = PB7, là chân JR pin5 của target mLRS `E77-MBLKit`.
3. Bên mLRS phải đặt `Tx Ch Source = crsf`.

Theo HAL của mLRS, đường JR pin5 là một dây, đảo mức. USART của F401 không đảo mức được, nên chân được điều khiển bằng TIM1 + DMA ghi thẳng vào GPIO. Mặc định là đảo mức (`crsf inv on`). Nếu E77 không nhận được thì thử `crsf inv off`. Chế độ này chỉ phát, không đọc telemetry về.

**Phần này mình chưa thử với E77 thật.** Xong test thì gõ `uart bin` để trả USART1 về cho Pi. Đừng `save` khi đang ở chế độ e77.

## LED
| LED | Ý nghĩa |
|---|---|
| D6 đỏ (PB14) | sáng 0.3 s khi khởi động; sáng liên tục = pin LOW; nháy 4 Hz = CRITICAL |
| PC13 xanh (trên Black Pill) | chớp ngắn mỗi 2 s = chờ bật; nháy 1 Hz = ON; nháy 5 Hz = đang tắt máy; sáng liên tục = đã tắt (còn điện USB) |

## Ghi chú phần cứng
- PC14/PC15 (SW2/SW1) nối chung với thạch anh 32 kHz trên Black Pill. Firmware không bật LSE nên hai chân vẫn đọc được như GPIO, nhưng đây là hai chân có dòng lái yếu.
- Khi chạy bằng USB và không có pin, VSYS = 0 nên pin hiện là `NONE(USB)`. Trạng thái này không kích hoạt tự tắt máy.
