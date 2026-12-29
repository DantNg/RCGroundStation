# SercureTele E77 – bản AES256 có sửa lỗi treo (2026-12-22)

Sửa lỗi: một số TX chạy bản AES 31 Hz bị treo sau khi RX đã kết nối với drone. Khi treo, đèn xanh sáng đứng và không nháy nữa, phải rút nguồn mới chạy lại.

## Thay đổi so với bản AES trước
- Vòng chờ AES phần cứng có timeout. Nếu khối AES bị lỗi, nó tự khởi động lại và chỉ bỏ 1 frame, không treo cả firmware.
- Bật watchdog phần cứng (IWDG, 1 s) cho cả TX và RX. Nếu firmware bị treo vì bất kỳ lý do gì, E77 tự reset và kết nối lại sau khoảng 1–2 s.
- Giao thức RF, mã hóa và Bind Phrase không đổi.

## Cách dùng
- TX và RX phải dùng **cùng tần số khung** (cùng 31 Hz hoặc cùng 19 Hz), cùng là bản AES và cùng Bind Phrase.
- Nên nạp cả TX lẫn RX bản mới. Khi nạp, xóa toàn bộ chip (full chip erase) để không còn setting cũ trong flash.
- Bản M30S khởi động ở 20 dBm.

| Thư mục | File |
|---|---|
| E77-900M22S | tx/rx 31Hz-standard, tx/rx 19Hz-maxrange |
| E77-915M30S | tx/rx 31Hz-standard, tx/rx 19Hz-maxrange |

## Lưu ý khi test
- Nếu bản 31 Hz vẫn thỉnh thoảng mất link khoảng 1–2 s rồi tự kết nối lại, nghĩa là watchdog đã cứu một lần treo. Hãy báo lại để tìm nguyên nhân gốc.
- Lệnh vào system bootloader (`systemboot`) chưa được test lại với watchdog đang chạy.
