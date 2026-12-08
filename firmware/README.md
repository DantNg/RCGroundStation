# Firmware RC CM5: sơ đồ chân

Thư mục này chứa firmware và tài liệu chân cho tay cầm RC (board RC_with_nano_board_cm5).

| Thư mục / file | Nội dung |
|---|---|
| `schematic/RC_CM5_v2.1_schematic.pdf` | Schematic **v2.1**: STM32F722RET6 hàn trực tiếp (LQFP64). Đây là board đang làm |
| `schematic/RC_CM5_v1.5_schematic.pdf` | Schematic v1.5: Black Pill STM32F401. Đây là board mà code `stm32_rc/` hiện tại chạy |
| `stm32_rc/` | Firmware STM32 (hiện viết cho F401 / v1.5, xem `stm32_rc/README.md`) |
| `power_ctrl.c/.h`, `test_power.c` | Logic chốt nguồn và bắt tay tắt máy với Pi, kèm unit test |
| `pi_flash/` | Script phía Pi: nạp STM32/E77 qua SWD (`flash.sh`), cấu hình Pi (`setup_pi.sh`), cầu CRSF cho v1.5 (`crsf_bridge.py`) |

Nguồn gốc của mọi bảng dưới đây là `v2_1/gen_spec_v21.py` (netlist của schematic đã được kiểm tra).

---

## 1. STM32F722RET6 (v2.1): toàn bộ chân đang dùng

Quy ước: **In** = vào, **Out** = ra, **AF** = chức năng ngoại vi, **An** = analog. "PU/PD" là điện trở kéo trong của MCU.

### Nguồn và điều khiển nguồn
| Chức năng | Chân | LQFP64 | Cấu hình | Logic | Nối tới |
|---|---|---|---|---|---|
| PWR_HOLD: tự giữ nguồn | PB10 | 28 | Out push-pull | **1 = giữ máy bật**. 0 thì board tắt (nếu đang chạy pin) | R34 1k → Q2 → Q1 (VSYS) |
| PI_EN: bật +5V cho Pi + E77 | PB12 | 33 | Out push-pull | **1 = bật** Mini560 (+5V) | R33 1k → Q4 → Q3 |
| PWR_BTN: nút nguồn | PB5 | 57 | In, **PU** | **0 = đang nhấn** | D1 (BAT54C) ← SW1 |
| PI_SHDN_REQ: yêu cầu Pi tắt | PB3 | 55 | Out push-pull | **1 = xin Pi tắt máy** | R17 1k → Pi GPIO17 (gpio-shutdown) |
| PI_RUNNING: Pi đang chạy | PB4 | 56 | In, **PD** | **1 = Pi đang chạy**, 0 = Pi đã halt | R18 1k ← Pi GPIO27 (gpio-poweroff) |

PB3/PB4 mặc định là chân JTAG (JTDO/NJTRST) sau reset. Phải cấu hình chúng thành GPIO; SWD (PA13/PA14) vẫn giữ nguyên.

Nút nguồn: bấm giữ 3 s để bật (phần cứng giữ Q1 dẫn khi đang nhấn), giữ 6 s để tắt. Logic nằm trong `power_ctrl.c`.
Pi GPIO22 (PI_KEEP) có thể giữ cả 2 khóa nguồn bằng phần cứng (qua D10/D11) trong lúc Pi đang nạp STM32.

### Đo analog (ADC1, cả 10 kênh đều có tụ lọc 100n)
| Chức năng | Chân | LQFP64 | Kênh ADC | Quy đổi | Nối tới |
|---|---|---|---|---|---|
| PI_ISENSE: dòng của Pi | PA0 | 14 | ADC1_IN0 | **I [A] = V / 0.5** (INA180A2 × shunt 10 mΩ), tối đa ≈ 6.5 A | U6 → R39 1k / C30 |
| VBAT_SENSE: áp cả pack 2S | PA1 | 15 | ADC1_IN1 | **Vpack = V × 133/33 = V × 4.03** (R8 100k / R9 33k) | VSYS |
| VCELL_SENSE: áp cell dưới | PB1 | 26 | ADC1_IN9 | **Vcell = V × 2** (R25 100k / R26 100k) | VCELL_MID |
| JL_H: joystick trái, ngang | PA3 | 17 | ADC1_IN3 | 0–3.3 V | J10 chân 3 |
| JL_V: joystick trái, dọc | PA4 | 20 | ADC1_IN4 | 0–3.3 V | J10 chân 5 |
| JR_H: joystick phải, ngang | PA5 | 21 | ADC1_IN5 | 0–3.3 V | J11 chân 3 |
| JR_V: joystick phải, dọc | PA6 | 22 | ADC1_IN6 | 0–3.3 V | J11 chân 5 |
| AUX_1: biến trở 1 | PA7 | 23 | ADC1_IN7 | 0–3.3 V | J31 chân 2 |
| AUX_2: biến trở 2 | PB0 | 25 | ADC1_IN8 | 0–3.3 V | J32 chân 2 |
| VREFINT | (trong chip) | – | ADC1_IN17 | Dùng để hiệu chỉnh VDDA | – |

