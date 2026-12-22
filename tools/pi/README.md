# Tự cập nhật LiteGCS trên Raspberry Pi OS

Khi Pi có mạng, nó tự tải bản mới nhất của nhánh đang dùng và build sẵn. App **không bao giờ tự khởi động lại**; bạn quyết định lúc nào chuyển sang bản mới.

## Cài một lần trên mỗi Pi

```bash
cd ~/Desktop/RCGroundStation
git pull
(cd cpp && cmake --build build -j4)
./tools/pi/install-autoupdate.sh
```

Script cài đặt đổi autostart (`~/.config/autostart/litegcs.desktop`) sang `litegcs-session.sh`. Lần khởi động sau sẽ chạy theo cơ chế mới.

## Cách hoạt động

1. `litegcs-session.sh` chạy LiteGCS, đồng thời chạy `litegcs-update.sh` ở nền: 20 giây sau khi khởi động, rồi cứ 30 phút một lần.
2. `litegcs-update.sh` làm các bước:
   - `git fetch` nhánh hiện tại.
   - Chỉ cập nhật kiểu **fast-forward**, nên không đè lên file đã sửa tay trên Pi.
   - Build lại với `nice` và 3 luồng, để app đang chạy vẫn mượt.
   - Ghi trạng thái vào `~/.lite_gcs/update.json` và log vào `~/.lite_gcs/update.log`.
3. Build xong, thanh trạng thái hiện **⬆ BẢN MỚI**. Chạm vào đó, hoặc vào ⚙ → CẤU HÌNH → PHẦN MỀM, rồi bấm **⬆ CẬP NHẬT**. Pi khởi động lại (khoảng 30–60 giây) và tự mở bản mới. Nút này bị khoá khi drone đang ARM.
4. Nếu build lỗi, mã nguồn được đưa về commit cũ và app cũ vẫn chạy. Dòng PHẦN MỀM báo lỗi; chi tiết xem trong `update.log`.

Nút **KIỂM TRA** trong dòng PHẦN MỀM chạy kiểm tra ngay, không phải chờ 30 phút.

| Trạng thái | Nghĩa |
|---|---|
| `checking` | đang kiểm tra |
| `building` | đang build |
| `ready` | bản mới đã build xong, chờ khởi động lại |
| `uptodate` | đang chạy bản mới nhất |
| `offline` | không có mạng hoặc không tới được máy chủ git (kho git hỏng do mất điện thì script tự sửa: xoá object rỗng, tải lại, cần thì clone mới) |
| `failed` | cần xử lý tay (nhánh lệch, file sửa tay bị trùng, build lỗi) |

Image Buildroot (thư mục `buildroot/`) không dùng cơ chế này, vì image đó không có git và trình biên dịch.

# Chế độ kiosk: animation drone rồi vào thẳng app

```bash
./tools/pi/install-kiosk.sh          # cần sudo; khởi động lại Pi để áp dụng
./tools/pi/install-kiosk.sh --undo   # trả lại desktop Pi
```

Sau khi cài:

- Lúc boot hiện ảnh drone (`tools/pi/boot-splash.png`, Plymouth theme `pix`) thay cho chữ log kernel.
- Desktop (`pcmanfm-pi`) và taskbar (`wf-panel-pi`) của Pi không chạy nữa: hai dòng đó bị tắt trong `/etc/xdg/labwc/autostart`. Pi chạy `labwc -m`, nên file autostart riêng của người dùng không thay được file hệ thống.
- App mở bằng animation drone khoảng 4 giây (chạm để bỏ qua), rồi vào thẳng giao diện.
- Bấm ⏻ THOÁT trong app thì desktop Pi hiện lại để bảo trì.

Các file bị sửa đều có bản sao `*.bak-kiosk`, nên `--undo` trả lại đúng như cũ.

# Nạp firmware E77 / STM32 qua SWD (tab ⚙ → NẠP FW)

Bo tay điều khiển v2.1 nối SWD của hai chip vào GPIO của Pi. App gọi `openocd` (driver `linuxgpiod`) để nạp:

| Chip | SWCLK | SWDIO | NRST | Target openocd |
|---|---|---|---|---|
| E77 (mLRS, STM32WLE5) | GPIO26 | GPIO6 | GPIO13 | `stm32wlx` |
| STM32 tay cầm | GPIO24 | GPIO25 | không nối | `stm32f7x` (F722) hoặc `stm32f4x`, chọn F7/F4 trong app |

Cài một lần trên mỗi Pi:

```bash
sudo apt install openocd      # cần bản ≥ 0.12 (Raspberry Pi OS trixie đã đủ)
```

Chép file `.hex` / `.elf` / `.bin` vào hai thư mục (app tự tạo nếu chưa có):

- `~/firmware/e77`: firmware mLRS cho E77. Tay điều khiển dùng bản **TX**; app cảnh báo khi tên file có `rx`.
- `~/firmware/stm32`: firmware MCU tay cầm.

File `.bin` được ghi từ `0x08000000`. File `.hex` / `.elf` tự mang địa chỉ. Nút NẠP bị khoá khi drone đang ARM.
