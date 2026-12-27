# Hướng dẫn test Driver + UI (Smart AI Relay v2 - RA6M5)

Tài liệu này hướng dẫn **từng bước test từng driver demo, UI và app sản phẩm**, kèm cách đọc log/kết quả để biết PASS/FAIL.
Thông tin đối chiếu từ mã nguồn hiện tại: `r_demo_*.c`, `r_app_btn.c`, `r_app_runtime.c`, `r_app_config.h`, `docs/DEMO_DRIVERS.md`.

---

## 0. Chuẩn bị chung

### 0.1. Phần cứng / công cụ

| Thành phần | Dùng để |
|---|---|
| Board Smart AI Relay v2 + nguồn | Chạy firmware |
| J-Link (SWD) + **J-Link RTT Viewer** (hoặc Ozone) | **Bắt buộc** để đọc log `APP_PRINT` / `[BUTTON]`, `[RELAY]`, ... |
| Cáp USB data | Test USB CDC (`APP_DEMO_USB`, hoặc cổng USB của APP) |
| USB-RS485 adapter (A/B) | Test RS485 (không dùng USB-TTL cắm thẳng) |
| Terminal (Tera Term / PuTTY / YAT) hoặc Python pyserial | Gửi/nhận dữ liệu RS485, USB, TCP |
| Tải giả / đồng hồ vạn năng / đèn | Kiểm tra relay, IOPIN, nguồn |
| Điện thoại / PC có Wi-Fi | Test CJM410 SoftAP + TCP |

### 0.2. Đọc log RTT thế nào

- Mọi demo in log qua **SEGGER RTT channel 0** bằng `APP_PRINT()`.
- Mở **J-Link RTT Viewer**:
  - Device: `R7FA6M5BH`
  - Interface: `SWD`, speed `4000 kHz`
  - RTT control block: auto-detect (hoặc địa chỉ `_SEGGER_RTT` trong `e2studio/Debug/spi_ek_ra6m5_ep.map`)
  - Channel: `0`
- **Log RTT không đi ra cổng USB/RS485.** Cổng COM chỉ nhận dữ liệu do demo chủ động gửi (PING/PONG, ECHO, frame GENIE...).
- Sau mỗi lần flash/reset: đóng rồi mở lại COM (USB CDC sẽ reset) và reconnect RTT Viewer.

### 0.3. Chọn demo, build, flash

Mỗi firmware chỉ chạy **một** `APP_DEMO_SELECT` trong `e2studio/src/applications/inc/r_app_config.h`. Các demo khác vẫn compile nhưng không được gọi.

```powershell
cd D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio
.\scripts\demo.ps1 list
.\scripts\demo.ps1 <demo>            # đổi APP_DEMO_SELECT + build
.\scripts\demo.ps1 <demo> -Flash     # build + flash J-Link + reset
.\scripts\demo.ps1 <demo> -Clean     # clean rồi build
```

Lưu ý:
- `demo.ps1` có các tên: `button`, `relay`, `iopin`, `display`, `rtc`, `rs485`, `camera`, `wifi`, `usb`, `ui`, `lcdtest`.
- **Không có tên `app`** trong script. Muốn quay lại firmware sản phẩm:
  - sửa trong `e2studio/src/applications/inc/r_app_config.h`:
    `#define APP_DEMO_SELECT      APP_DEMO_APP`
  - rồi `cd e2studio\Debug; make -j8 all` (hoặc `.\scripts\demo.ps1 lcdtest -NoBuild` sau đó sửa lại macro rồi `make`).
- Điều kiện build chuẩn của repo: `APP_DEMO_APP` và `APP_DEMO_LCDTEST` phải build `EXIT=0`, **0 warning**.

### 0.4. Nguyên tắc đọc kết quả

Một test chỉ được coi là **PASS** khi có **cả hai**:
1. **Log RTT** đúng như mô tả (prefix `[BUTTON]`, `[RELAY]`, `[DISPLAY]`, `[RTC]`, `[RS485]`, `[CAM]`, `[WIFI]`, `[USB]`, `[UI]`, `[LCDTEST]`, `[APP]`, `[D1]`, `[D2]`...).
2. **Biểu hiện thực tế**: relay click/continuity, đèn/LCD hiển thị, nút phản hồi, PC nhận PONG, RTC chạy đúng giờ, Wi-Fi kết nối được...

Nếu log báo lỗi hoặc treo ở dòng `... failed / halted / Init failed` thì test FAIL tại bước đó; xem bảng gợi ý xử lý ở từng mục.

---

## 1. Bảng tra nhanh chọn demo