VDDA nối thẳng +3V3 (C33 1u + C34 100n). Nên lấy trung bình 8–16 mẫu cho mỗi kênh.

### Giao tiếp
| Chức năng | Chân | LQFP64 | Ngoại vi | Thông số | Nối tới |
|---|---|---|---|---|---|
| STM_TX → Pi | PB6 | 58 | **USART1_TX** (AF7) | 115200 8N1, khung nhị phân A5 5A | R12 1k → Pi chân 10 (GPIO15 RXD0, `/dev/ttyAMA0`) |
| STM_RX ← Pi | PB7 | 59 | **USART1_RX** (AF7), PU | | R11 1k ← Pi chân 8 (GPIO14 TXD0) |
| CRSF → E77 | PA2 | 16 | **USART2_TX** (AF7) | **400000 8N1**, gói RC_CHANNELS_PACKED | U7 74LVC1G86 (XOR) → R13 1k → E77 PB7 (mLRS JR pin 5) |
| CRSF_INV: cực tính CRSF | PB8 | 61 | Out push-pull | **1 = đảo** (mặc định nhờ R45 10k kéo lên, đúng chuẩn mLRS gốc), 0 = không đảo | U7 chân 2 |
| E77 TX → STM32 | PA15 | 50 | In (GPIO) | Telemetry từ E77. Không có USART RX ở chân này | R14 1k ← E77 PB6 |
| USB D− | PA11 | 44 | OTG_FS_DM (AF10) | USB FS: DFU + CDC log. **Tùy chọn**, cần Y1 | J12 USB-C, qua U10 USBLC6 |
| USB D+ | PA12 | 45 | OTG_FS_DP (AF10) | | J12 USB-C |

USART2_RX duy nhất ở PA3 lại đang dùng cho joystick. Muốn nhận telemetry E77 thì đọc PA15 bằng GPIO/timer. Một cách khác: USART2 trên F7 có thể đảo RX (RXINV), nhưng cách này phải đổi phần cứng.

### Nút, công tắc, LED
| Chức năng | Chân | LQFP64 | Cấu hình | Logic | Nối tới |
|---|---|---|---|---|---|
| SW_1: công tắc 1 | PC15 | 4 | In, **PU** | 0 = đóng | J21 chân 1 |
| SW_2: công tắc 2 | PC14 | 3 | In, **PU** | 0 = đóng | J22 chân 1 |
| LED_STAT: LED xanh dương D13 | PC13 | 2 | Out (dòng nhỏ) | **0 = sáng** | R40 1k từ +3V3 |
| LED_LOW: LED đỏ D6 (pin yếu) | PB14 | 35 | Out push-pull | **1 = sáng** | R30 1k → D6 |

PC13/PC14/PC15 chỉ chịu dòng nhỏ (≤ 3 mA, ≤ 2 MHz). D13 chỉ cần khoảng 0.5 mA nên vẫn ổn.

### Clock, reset, nạp
| Chức năng | Chân | LQFP64 | Ghi chú |
|---|---|---|---|
| HSE_IN / HSE_OUT | PH0 / PH1 | 5 / 6 | Thạch anh Y1 8 MHz, CL 12 pF, C40/C41 18 pF. **Tùy chọn** |
| NRST | NRST | 7 | C32 100n, nút **STM RST** (SW4), J9 chân 4 |
| BOOT0 | BOOT0 | 60 | R42 10k kéo xuống, nút **STM BOOT** (SW3) kéo lên 3V3 |
| SWDIO | PA13 | 46 | J9 chân 2, và R21 1k ← Pi GPIO25 (chân 22) |
| SWCLK | PA14 | 49 | J9 chân 3, và R20 1k ← Pi GPIO24 (chân 18) |

