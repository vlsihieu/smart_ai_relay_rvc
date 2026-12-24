# Firmware & UI Checklist — Smart AI Relay v2 (RA6M5)

- Cập nhật: 2026-12-24 · Branch: `feature/smart_relay_develop_ui` · Repo: `vlsihieu/smart_ai_relay_rvc`
- File chi tiết từng mục: `docs/IMPLEMENTATION_CHECKLIST.md` (đợt/mã ID) · `docs/TRACEABILITY.md`
- Build gate: `APP_DEMO_APP` + `APP_DEMO_LCDTEST` EXIT=0, **0 warning** · Selector mặc định `APP_DEMO_LCDTEST`
- Kích thước mới nhất: APP 423.432 / 5.088 / 253.892 · LCDTEST 15.880 / 0 / 7.452 (text/data/bss)

Trạng thái: ✅ = code hoàn thiện, build sạch · ⏳ = còn chờ phần cứng (HW) · 🔜 = đợt sau (D3–D6)

---

## 1. Firmware — đã xong (Đợt 1 + 2, phần code)

### Core / Runtime / Engine
- ✅ Runtime 5 ms cooperative: command queue, drain lệnh UI, poll service, toast/event, lỗi E100–E201
- ✅ Engine: relay arbiter SAFETY > MANUAL > RULE > SCHEDULE, pulse, safe-state từng relay, safety mode
- ✅ PLC/AI rules: AI ID/ANY, X1–X12 (ON/RISE/FALL/OFF), timer 1–60 s, counter cạnh lên, AND-mask X, so sánh `> < = >= <=`, retentive timer/counter
- ✅ Programs (mẫu Office/Security/Night) + weekly schedule 3 slot/relay, next-action text
- ✅ App state machine BOOT/INIT/RUN/SAFE/ERROR/RESET + transition log, self-test chuyển trạng thái

### Storage (Data Flash nội RA6M5)
- ✅ Schema v3: tách record Program (2.560 B/slot A/B) và Settings (512 B/slot A/B), CRC32 + validate + readback
- ✅ Save không chặn (non-blocking, 1 chunk 64 B/loop) — Save Program/Save Settings độc lập, dirty markers
- ✅ Boot load slot hợp lệ cao nhất; cả 2 hỏng → giữ mặc định + báo lỗi; factory clear
- ✅ Retentive timer/counter lưu VBATT backup registers (magic/version/checksum)

### Giao thức & phần cứng mở rộng
- ✅ **GENIE PC-LINK (D1-PROTO-004)**: parser STX/ETX + checksum, encoder response/error `#`/`%`
- ✅ **GENIE dispatcher + transport (D3-PROTO-004)**: đủ lệnh LR/LW/FR/FW/CR/CW/BR/BW/MR/ST/RU/CL/FC/MW/PA qua RS485 19200 + USB (raw tap ring trong `R_USB_SVC`, `R_APP_Usb_ReadRaw`); guard RUN (`2`) / secret (`3`) / range (`4`); ST/RU/CW-Q ghi qua runtime queue; BW R stage RTC; self-test `R_APP_Genie_SelfTest`
- ✅ **SPI0 DTC TX (D2-DTC-001)**: instance `g_transfer_tx` trong `ra_gen/hal_data` (activation `VECTOR_NUMBER_SPI0_TXI`), vector table 108 B @ `0x20000000`; async flush vẫn tắt (fallback blocking) chờ test HW
- ✅ WDT: ngoài (BD37 + service 50 ms) + nội FSP (`g_wdt0` ~210 ms refresh 50 ms)
- ✅ ZPolicy layering: UI/runtime chỉ gọi qua service API (`R_DISPLAY_SVC_*`, `R_APP_Rs485_*`, `R_APP_Usb_*`...), không gọi driver trực tiếp
- ✅ On-target self-test (CRC, GENIE parser+dispatcher, storage validate, state machine, PLC compare) chạy từ Diagnostics System Check

### Drivers & Services (có demo riêng từng driver + service trong APP)
- ✅ Button 7 phím (debounce/repeat/long-press) · Relay 8 kênh + pulse · Input X1–X12
- ✅ RTC DS1307 (IIC0) · Display ILI9341 + Touch XPT2046 (SPI0 20 MHz)
- ✅ RS485 (Modbus RTU + raw) · USB CDC dual-port (+ raw tap cho GENIE) · HuskyLens AI camera
- ✅ CJM410 WiFi driver/service + app controller (`r_app_wifi`) — ⚠️ **chưa nối vào runtime** (snapshot WiFi luôn NOT_CONFIGURED) → thuộc Đợt 3 bên dưới
- ✅ USB bridge service (OPEN-002 fixed 2026-12-24): đã implement `R_USB_SVC_SetPortMode/GetPortMode` (mode `EXTERNAL_RAW` khiến SVC không đụng RX ring, bridge đọc trực tiếp) + break-stub trả SUCCESS — bridge link/init được; chưa nối vào runtime (APP dùng đường GENIE USB) → nối bridge vào runtime thuộc Đợt 3

