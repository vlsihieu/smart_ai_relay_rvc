# Release Notes — Smart AI Relay v2 (RA6M5)

| Mục | Giá trị |
|---|---|
| Đợt release | Batch 1 + Batch 2 (phần code firmware + UI) |
| Ngày | 2026-12-24 |
| Branch | `feature/smart_relay_develop_ui` (commit `311d667`) |
| Build gate | `APP_DEMO_APP` + `APP_DEMO_LCDTEST`: EXIT=0, **0 warning** |
| Kích thước (text/data/bss) | APP 423,432 / 5,088 / 253,892 · LCDTEST 15,880 / 0 / 7,452 |
| Selector mặc định | `APP_DEMO_LCDTEST` |

> Trạng thái: **code hoàn tất, build sạch**. Phần rework phần cứng + test trên board thật (D2-TEST-001A→K) **chưa đóng**, nên Batch 2 chưa được tính là closed.

Nguồn: `docs/FIRMWARE_UI_CHECKLIST.md`, `docs/IMPLEMENTATION_CHECKLIST.md`, `docs/DEMO_DRIVERS.md`, `docs/ui/README.md`, `docs/modules/README.md`.

---

## 1. Đợt này release được gì

### 1.1 Core / Runtime / Engine
- Runtime cooperative 5 ms: command queue, UI command drain, service polling, toast/event, error log E100–E201.
- Relay arbiter theo ưu tiên **SAFETY > MANUAL > RULE > SCHEDULE**, pulse, safe state từng relay, global safety mode.
- PLC/AI rule engine: AI ID/ANY, X1–X12 (ON/RISE/FALL/OFF), timer 1–60 s, counter sườn lên, AND-mask X, so sánh `> < = >= <=`, timer/counter retentive.
- Programs mẫu (Office / Security / Night / Machine Access) + lịch tuần 3 slot/relay, text "next action".
- App state machine BOOT/INIT/RUN/SAFE/ERROR/RESET + transition log + self-test.

### 1.2 Storage (Data Flash nội RA6M5)
- Schema v3: tách Program record (2,560 B/slot) và Settings record (512 B/slot), A/B slot, CRC32 + validate + readback.
- Save non-blocking (64 B/loop); Save Program và Save Settings độc lập; dirty marker `*` trên toàn UI.
- Boot load slot hợp lệ mới nhất; cả 2 slot hỏng → giữ default + báo lỗi; factory clear.
- Timer/counter retentive lưu trong VBATT backup registers.
- Fix `HOCO not stable` khi mở Flash HP (tắt `PRCR.PRC0` trước khi clear `HOCOCR.HCSTP`).

### 1.3 Protocol & mở rộng phần cứng
- **GENIE PC-LINK**: parser STX/ETX + checksum, encoder response/error.
- **GENIE dispatcher** đủ lệnh LR/LW/FR/FW/CR/CW/BR/BW/MR/ST/RU/CL/FC/MW/PA qua **RS485 19200** và **USB** (raw tap); guard RUN/secret/range; self-test on-target.
- USB bridge port mode (`R_USB_SVC_SetPortMode/GetPortMode`), fix OPEN-002.
- SPI0 **DTC TX** (`g_transfer_tx`); async flush vẫn tắt (blocking fallback) chờ test HW.
- Watchdog kép: external (BD37, kick 50 ms) + internal FSP `g_wdt0` (~210 ms).
- Phân lớp chặt: UI/runtime chỉ gọi service API, không gọi driver trực tiếp.
- Self-test on-target (CRC, GENIE, storage, state machine, PLC compare) trong Diagnostics → System Check.