| Demo | Selector | Log prefix | Dùng cổng giao tiếp? |
|---|---|---|---|
| Button | `APP_DEMO_BUTTON` | `[BUTTON]`, `[STATE]` | Không (chỉ RTT) |
| Relay | `APP_DEMO_RELAY` | `[RELAY]` | Không |
| IOPIN | `APP_DEMO_IOPIN` | `[IOPIN]` | Không |
| Display + touch | `APP_DEMO_DISPLAY` | `[DISPLAY]` | Không (LCD + RTT) |
| RTC DS1307 | `APP_DEMO_RTC` | `[RTC]` | Không |
| RS485 | `APP_DEMO_RS485` | `[RS485]` | Có (COM USB-RS485, 115200 8N1) |
| HuskyLens | `APP_DEMO_CAMERA` | `[CAM]` | Không (camera qua SCI7, log RTT) |
| Wi-Fi CJM410 | `APP_DEMO_WIFI` | `[WIFI]` | Có (Wi-Fi SoftAP + TCP 192.168.4.1:5000) |
| USB CDC | `APP_DEMO_USB` | `[USB]` | Có (COM USB CDC, 115200 8N1) |
| UI LVGL + EEZ | `APP_DEMO_UI` | `[UI]` | Không |
| LCD controller probe | `APP_DEMO_LCDTEST` | `[LCDTEST]` | Không |
| Full app | `APP_DEMO_APP` | `[APP]`, `[D1]`, `[D2]`... | Có (RS485 + USB GENIE 19200 8N1) |

---

## 2. Test từng driver

### 2.1. Button - 7 nút nhấn (`button`)

**Chọn:** `.\scripts\demo.ps1 button -Flash` (hoặc `APP_DEMO_BUTTON`)

**Thao tác:** nhấn/nhả lần lượt S1..S7; nhấn giữ một nút > 1 s; giữ S1/S2 lâu.

**Log RTT mong đợi:**
- Header: `[BUTTON] 7 buttons, active-LOW polling + 20 ms debounce...`
- Khi nhấn/nhả: `[BUTTON] S1 - UP   : ON` / `: OFF`, `: CLICKED`
- Giữ > 1 s: `: LONG_PRESSED`
- Giữ tiếp S1/S2: `: REPEAT` (mỗi 70 ms sau 200 ms)
- Sau mỗi cạnh nhấn/nhả: `[STATE] S1=ON S2=OFF S3=OFF S4=OFF S5=OFF S6=OFF S7=OFF`

**PASS:** mỗi nút đúng tên (S1=UP, S2=DOWN, S3=LEFT, S4=RIGHT, S5=OK, S6=BACK, S7=FRONT/HOME), log ON/OFF khớp thao tác, không bị dội (bounce) liên tục.

**FAIL thường gặp:** không có log khi nhấn -> kiểm tra pull-up/nút hoặc `R_BTN_SVC_Init failed`; log nhảy loạn -> lỗi tiếp xúc/nhiễu.

---

### 2.2. Relay - 8 kênh Y1..Y8 (`relay`)

**Chọn:** `.\scripts\demo.ps1 relay -Flash`

**Thao tác:** cấp nguồn coil/24 V nếu có; nghe tiếng relay hoặc đo continuity `OUT_RELAY_n` - `COM_OUT`. Có thể không tải vẫn test được logic + tiếng click.

**Chu kỳ demo:**
1. Y1 -> Y8: từng kênh ON 400 ms rồi OFF 150 ms.
2. ALL ON 1 s.
3. ALL OFF 1 s.
4. Y1 pulse 300 ms.

**Log RTT mong đợi:**
- `[RELAY] 8 outputs, active-HIGH (ULN2803). Loop: Y1..Y8 ON/OFF, ALL ON, ALL OFF, Y1 pulse 300 ms.`
- `[RELAY] loop 1  Y1 ON   active=0x1 pulsing=0x0`
- `[RELAY] loop 1  Y1 OFF  active=0x0`
- ...
- `[RELAY] loop 1  Y8 ON   active=0x80 ...`
- `[RELAY] loop 1  ALL ON  active=0xFF`
- `[RELAY] loop 1  ALL OFF active=0x0`
- `[RELAY] loop 1  Y1 PULSE active=0x1 pulsing=0x1`
- `[RELAY] loop 1  Y1 after pulse active=0x0 pulsing=0x0`

**PASS:** đúng thứ tự Y1..Y8, mask `active` tương ứng `0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80`; ALL ON = `0xFF`; ALL OFF = `0x0`; pulse Y1 bật đúng 300 ms rồi tắt. Relay thật click/continuity khớp log.

**Lưu ý:** logic giả định relay **active-HIGH**; nếu relay kích ngược hoặc không click, kiểm tra mạch ULN2803/nguồn coil trước khi kết luận firmware lỗi.

---

### 2.3. IOPIN - 12 đầu vào opto (`iopin`)

**Chọn:** `.\scripts\demo.ps1 iopin -Flash`

**Trạng thái mặc định:** demo **dừng và báo bị chặn** vì FSP chưa cấu hình `X1_Pin..X12_Pin` (OPEN-001).

**Log RTT mong đợi (khi chưa cấu hình):**
- `[IOPIN] BLOCKED by OPEN-001: X1_Pin..X12_Pin are not defined in the FSP pin configuration.`
- `[IOPIN] Commissioning: assign X1..X12 as GPIO inputs in FSP Pins tab, regenerate, then rebuild this demo.`
- Các dòng sau đó im lặng (đã halt).

**Muốn test thật:**
1. Trong FSP Configurator gán chân X1..X12 thành GPIO input, Generate/regenerate code.
2. Build/flash lại `iopin`.
3. Nối Xn về COM (active-LOW: kéo về COM = active).
4. Log:
   - `[IOPIN] X1_Pin..X12_Pin found in the FSP pin configuration.`
   - `[IOPIN] initial active=0x...`
   - Khi có cạnh: `[IOPIN] changed=0x.. rising=0x.. falling=0x.. active=0x..`
   - Mỗi 1 s: `[IOPIN] pulse_count: X1=.. X2=.. ... X12=..`