---

## 2. UI — đã xong (Đợt 1 + 2)

### 15 màn hình EEZ (generated `screens.c`, không sửa tay) + 3 màn động trong adapter
| # | Màn hình | Trạng thái |
|---|---|---|
| 1 | Main Menu (6 tile) | ✅ |
| 2 | Home (program/AI/relay/network/event) | ✅ + con trỏ phím cho 5 shortcut |
| 3 | Programs (danh sách) | ✅ + paging 4 hàng/trang, tới đủ 20 program |
| 4 | Program Detail | ✅ |
| 5 | Program Actions (Start/Stop/Enable) | ✅ |
| 6 | AI Modules | ✅ |
| 7 | AI Detail | ✅ |
| 8 | AI Actions (Test/View/Reconnect/Enable) | ✅ |
| 9 | Relay Control (8 thẻ + switch) | ✅ |
| 10 | Relay Schedule (editor ngày/giờ/enable) | ✅ |
| 11 | Status System | ✅ |
| 12 | Status Network | ✅ hiển thị snapshot (backend WiFi ở Đợt 3) |
| 13 | Status Diagnostics (+ lịch sử lỗi phân trang) | ✅ |
| 14 | Settings (list + Date&Time + Device Info + Display/Touch) | ✅ đủ 10 hàng, Restart/Factory xác nhận 2 lần |
| 15 | QR + PIN xoay 5 phút | ✅ hiển thị (backend Web ở Đợt 3) |
| 16 | Relay Details (động): ON/OFF, safe state, safety, pulse | ✅ |
| 17 | AI Rules list + editor 21 trường (động) | ✅ |
| 18 | Program/Storage (động): dirty markers, Save Program/Settings riêng | ✅ |

### Tương tác
- ✅ **Phím cứng điều khiển con trỏ toàn UI** (S1↑ S2↓ S3← S4→ S5 OK S6 Back S7 Front): cursor + highlight trên mọi bề mặt tương tác; màn hiển thị thuần dùng OK=tiến, Back=lui, Front=Main Menu
- ✅ **Touch**: indev LVGL + hit-test, footer zones toàn chiều cao, hiệu chuẩn 4 góc affine + lưu Data Flash `0x08001800` + overlay test điểm — ⏳ chờ verify trên board thật (D2-TOUCH-001)
- ✅ **Macro chọn đầu vào** `APP_INPUT_MODE_SELECT` = `BOTH` (mặc định) / `BUTTONS` / `TOUCH` — cả 3 mode build sạch, khóa đúng ở runtime/adapter/lvgl_port
- ✅ **Theme Siemens trắng/xanh** (2026-12-24): nền trắng/xám-xanh nhạt, primary petrol `0x007A87`, chữ slate đậm; màu ngữ nghĩa trầm (OK/lỗi/chờ); đổi ở tầng adapter, file generated giữ nguyên
- ✅ Toast 2 s, statusbar mọi màn (relay count/WiFi/AI/clock), icon overlay RGB565, dirty markers `*` toàn UI

---

## 3. Chưa xong — chờ phần cứng (đợt 2 HW)

- ⏳ Rework board: `BD37B34`→`BD37B28/29`, nguồn DS1307 3,3 V, bảo vệ đầu vào 24 V, snubber/MOV relay, USB ESD...
- ⏳ Test matrix D2-TEST-001A→K: LCDTEST đỏ/SPI 20 MHz, touch 4 góc + footer taps, HOME chạy >5–10 phút, WDT fault reset ~0,2 s, X1–X12 24 V, Y1–Y8 + safe-state, RTC/RS485/USB/WiFi/Husky, storage mất điện giữa chừng, lưu khi đang pulse/scan AI
- ⏳ GENIE loopback với host tool thật (RS485/USB) · Bật thử async flush khi có board (hiện fallback blocking + DTC TX)

## 4. Chưa làm — Đợt 3→6 (roadmap tương lai)

- 🔜 **Đợt 3**: nối WiFi vào runtime (D3-WIFI-001), HTTP/JSON API, WebSocket + PIN/session, Web UI, backup/restore config qua Web
- 🔜 **Đợt 4**: OTA bootloader + ký ảnh, Web ladder/FBD editor + compiler, IDE upload/download, định dạng file program + migration
- 🔜 **Đợt 5**: hybrid C + Assembly (pipeline, asm tối ưu, parity test)
- 🔜 **Đợt 6**: soak/EMC/nhiệt, bảo mật (PIN/chính sách credential/khóa debug), sản xuất (fixture/test), tài liệu người dùng/phát hành