**Clock:** khởi động HSE có timeout. Nếu không có Y1 (HSE không lên), chuyển sang HSI 16 MHz. Cả hai trường hợp đều qua PLL lên 216 MHz.
USB cần 48 MHz chính xác nên **chỉ bật USB khi HSE chạy**.

### Chân nguồn
- VDD: chân 19, 32, 48, 64. Mỗi chân có 1 tụ 100n (C36/C37/C38/C46).
- VBAT: chân 1, nối +3V3.
- VSS: chân 18, 31, 47, 63. VSSA: chân 12.
- VCAP_1: chân 30, tụ C35 4u7 X7R.

### Chân còn trống (để mở rộng)
PA8, PA9, PA10, PB2, PB9, PB11, PB13, PB15, PC0–PC12 (trừ PC13–15), PD2.
Lưu ý: chân trống đang để hở, firmware nên cấu hình chúng thành analog (hoặc input có kéo) để giảm dòng và nhiễu.

---

## 2. Header Pi 40 chân (J6, CM5 Nano A): các chân có dùng

Tất cả tín hiệu đều qua điện trở nối tiếp 1k, để không cấp ngược điện vào CM5 khi CM5 đang tắt.

| Pi chân | GPIO | Hướng | Nối tới | Dùng cho |
|---|---|---|---|---|
| 8 | GPIO14 TXD0 | Pi → STM | R11 → PB7 | UART0 `/dev/ttyAMA0` |
| 10 | GPIO15 RXD0 | STM → Pi | R12 ← PB6 | UART0 |
| 11 | GPIO17 | STM → Pi | R17 ← PB3 | `dtoverlay=gpio-shutdown,gpio_pin=17,active_low=0,gpio_pull=down` |
| 13 | GPIO27 | Pi → STM | R18 → PB4 | `gpio-poweroff,gpiopin=27,active_low=1`, cao khi Pi đang chạy |
| 15 | GPIO22 | Pi → board | PI_KEEP → D10/D11 | Giữ khóa nguồn khi nạp (R38 100k kéo xuống) |
| 18 | GPIO24 | Pi → STM | R20 → PA14 | SWCLK STM32 (openocd linuxgpiod) |
| 22 | GPIO25 | Pi ↔ STM | R21 ↔ PA13 | SWDIO STM32 |
| 21 | GPIO9 RXD3 | E77 → Pi | R16 ← E77 PA2 (LPUART1 TX) | UART3 |
| 24 | GPIO8 TXD3 | Pi → E77 | R15 → E77 PA3 (LPUART1 RX) | UART3 |
| 37 | GPIO26 | Pi → E77 | R22 → E77 SWCLK | Nạp mLRS |
| 31 | GPIO6 | Pi ↔ E77 | R23 ↔ E77 SWDIO | Nạp mLRS |
| 33 | GPIO13 | Pi → E77 | R24 → E77 NRST | Nạp mLRS (connect under reset) |
| 2, 4 | 5V | | +5V_PI (qua shunt RS1) | Cấp nguồn cho Pi, hoặc Pi cấp ngược cho board |
| 17 | 3V3 | | +3V3_PI → LED D5 | Báo CM5 đã có 3V3 |
| 6, 9, 14, 20, 25, 30, 34, 39 | GND | | GND | |

Pi **không** nối với NRST của STM32. Khi nạp qua SWD từ Pi, dùng reset mềm (`reset_config none`).

---

## 3. Đầu nối ngoài