**PASS:** đúng kênh khi kéo Xn về COM; `rising` khi chạm, `falling` khi nhả, `active` giữ trạng thái; `pulse_count` tăng đúng kênh.

**Bench-only:** đặt `R_DEMO_IOPIN_FORCE_FALLBACK = 1` trong `r_app_config.h` nếu muốn đọc chân fallback, nhưng **xung đột IIC1 (P511/P512), OSPI0 (P102..P105), LED1 (P006)** - không dùng khi test RTC/OSPI.

**Trong `APP_DEMO_APP`:** nếu IOPIN init fail, log `[APP] R_IOPIN_SVC_Init failed: ... (input rules inactive)` và app vẫn chạy; UI có thể không thấy input.

---

### 2.4. Display + Touch (`display`)

**Chọn:** `.\scripts\demo.ps1 display -Flash`

**Phần cứng:** LCD (mặc định preset 2.8" ILI9341 320x240; driver hỗ trợ thêm ILI9488/ST7796/ST7789...) + XPT2046 touch.

**Quan sát màn hình:**
- Tiêu đề `RA6M5 DISPLAY DEMO`
- 3 ô màu RGB (đỏ, xanh lá, xanh dương)
- Hình tròn/vuông (trên 2.8": circle vàng, hollow circle magenta, rect cyan/green)
- Nút `TOUCH ME` (màu đổi khi bấm)
- Dòng chú thích phía dưới.

**Log RTT mong đợi:**
- `[DISPLAY] LCD ID4 (0xD3) = xx xx xx xx`
- `[DISPLAY] Init OK (320x240). Auto-detected controller: ILI9341 320x240 RGB565 (2 bytes/px)`
- `[DISPLAY] Expect title, RGB swatches, circles/rects and a TOUCH ME button on the full frame.`
- Khi chạm: `[DISPLAY] PRESSED x=.. y=.. valid=1`
- Chạm trong nút: `[DISPLAY] Button hit #1` (đổi màu + đổi chữ thành `HIT 1`)
- Khi nhấc tay: `[DISPLAY] RELEASED x=.. y=.. (releases=1)`
- Chạm ngoài nút: `[DISPLAY] Touch outside button`

**PASS:** hình rõ, màu đúng (không đảo đỏ/xanh), không rác/flicker; toạ độ touch hợp lý; chạm nút tăng `Button hit #`.

**Lưu ý:**
- `R_DISPLAY_SVC_Init` **không kiểm tra ảnh hiển thị** - panel mất kết nối vẫn có thể trả OK; phải nhìn màn hình thực tế.
- Touch dùng hiệu chuẩn legacy OPEN-009; nếu lệch, đo 4 góc và cập nhật `R_TOUCH_*` hoặc test hiệu chuẩn trong app.

---

### 2.5. RTC DS1307 (`rtc`)

**Chọn:** `.\scripts\demo.ps1 rtc -Flash`

**Phần cứng:** DS1307 trên **IIC1**, SDA=P511, SCL=P512, địa chỉ 0x68, nguồn 3.3 V + pin CR2032 (lưu ý kế hoạch HW: board cũ cấp 3.3 V trong khi DS1307 cần 4.5-5.5 V -> cần kiểm tra/rework nguồn RTC trước khi test).

**Log RTT mong đợi:**
- `[RTC] Initializing DS1307 on IIC1 (SDA=P511, SCL=P512, address 0x68)...`
- `[RTC] Init OK: time_valid=1 power_lost=0` (hoặc `time_valid=0 power_lost=1` nếu mất pin/dừng đồng hồ)
- Nếu cần đặt lại: `[RTC] Clock was halted / power-lost -> wrote default time, status=OK` + `[RTC] Read-back time: 2026-01-01T00:00:00...`
- `[RTC] NVRAM boot counter = N (write OK)`
- Mỗi giây: `[RTC] 2026-01-01T00:00:01...  unix=...  dow=...`

**PASS:** `Init OK`; mỗi giây có dòng mới, giây tăng liên tục, `unix` tăng 1 mỗi giây; reset board -> boot counter trong NVRAM tăng lên 1 (khi còn pin); rút nguồn chính, cấp lại -> giờ vẫn đúng nếu CR2032 tốt.

**FAIL:** `R_RTC_SVC_Init failed` -> kiểm tra nguồn/pull-up/dây SDA-SCL/địa chỉ; nếu đọc được nhưng giờ đứng yên -> kiểm tra pin/oscillator.

---

### 2.6. RS485 (`rs485`)

**Chọn:** `.\scripts\demo.ps1 rs485 -Flash`

**Đấu dây:** USB-RS485 adapter:
- A -> A
- B -> B
- GND -> GND
- Board: SCI3, RXD3=P309, TXD3=P310, DE/RE=P311 (tự động).

**Cài terminal PC:** baud **115200, 8N1**, không flow control.

**Log RTT mong đợi:**
- `[RS485] Init SCI3: RXD3=P309, TXD3=P310, DE/RE=P311, 115200 8N1.`
- `[RS485] Wire A-A, B-B, GND-GND to a USB-RS485 adapter (115200 8N1).`
- Mỗi 3 s: `[RS485] TX 19 bytes: PING RA6M5 RS485`
- Trên terminal PC mỗi 3 s nhận `PING RA6M5 RS485`.
- Khi PC gửi `PING` (không cần CR/LF, hoặc `PING\r\n`):
  - `[RS485] RX len=4 crc_valid=... truncated=0 data=50 49 4E 47`
  - `[RS485] TX 18 bytes: PONG RA6M5 RS485`
  - Terminal PC nhận `PONG RA6M5 RS485`.

**PASS:** PC nhận heartbeat đúng 3 s/lần; gửi `PING` nhận `PONG` trong vòng dưới ~1 s; log RX/TX tương ứng.

**Lưu ý:**
- Chuỗi text `PING` không có CRC Modbus nên `crc_valid` có thể = 0; demo vẫn trả lời vì điều kiện chỉ là frame bắt đầu bằng `PING` (len >= 4).
- Phải dùng USB-RS485 (A/B), không cắm USB-TTL trực tiếp vào A/B.
- Nếu PC không thấy heartbeat: kiểm tra đấu A/B (thử đảo A-B ở một đầu), GND chung, đúng COM, đúng 115200.

---

### 2.7. HuskyLens AI Camera (`camera`)

**Chọn:** `.\scripts\demo.ps1 camera -Flash`

**Đấu dây:** SCI7, 9600 8N1:
- Camera TX -> P614 (RXD7)
- Camera RX -> P613 (TXD7)
- GND chung + nguồn 5 V theo module.

**Log RTT mong đợi:**
- `[CAM] Probing HuskyLens on SCI7 (TXD7=P613, RXD7=P614, 9600 8N1); may take a few seconds...`
- Nếu OK: `[CAM] HuskyLens ready.`
- `[CAM] Pro probe: status=0 is_pro=... Startup algorithm: face recognition (0).`
- Khi chưa có đối tượng (mỗi ~4 s): `[CAM] no target yet (frame=..., learned=...)`
- Khi có đối tượng: `[CAM] count=1 frame=.. learned=.. algo=0 status=0` + `[CAM]  #0 BLOCK x=.. y=.. w=.. h=.. id=..` (hoặc `ARROW x0=.. y0=.. x1=.. y1=.. id=..`), lặp mỗi 200 ms khi có target.
- Không có camera: `[CAM] Init failed: status=.. fsp=0x... Retry in 5 s.` -> lặp lại mỗi 5 s.

**PASS:** `HuskyLens ready`; đưa mặt/vật thể (hoặc học ID nếu thuật toán yêu cầu) -> `count > 0` và toạ độ hiển thị ổn định; query lỗi 3 lần liên tiếp sẽ tự close + re-init (log `3 consecutive failures -> close and re-initialize.`).

**Lưu ý:** lệnh query camera có thể block vài giây khi mất kết nối (OPEN-008); đây là demo riêng nên chấp nhận được.

---

### 2.8. Wi-Fi CJM410 SoftAP + TCP (`wifi`)

**Chọn:** `.\scripts\demo.ps1 wifi -Flash`

**Phần cứng:** CJM410 trên SCI6: TXD6=P506, RXD6=P505, 115200 8N1; jumper mode UART (theo HW plan: JP3/JP4, GPIO4 high = UART); đủ nguồn, anten.

**Thông số mặc định (có thể đổi trong `r_app_config.h`):**
- SSID: `RA6M5-DEMO`
- Password: `1234567890`
- TCP server: `192.168.4.1:5000`

**Log RTT mong đợi:**
- `[WIFI] Init CJM410 on SCI6 (TXD6=P506, RXD6=P505, 115200 8N1)...`
- `[WIFI] Probing module with AT+VER= ...` -> `[WIFI] AT probe OK. Version reply: ...`
- `[WIFI] Provisioning SoftAP SSID='RA6M5-DEMO' PASS='1234567890' TCP port 5000, then entering ATO=...`
- `[WIFI] Transparent TCP server ready. Join WiFi 'RA6M5-DEMO' (pass '1234567890'), connect TCP 192.168.4.1:5000.`
- Mỗi 3 s: `[WIFI] TX heartbeat #N`
- Khi client gửi `PING`: `[WIFI] RX line (4 bytes): PING` + `[WIFI] TX: PONG`
- Mỗi 30 s: `[WIFI] diag: rx_bytes=.. rx_ovf=.. uart_err=.. last_status=.. at_err=.. open_err=0x..`

**Thao tác PC/điện thoại:**
1. Kết nối Wi-Fi `RA6M5-DEMO` / `1234567890`.
2. Kết nối TCP tới `192.168.4.1:5000` bằng Hercules, netcat, hoặc Python socket.
3. Quan sát nhận `RA6M5 CJM410 DEMO HELLO` mỗi 3 s.
4. Gửi dòng `PING` -> nhận `PONG`.

**PASS:** probe OK, SoftAP lên, TCP kết nối được, heartbeat 3 s, `PING` -> `PONG`.

**FAIL:** `R_CJM410_SVC_Init failed` -> kiểm tra nguồn/jumper/dây TX-RX; `Probe failed` -> kiểm tra firmware module/anten/baud. Lưu ý Wi-Fi **chưa được đấu vào runtime sản phẩm** (Batch 3), nên chỉ test bằng demo `wifi` này.

---

### 2.9. USB CDC-ACM (`usb`)

**Chọn:** `.\scripts\demo.ps1 usb -Flash`

**Đấu nối:** cắm cáp USB data vào cổng **USB HS** của board (mặc định `R_USB_PORT_HS_ENABLE=1`; FS compile-out). PC nhận thiết bị:
- VID `0x045B`, PID `0x5311` (HS)
- Nếu build FS: PID `0x5310`

**Thao tác:**
1. Cắm USB, mở Device Manager kiểm tra COM (thường `usbmodem`/`USB Serial Device`).
2. Mở COM bằng terminal: **115200 8N1**, bật **DTR** (RTS tuỳ ý).
3. Chờ banner; gửi `PING` + Enter; gửi dòng bất kỳ + Enter.

**Log RTT mong đợi:**
- `[USB] R_USB_CDC_Init OK. Port: USBHS COM1 (PID 0x5311, 115200 8N1)`
- `[USB] t=... ms: port READY (DTR=1)`
- `[USB] Line coding: baud=115200 data=8 parity=0 stop=1`
- Trên terminal nhận banner:
  ```
  RA6M5 USB CDC DEMO ready
  Type a line + Enter (try PING).
  ```
- Gửi `PING`: `[USB] LINE received: PING` + `[USB] TX: PONG`; terminal nhận `PONG`.
- Gửi `HELLO`: `[USB] LINE received: HELLO` + `[USB] TX: ECHO`; terminal nhận `ECHO: HELLO`.
- Mỗi 5 s: `[USB] stats: tx=.. rx=.. rx_ovf=0 rx_err=0 tx_timeout=0`
- Rút cáp: `[USB] t=... ms: port disconnected (or DTR dropped)`
- Đổi cấu hình line coding từ terminal (nếu có): log `[USB] Line coding: baud=... data=... parity=... stop=...`

**PASS:** COM xuất hiện đúng PID; banner hiện khi mở COM (DTR bật); `PING` -> `PONG`; dòng khác -> `ECHO: ...`; `rx_ovf`, `rx_err`, `tx_timeout` bằng 0 (hoặc không tăng trong lúc test).

**FAIL thường gặp:** không thấy COM -> cáp chỉ sạc/không đúng cổng HS/driver; có COM nhưng không có banner -> bật DTR hoặc đóng/mở lại COM sau reset; gửi không phản hồi -> cần CR/LF để chốt dòng (`line-based`).

**Trong `APP_DEMO_APP`:** USB là raw tap cho frame GENIE 19200 8N1 (không có PING/PONG hay ECHO chữ thường). Chi tiết ở mục 3.5.

---

### 2.10. LCD controller probe (`lcdtest`)

**Chọn:** `.\scripts\demo.ps1 lcdtest -Flash` (đây là một trong hai cấu hình build gate 0 warning).

**Mục đích:** xác định controller TFT thực tế khi chưa chắc module 2.8"/3.5" (các module 3.2" lạ).

**Cách đọc:** mỗi phase 5 s, màn hình đổ kín một màu:

| Thứ tự | Tên trong log | Màu màn hình | Controller |
|---|---|---|---|
| 0 | `ILI9341  RED` | Đỏ | ILI9341 (mặc định board 2.8") |
| 1 | `ST7789   GREEN` | Xanh lá | ST7789 |
| 2 | `ST7796   BLUE` | Xanh dương | ST7796 |
| 3 | `ILI9488  YELLOW` | Vàng | ILI9488 |
| 4 | `ILI9486  MAGENTA` | Hồng cánh sen | ILI9486 |
| 5 | `HX8357   CYAN` | Xanh lam nhạt | HX8357 |

**Log RTT mong đợi:**
- `[LCDTEST] Multi-controller TFT probe over FSP SPI (CS=P406, MISO=P700, MOSI=P701, SCK=P702, DC=P703, RST=P704)`
- `[LCDTEST] RED=ILI9341 GREEN=ST7789 BLUE=ST7796 YELLOW=ILI9488 MAGENTA=ILI9486 CYAN=HX8357`
- `[LCDTEST] Phase 0: ILI9341  RED`, `init err=0`, `ID4/D3`, `RDDID/04`, `MADCTL/0B`, `COLMOD/0C`, `DISPSTAT/09`, `POWMODE/0A`, `fill err=0`

**PASS:** màn hình hiện đúng một màu kín, rõ, không rác ở phase tương ứng với module. Phase đúng màu board 2.8" mặc định là **Phase 0 RED (ILI9341)**.

**Sau khi xác định:** đặt `R_LCD_PANEL_SELECT` trong `r_app_config.h` đúng preset (mặc định `R_LCD_PANEL_ILI9341_28`); với `R_LCD_AUTO_DETECT=1`, driver tự đọc ID và chọn controller khi khởi động.

**Gợi ý lỗi:** nếu tất cả phase đều trắng/đen -> kiểm tra SPI/chân/backlight; nếu phase đúng tên nhưng màu sai -> kiểm tra preset/rotation/invert/BGR.

---

## 3. Test UI

Có 2 mức:
1. **`APP_DEMO_UI`** - test nhanh LVGL + 15 màn hình EEZ (tự động chuyển màn, chưa gắn action).
2. **`APP_DEMO_APP`** - UI sản phẩm đầy đủ: 15 màn EEZ + 3 màn động + touch + phím cứng + runtime/storage/GENIE.

### 3.1. Standalone UI demo (`ui`)

**Chọn:** `.\scripts\demo.ps1 ui -Flash`

**Luồng chạy:**
- Boot vào `HOME` (`SCREEN_ID_HOME`).
- Sau đó cứ **4 s** tự chuyển màn theo vòng:
  `MAIN_MENU -> HOME -> PROGRAMS -> PROGRAM_DETAIL -> PROGRAM_ACTIONS -> AI_MODULES -> AI_DETAIL -> AI_ACTIONS -> RELAY_CONTROL -> RELAY_SCHEDULE -> STATUS_SYSTEM -> STATUS_NETWORK -> STATUS_DIAG -> SETTINGS -> QR_SCREEN -> MAIN_MENU ...`
- Touch do LVGL xử lý (có phản hồi chạm), nhưng **demo chưa gắn widget action** - chỉ để kiểm tra hiển thị/scale/touch.
- Layout EEZ thiết kế 320x240, được `lvgl_port_flush()` scale lên panel thực (mặc định 320x240; nếu panel 480x320 thì scale).

**Log RTT mong đợi:**
- `[UI] LCD ID4 (0xD3) = ...`
- `[UI] Display init OK. Auto-detected controller: ILI9341 320x240 RGB565 (2 bytes/px)`
- `[UI] LVGL 8.3 + EEZ UI ready on 320x240 (design 320x240): 15 screens, touch owned by LVGL.`
- `[UI] First screen at boot: 2/15 HOME (HOME)`
- `[UI] Auto-cycling screens every 4 s starting from HOME...`
- Mỗi 4 s: `[UI] Screen n/15: <TÊN>`

**PASS:**
- Màn hình sáng, đúng màu, không rác; boot ra HOME.
- 15 màn xuất hiện đủ, đúng thứ tự, chữ/icon không bị cắt quá mức (scale 320x240 -> panel).
- Touch có phản hồi (LVGL nhận), không treo.
- RTT log đủ `Screen 1/15` ... `Screen 15/15` lặp lại.

**Ghi chú:** demo này không test logic nút bấm/action; để test điều hướng và hành vi thật dùng `APP_DEMO_APP` bên dưới. Touch calibration cũng test trong app (Settings > Display / Touch > Calibrate Touch), không có trong demo `ui`.

### 3.2. Full app (`APP_DEMO_APP`) - UI sản phẩm

**Chọn:** sửa `#define APP_DEMO_SELECT APP_DEMO_APP` trong `r_app_config.h`, rồi build/flash (`cd e2studio\Debug; make -j8 all`; flash bằng task J-Link/VS Code hoặc `.\scripts\demo.ps1 lcdtest -NoBuild` sau khi sửa macro rồi gọi J-Link).

**Log RTT lúc boot cần thấy:**
- `[APP] TFT panel: ...` (controller, kích thước)
- `[APP] Runtime ready: sys=.. relay=.. btn=.. rtc=..(valid=..) ai=.. fw=...`
- `[D2][WDT] external WDT enabled (P206=1, P205 pulse every 50 ms, timeout ~200 ms)`
- `[APP] Smart AI Relay application running: 5 ms cooperative loop`
- Nếu lỗi khởi tạo dịch vụ: `[APP] R_xxx_SVC_Init failed...` (app vẫn chạy nhưng chức năng đó không hoạt động).

**Cách điều khiển:**
- **Cảm ứng**: chạm trực tiếp (mặc định `APP_INPUT_MODE_SELECT = APP_INPUT_MODE_BOTH`).
- **7 phím cứng**: S1=UP, S2=DOWN, S3=LEFT, S4=RIGHT, S5=OK/Select, S6=BACK, S7=FRONT/HOME (về Main Menu từ bất kỳ đâu).
- Lần bấm phím mũi tên đầu tiên sẽ hiện con trỏ `>`/highlight; phím BACK lùi một cấp; phím FRONT nhảy về Main Menu.
- Toast/hint hiển thị 2 s ở footer khi có thông báo (thay cho hint text).

**Danh sách màn cần đi qua / kiểm tra:**

| # | Màn | Kiểm tra nhanh |
|---|---|---|
| 1 | Main Menu | 6 tile, điều hướng phím/touch vào từng mục |
| 2 | Home | 5 shortcut (Programs, AI, Relay, Network, Diag); tap/OK mở đúng màn; trạng thái `x/8 ON`, AI, network, sự kiện cuối |
| 3 | Programs | Danh sách 20 slot (4 dòng/trang), phân trang tới cuối |
| 4 | Program Detail | Thông tin chương trình đang chọn |
| 5 | Program Actions | Start/Stop/Enable chương trình |
| 6 | AI Modules | Danh sách module AI, trạng thái |
| 7 | AI Detail | Thông tin module AI |
| 8 | AI Actions | Test/View/Reconnect/Enable AI, đổi thuật toán |
| 9 | Relay Control | 8 card relay + switch ON/OFF, trạng thái relay cập nhật |
| 10 | Relay Schedule | Lịch tuần/ngày/giờ, bật/tắt, sửa và lưu |
| 11 | Relay Details (động) | ON/OFF, safe state, safety, pulse cho từng relay |
| 12 | Status System | Trạng thái hệ thống |
| 13 | Status Network | Trạng thái mạng (Wi-Fi hiển thị NOT_CONFIGURED cho tới Batch 3) |
| 14 | Status Diagnostics | Lỗi, lịch sử lỗi có phân trang |
| 15 | Settings | 10 dòng; các sub-view Date&Time, Device Info, Display/Touch; Restart/Factory cần xác nhận 2 lần |
| 16 | QR Screen | QR + PIN xoay vòng 5 phút |
| 17 | AI Rules (động) | AI Actions > `View AI-Relay Rules`; danh sách + editor 21 trường, AND mask, compare, retentive |
| 18 | Program/Storage (động) | Từ Settings dòng 5; dirty `*`/`UNSAVED`, Save Program, Save Settings, Load Config, slot/seq/CRC |

**Cách đọc hành vi qua RTT theo từng thao tác:**
- Bật/tắt relay trên UI: `[APP] Relay manual: R1 -> ON` / `OFF`; `[APP] Relay safe state: R1 -> ON/OFF`.
- Chạy/dừng chương trình: `[APP] Program started: <tên>`, `[APP] Program stopped: <tên>`, `[APP] Program '<tên>' enabled=.. state=..`.
- Test AI / đổi thuật toán: `[APP] AI test: ...`, `[APP] AI module enabled=...`, `[APP] HuskyLens algorithm switched to 1 ...`.
- Lưu/đọc cấu hình: `[D1][SM] storage save start: target=...`, `[D1][SM] storage save done: target=... result=OK slot=... seq=...`; sau reset `[APP] Boot config restored: P:A#1 S:B#2`; đọc tay `[D2][STOR] R_APP_CMD_LOAD_CONFIG ...`.
- Sửa rule: `[D1][PLC] rule=.. field=.. value=.. dirtyP=..`.
- Self-test: Diagnostics > System Check log `[D1][TEST] ... PASS` cho CRC32, GENIE parser, storage validation, state machine, PLC compare/AND, GENIE dispatcher/encoders. Nếu có `FAIL` thì UI báo lỗi tương ứng.
- Lỗi chung: `[APP] Error E###: ...`.

**Ghi ch? ki?m ch?ng th?c t? (27/12/2026):**
- **Clock:** crystal ch?nh tr?n schematic l? **24 MHz** (`X322524MOB4SI-24MHz`), kh?ng ph?i 20 MHz. `configuration.xml` + `ra_gen/bsp_clock_cfg.h` ?? s?a: XTAL 24 MHz, PLL1 ?3 ?20 = 160 MHz, PLL2 ?3 ?30 = 240 MHz (USBCLK ?5 = 48 MHz); PCLKB gi? 10 MHz. Tr??c khi s?a, UART ch?y nhanh ~20% (9600 ? ~11520) l?m HuskyLens timeout `status=3 fsp=0x14` d? ??u d?y ??ng. Sau khi s?a log th?c t?: `[APP] HuskyLens connected`.
- **HuskyLens wiring/config:** CN8 pin1 3.3V ? HuskyLens `+`, pin2 `AI_MODULE_RXD2` (P614/RXD7) ? HuskyLens `T` (TX), pin3 `AI_MODULE_TXD2` (P613/TXD7) ? HuskyLens `R` (RX), pin4 GND ? `-`. Tr?n HuskyLens ch?n Protocol = **UART**, baud **9600 8N1**.
- **Algorithm default:** `R_APP_AI_DEFAULT_ALGORITHM` = 2 (Object Recognition) cho nh?n di?n l? thu?c; control commands (SetAlgorithm, Learn, Forget, Save/Load model) d?ng timeout 1000 ms.
- **Hot-plug kh?ng c?n reset:** runtime poll m?i 200 ms v?i timeout service 200 ms; 3 l?n fail li?n ti?p (~1 s) ? OFFLINE + E201 + d?ng ch??ng tr?nh ph? thu?c AI + ??ng service. Khi offline (module ?ang Enabled), runtime t? probe l?i m?i 2 s; c?m l?i camera ? t? CONNECTED, x?a E201, toast `AI connected` (t?i ?a ~2 s). N?t `Reconnect Module` th? c?ng v?n ho?t ??ng.
- **DS1307 RTC:** v?n b?o `status=4` / E100 tr?n board hi?n t?i do ph?n c?ng c?p 3.3 V; firmware ch?a x? l? ph?n n?y, ch? s?a ph?n c?ng theo `hardware/HARDWARE_SCHEMATIC_REVIEW.md`.

**PASS UI:**
- Tất cả 18 màn (15 EEZ + 3 động) truy cập được bằng cả touch lẫn phím cứng (ở chế độ BOTH).
- Không treo, không reset ngoài ý muốn; không có log lỗi lặp lại.
- Touch chính xác sau khi hiệu chuẩn; footer trái/phải bấm đúng vùng; toast/hint cập nhật.
- Dirty marker `*`/`UNSAVED` xuất hiện khi sửa và mất sau khi lưu đúng.
- Save Program / Save Settings tách đúng; power-cycle khôi phục đúng dữ liệu đã lưu.
- Diagnostics self-test toàn PASS.

**Test touch calibration (trong APP):**
1. Settings > Display / Touch > Calibrate Touch.
2. Chạm 4 điểm target theo thứ tự (16,16), (303,16), (16,223), (303,223).
3. Kiểm tra test-dot mode: chấm xanh theo ngón tay, đọc raw/px.
4. Done lưu vào Data Flash `0x08001800` (log `[DISP][TOUCH] cal saved to Data Flash ...`); reset -> log `[DISP][TOUCH] cal loaded from Data Flash` và màn Display/Touch hiển thị `Calibration: Custom`; touch vẫn chính xác. Cancel giữ hiệu chuẩn cũ; Reset Calibration quay về legacy (`Calibration: Legacy (compile)`).

**Lưu ý khi test UI trên màn mặc định 320x240:** layout EEZ thiết kế 320x240 nên không scale; trên panel 480x320 adapter scale lên full màn. Kiểm tra chữ không bị tràn ở panel nhỏ và toạ độ chạm khớp vị trí nút.

### 3.3. Kiểm tra RS485/USB trong `APP_DEMO_APP` (GENIE PC-LINK)

Khi đã ở `APP_DEMO_APP`, RS485 và USB đều chạy **GENIE PC-LINK 19200 8N1** (khác demo riêng 115200/PING-PONG):

- Đấu RS485 A/B/GND và/hoặc cắm USB HS. PC thấy 2 COM riêng nếu cắm cả hai.
- Mở COM **19200 8N1**; USB cần DTR.
- Frame GENIE: `STX(0x02) + prefix('?'/'#'/'%') + body + checksum ASCII hex (2 ký tự) + ETX(0x03)`, checksum = byte thấp của tổng prefix + body.
- Ví dụ gửi `?MR` (đọc mode) dạng hex:
  ```
  02 3F 4D 52 44 45 03
  ```
  Nếu đúng, nhận frame `#MR...` trên chính cổng vừa gửi.
- Ví dụ bật relay Q1:
  ```
  02 3F 43 57 51 30 31 31 42 43 03
  ```
- Gửi trên kênh nào trả lời về kênh đó; lỗi/timeout một kênh không làm chết kênh kia. Cả hai dùng chung snapshot/relay/queue 16 entry; nếu bắn lệnh ghi ồ ạt làm đầy queue, runtime log `[APP] CMD queue full - dropped cmd=.. arg=..` (throttle 1 lần/đợt) và toast `System busy - try again`, nhưng GENIE vẫn ACK - nên xem RTT khi test stress.
- Chi tiết lệnh GENIE: `docs/design/GENIE_DESIGN_REFERENCE.md`.

---

## 4. Trình tự test gợi ý (đề xuất)

1. `lcdtest` (nếu chưa chắc controller) -> xác định panel, đặt preset.
2. `button` -> `relay` -> `iopin` -> `display` -> `rtc` (các driver ngoại vi cơ bản).
3. `rs485` -> `usb` (kênh nối tiếp, test riêng từng cái) -> `wifi` -> `camera` (nếu có module).
4. `ui` (kiểm tra nhanh 15 màn + LVGL).
5. `APP_DEMO_APP` (UI sản phẩm + touch calibration + phím cứng + storage + GENIE RS485/USB + WDT).
6. Cuối cùng build lại `APP_DEMO_APP` và xác nhận lại 0 warning; giữ firmware sản phẩm làm bản mặc định.

## 5. Checklist PASS nhanh

- [ ] `button`: đủ 7 nút, ON/OFF/CLICKED/LONG_PRESSED/REPEAT đúng
- [ ] `relay`: Y1..Y8, ALL ON `0xFF`, ALL OFF `0x0`, pulse Y1 300 ms
- [ ] `iopin`: (sau khi gán chân) rising/falling/active/pulse_count đúng
- [ ] `display`: test pattern rõ, màu đúng, touch PRESSED/RELEASED, Button hit tăng
- [ ] `rtc`: Init OK, giờ tăng mỗi giây, NVRAM boot counter tăng, pin backup giữ giờ
- [ ] `rs485`: nhận heartbeat 3 s, gửi PING -> PONG RA6M5 RS485
- [ ] `wifi`: SoftAP + TCP 5000, heartbeat 3 s, PING -> PONG
- [ ] `usb`: COM VID 045B/PID 5311, banner, PING -> PONG, ECHO, stats lỗi = 0
- [ ] `camera`: HuskyLens ready, count/geometry cập nhật khi có đối tượng
- [ ] `lcdtest`: phase đúng màu/controller của module
- [ ] `ui`: 15 màn tự chuyển đúng thứ tự, không rác, touch có phản hồi
- [ ] `app`: boot HOME, 18 màn, touch + phím cứng, self-test PASS, save/restore, GENIE 2 kênh, WDT không reset oan