### 1.4 Driver & service
- 7 nút nhấn (debounce/repeat/long-press), 8 relay + pulse, 12 input X1–X12.
- RTC DS1307 (IIC0), họ driver TFT (ILI9341 2.8" mặc định; ILI9488/ST7796/ILI9486/HX8357D 3.5"; ST7789 2.4") chọn qua `R_LCD_PANEL_SELECT` + auto-detect ID + touch XPT2046.
- RS485 (Modbus RTU + raw), USB CDC 2 port, camera AI HuskyLens.
- Driver/service WiFi CJM410 + `r_app_wifi` (**chưa nối vào runtime**, xem Known issues).

### 1.5 UI (LVGL 8.3 + EEZ)
18 màn hình: 15 màn EEZ + 3 màn dynamic (adapter).

| # | Màn hình | Ghi chú |
|---|---|---|
| 1 | Main Menu | 6 tile |
| 2 | Home | program/AI/relay/network/event, cursor qua 5 shortcut |
| 3 | Programs | phân trang 4 dòng/trang, đủ 20 slot |
| 4–5 | Program Detail / Actions | Start/Stop/Enable |
| 6–8 | AI Modules / Detail / Actions | Test/View/Reconnect/Enable |
| 9 | Relay Control | 8 card + switch |
| 10 | Relay Schedule | editor tuần/ngày/giờ/enable |
| 11 | Status System | |
| 12 | Status Network | hiển thị snapshot (backend WiFi ở Batch 3) |
| 13 | Status Diagnostics | lịch sử lỗi có phân trang |
| 14 | Settings | 10 dòng + Date&Time, Device Info, Display/Touch; Restart/Factory xác nhận 2 lần |
| 15 | QR + PIN xoay vòng 5 phút | chỉ hiển thị (Web backend ở Batch 3) |
| 16 | Relay Details (dynamic) | ON/OFF, safe state, safety, pulse |
| 17 | AI Rules (dynamic) | list + editor 21 trường |
| 18 | Program/Storage (dynamic) | dirty marker, Save Program/Settings riêng |

Tương tác:
- **Điều khiển bằng phím cứng trên toàn bộ UI**: S1↑ S2↓ S3← S4→ S5 OK, S6 Back, S7 Front (về Main Menu).
- **Touch**: LVGL indev, footer hit zone toàn chiều cao, hiệu chuẩn affine 4 góc lưu ở Data Flash `0x08001800` + chấm test.
- Macro `APP_INPUT_MODE_SELECT` = `BOTH` (mặc định) / `BUTTONS` / `TOUCH`.
- Theme sáng **Siemens trắng/xanh** (chỉ đổi ở adapter, không sửa `screens.c`).
- Toast 2 s, status bar mọi màn (số relay/WiFi/AI/đồng hồ), icon RGB565.

### 1.6 Tài liệu
- Tách tài liệu UI ra `docs/ui/` (mỗi màn 1 file + input/navigation + theme).
- Tài liệu module `docs/modules/01..13`, `DESIGN_OVERVIEW.md`, `TRACEABILITY.md`, test plan phần cứng.

---

## 2. Demo những gì

Mỗi build chạy đúng **một** demo, chọn bằng macro `APP_DEMO_SELECT` trong `src/applications/inc/r_app_config.h` hoặc bằng script:

```powershell
cd <repo>\e2studio
.\scripts\demo.ps1 list
.\scripts\demo.ps1 relay -Flash    # build + J-Link flash + reset
```

> `demo.ps1` chưa có key `app`. Để chạy full app: sửa `#define APP_DEMO_SELECT APP_DEMO_APP` trong `r_app_config.h`, rồi `make all -j8` (thư mục `Debug`) hoặc task VS Code **Build RA6M5 (make all)**. Demo xong nhớ đổi lại `APP_DEMO_LCDTEST`.

Log xem qua **SEGGER J-Link RTT Viewer** (device `R7FA6M5BH`, SWD 4 MHz, channel 0).

### 2.1 Demo chính — Full app (`APP_DEMO_APP`)
Kịch bản gợi ý (~10 phút):
1. **Boot**: vào Home, RTT log `[D2][WDT] enabled`, `Flash ready`, thấy state machine chuyển BOOT→INIT→RUN.
2. **Điều hướng bằng phím**: S1–S4 di chuyển cursor, S5 OK, S6 Back, S7 về Main Menu, đi qua đủ 18 màn.
3. **Relay Control**: bật/tắt Y1–Y8 từ UI; mở Relay Details để cấu hình pulse và safe state.
4. **Relay Schedule**: tạo slot lịch tuần, xem "next action" trên Home.
5. **Programs**: chuyển trang 20 slot, Start/Stop/Enable một program mẫu (Office/Security…).
6. **AI Rules**: tạo rule (VD: X1 RISE → bật Y2 trong timer 5 s; hoặc AI ID → relay) bằng editor 21 trường, thấy relay phản ứng.
7. **Storage**: sửa cấu hình → xuất hiện dirty marker `*` → Save Program / Save Settings → reset board → cấu hình được khôi phục.
8. **Diagnostics → System Check**: chạy self-test (CRC, GENIE, storage, state machine, PLC compare) và xem lịch sử lỗi.
9. **Settings**: Date&Time, Device Info, Display/Touch (hiệu chuẩn 4 góc + chấm test), Restart/Factory (xác nhận 2 lần).
10. **QR screen**: QR + PIN đổi mỗi 5 phút.
11. **GENIE PC-LINK** (nếu có tool host): gửi lệnh MR/ST/RU qua RS485 19200 hoặc USB CDC.

### 2.2 Demo theo từng driver

| Macro | Demo | Phần cứng cần | Hiện tượng / log RTT |
|---|---|---|---|
| `APP_DEMO_BUTTON` | 7 nút S1..S7 | Board RA6M5 | `ON`/`OFF`/`CLICKED`, giữ >1 s `LONG_PRESSED`, giữ lâu `REPEAT` |
| `APP_DEMO_RELAY` | 8 relay Y1..Y8 | Board (+ tải/đèn tùy chọn) | Chạy lần lượt ON 400 ms/OFF 150 ms, ALL ON, ALL OFF, pulse Y1 300 ms |
| `APP_DEMO_IOPIN` | 12 input opto | Cấu hình pin X1..X12 | `changed/rising/falling/active`, `pulse_count` mỗi 1 s |
| `APP_DEMO_DISPLAY` | LCD + GFX + touch | Module LCD SPI0 + XPT2046 | Tiêu đề, 3 ô RGB, hình khối, nút `TOUCH ME`; log `PRESSED x,y`, `Button hit #n` |
| `APP_DEMO_RTC` | DS1307 + NVRAM | DS1307 + pin CR2032 | Giờ ISO-8601 mỗi giây, boot counter tăng mỗi lần reset |
| `APP_DEMO_RS485` | RS485 half-duplex | Adapter USB-RS485 | TX `PING` mỗi 3 s; PC gửi `PING` → `PONG` |
| `APP_DEMO_CAMERA` | HuskyLens | HuskyLens trên SCI7 | `HuskyLens ready`, log `count`, `BLOCK`/`ARROW` khi đưa vật/mặt vào |
| `APP_DEMO_WIFI` | CJM410 SoftAP + TCP | CJM410 trên SCI6 | AP `RA6M5-DEMO` / `1234567890`, TCP `192.168.4.1:5000`, `PING` → `PONG` |
| `APP_DEMO_USB` | USB CDC-ACM | Cổng USB HS | Banner khi mở COM, `PING` → `PONG`, dòng khác → `ECHO: ...` |
| `APP_DEMO_UI` | LVGL + EEZ | Như `display` | Boot vào HOME, tự chuyển màn mỗi 4 s, log tên màn |
| `APP_DEMO_LCDTEST` | Chẩn đoán LCD | Module LCD | Probe 6 controller theo màu (RED=ILI9341, GREEN=ST7789, BLUE=ST7796, YELLOW=ILI9488, MAGENTA=ILI9486, CYAN=HX8357) |

---

## 3. Known issues / giới hạn

- **WiFi chưa nối vào runtime**: Status Network luôn `NOT_CONFIGURED` trong full app (demo WiFi riêng vẫn chạy). → Batch 3.
- **QR/PIN chỉ hiển thị**, chưa có Web backend. → Batch 3.
- USB bridge service link được nhưng runtime chưa gọi. → Batch 3.
- Async flush SPI (DTC) đang tắt, dùng blocking fallback cho tới khi test trên board.
- Touch chưa xác minh trên board thật (D2-TOUCH-001); phím cứng là đường điều khiển chính.
- `APP_DEMO_IOPIN` mặc định dừng với cảnh báo nếu FSP chưa gán pin X1..X12 (OPEN-001).
- `configuration.xml` (tab pin) vẫn còn định nghĩa EK cũ: mở/refresh project trong e2studio trước khi Generate để tránh ghi đè cấu hình.
- GENIE chưa test loopback với tool host thật (RS485/USB).

## 4. Chưa xong — chờ phần cứng (Batch 2 HW)

- Rework board: `BD37B34` → `BD37B28/29`, nguồn 3.3 V cho DS1307, bảo vệ input 24 V, snubber/MOV relay, ESD USB.
- Test matrix D2-TEST-001A→K: LCDTEST/SPI 20 MHz, touch 4 góc + footer, HOME ổn định >5–10 phút, WDT reset ~0.2 s, X1–X12 ở 24 V, Y1–Y8 + safe state, RTC/RS485/USB/WiFi/Husky, cắt điện khi đang save, save trong lúc pulse/AI scan.

## 5. Roadmap tiếp theo

| Batch | Nội dung |
|---|---|
| 3 | Nối WiFi vào runtime, HTTP/JSON API, WebSocket + PIN/session, Web UI, backup/restore cấu hình qua Web |
| 4 | OTA bootloader + image ký số, Web ladder/FBD editor + compiler, IDE upload/download, định dạng file program |
| 5 | Hybrid C + Assembly (pipeline, asm tối ưu tay, parity test) |
| 6 | Soak/EMC/thermal, bảo mật (PIN/credential/debug lock), sản xuất (fixture/test), user manual/release |