| Đầu nối | Loại | Chân |
|---|---|---|
| J10 joystick trái | PicoBlade 6p | 1 GND, 2 3V3, 3 JL_H, 4 3V3, 5 JL_V, 6 GND |
| J11 joystick phải | PicoBlade 6p | 1 GND, 2 3V3, 3 JR_H, 4 3V3, 5 JR_V, 6 GND |
| J21 / J22 công tắc 1 / 2 | PicoBlade 2p | 1 SW_x, 2 GND |
| J31 / J32 biến trở 1 / 2 | PicoBlade 3p | 1 GND, 2 AUX_x, 3 3V3 |
| J9 SWD STM32 (ST-Link) | Header 1x5 2.54 | 1 3V3, 2 SWDIO, 3 SWCLK, 4 NRST, 5 GND |
| J8 SWD E77 | Header 1x5 2.54 | 1 3V3, 2 SWDIO, 3 SWCLK, 4 NRST, 5 GND |
| J12 USB-C STM32 (tùy chọn) | HRO TYPE-C-31-M-12 | D+/D− → PA12/PA11, CC1/CC2 5k1 xuống GND, VBUS → D14 → LDO |
| J5 nguồn màn hình | JST XH 2p | 1 +5V (thẳng từ Mini560), 2 GND |

E77 (U4 E77-915M30S, hoặc U8 E77-900M22S, chỉ hàn 1 trong 2) chạy mLRS:

| Chân E77 | Chức năng | Nối tới |
|---|---|---|
| PB7 (USART1 RX) | Nhận CRSF | ← STM32 PA2 qua XOR + R13 |
| PB6 (USART1 TX) | Phát telemetry | → R14 → STM32 PA15 |
| PA2 / PA3 (LPUART1) | Nối với Pi | ↔ Pi UART3 |
| LED_G / LED_R | Báo trạng thái | D7 / D8 |

---

## 4. Port firmware từ v1.5 (F401) sang v2.1 (F722)

Code trong `stm32_rc/` hiện viết cho **v1.5 Black Pill F401**. Các chân sau khác nhau, phải sửa `inc/board.h`, `uart_pi.c` và `crsf_e77.c`:

| Chức năng | v1.5 (board.h hiện tại) | **v2.1** |
|---|---|---|
| UART Pi (USART1) | PA9 TX / PA10 RX | **PB6 TX / PB7 RX** (vẫn AF7) |
| PI_SHDN_REQ / PI_RUNNING | PB6 / PB7 | **PB3 / PB4** (tắt JTAG, giữ SWD) |
| PI_EN | PB1 | **PB12** |
| VCELL_SENSE | PA2 (ADC ch2) | **PB1 (ADC ch9)** |
| Dòng Pi | – | **PA0 (ADC ch0)**, thêm kênh mới |
| CRSF → E77 | PA9 (GPIO + timer, chế độ test) | **PA2 USART2_TX** 400000, cực tính bằng PB8 |
| Nhận từ E77 | – (Pi GPIO5) | **PA15** |
| Nút KEY | PA0 (trên Black Pill) | **Không còn**, PA0 giờ là ADC dòng Pi |
| LED trạng thái | PC13 (LED trên Black Pill) | PC13, LED D13 trên board, vẫn 0 = sáng |
| USB | PA11/PA12 trên Black Pill | PA11/PA12, J12 **tùy chọn** |
| **Giữ nguyên** | PA1 VBAT, PA3–PA7 + PB0 các trục, PC14/PC15 công tắc, PB5 PWR_BTN, PB10 PWR_HOLD, PB14 LED_LOW, SWD PA13/PA14 | |

Những gì phải port sang F7:
- **Startup / linker:** `startup_stm32f722xx.s`, flash 512 KB, RAM 256 KB.
- **Cấu hình:** Black Pill F401 lưu cấu hình ở sector 1 (16 KB). F722 có sector 0–3 = 16 KB, nên vẫn dùng được sector 1 (0x08004000).
- **Clock:** HSE 8 MHz có timeout, rơi về HSI 16 MHz nếu không có thạch anh. PLL lên 216 MHz, PLLQ = 48 MHz cho USB. Flash 7 wait state, bật over-drive.
- **Thanh ghi:** HAL/CMSIS lấy từ STM32CubeF7. USART F7 dùng `ISR/RDR/TDR` thay cho `SR/DR`. ADC F7 tương tự F4.
- **Phía Pi:**
  - `pi_flash/flash.sh`: đổi target sang `stm32f7x.cfg`.
  - `crsf_bridge.py` và `rc-crsf-bridge.service` không dùng nữa, vì CRSF giờ do STM32 phát ra.
  - `setup_pi.sh`: GPIO17/27 vẫn như cũ.
