# Kịch bản UI Smart AI Relay (as-built P2–P5)

| Mục | Giá trị |
|---|---|
| Ngày | 20/12/2026 |
| Phạm vi | 15 màn EEZ hiện có + 1 màn động **Relay Details** dựng trực tiếp bằng LVGL trong adapter; không sửa `screens.c` / `screens.h` / `ui.c` |
| File chính | `r_ui_adapter.c`, `r_app_engine.c`, `r_app_runtime.c`, `r_app_model.h` |
| Chọn demo | `APP_DEMO_APP` (mặc định repo vẫn để `APP_DEMO_LCDTEST`) |
| Kế hoạch gốc | `docs/SMART_AI_RELAY_UI_PLAN.md` |

> Màn hình TFT hiện đang trắng do lỗi phần cứng D/C (module ILI9341 2.8" thay thế đang chờ); toàn bộ hành vi dưới đây được kiểm chứng bằng build sạch + kích thước ELF, chưa quay video trên bo.

---

## 1. Kiến trúc điều khiển

```
Người dùng (chạm / 7 phím cứng)
        │
        ▼
r_ui_adapter.c  ── PostCommand(cmd, arg) ──►  r_app_runtime.c (hàng đợi lệnh)
        │                                            │
        │ đọc snapshot (read-only)                   ▼
        └──────────────────────────────  r_app_engine.c (relay arbiter, program, schedule)
                                                     │
                                                     ▼
                                            R_RELAY_SVC_* / R_RTC_SVC_* / R_HUSKY_SVC_* / R_SYS_SVC_*
```

- Vòng lặp hợp tác 5 ms: `runtime_drain_commands()` → poll nút → `R_RELAY_SVC_Process()` → uptime → AI → RTC (1 s) → `R_APP_Engine_Tick()` → toast → `R_UI_Adapter_ProcessInput()` → `lvgl_port_handler(5)` → `R_UI_Adapter_Refresh()` mỗi 200 ms.
- Callback LVGL **chỉ** điều hướng (`ui_goto`) hoặc `R_APP_Runtime_PostCommand()`; không gọi driver trực tiếp.
- Refresh chỉ ghi text/màu khi giá trị khác (so sánh chuỗi và `.full` của màu) để tránh churn heap LVGL.

## 2. Bản đồ điều hướng

```
                         ┌──────────── HOME ◄────────────┐
                         │  (soft/hint/FRONT → MAIN_MENU)│
                         ▼                               │
                    MAIN_MENU (6 tile) ──────────────────┘
   ┌──────────┬────────────┬────────────┬──────────────┬──────────────┐
   ▼          ▼            ▼            ▼              ▼              ▼
 HOME     PROGRAMS     AI_MODULES   RELAY_CONTROL  STATUS_SYSTEM  SETTINGS
             │            │            │  │  │        │   │          │  │
             ▼            ▼            │  │  ▼        │   ▼          │  ▼
      PROGRAM_DETAIL  AI_DETAIL        │  │ RELAY_    │ STATUS_NETWORK QR_SCREEN
             │            │            │  │ SCHEDULE  │      │
             ▼            ▼            │  │           │      ▼
      PROGRAM_ACTIONS AI_ACTIONS       │  └───────────┘  STATUS_DIAG
             (Relay Details động ◄──────┘  soft/BACK về  ├─ MAIN
              soft/BACK → Relay Control)                 └─ HISTORY (3 dòng/trang)
```

- `RELAY_DETAILS` là màn động thứ 16 (không nằm trong `ScreensEnum`/`objects`), `soft`/`BACK` → `RELAY_CONTROL`; `FRONT`/icon home → `MAIN_MENU`.
- `RELAY_CONTROL`: thân thẻ hoặc `SELECT` → `RELAY_DETAILS`; switch trên thẻ vẫn bật/tắt relay trực tiếp; hint `Schedule →` → `RELAY_SCHEDULE`.

Quy tắc chung:

| Thao tác | Chạm | Phím cứng |
|---|---|---|
| Về màn trước / soft key | nhãn `*_soft` | `BACK` (S6) |
| Hành động chính / sang phải | nhãn `*_hint` | `SELECT` (S5) hoặc mũi tên + `SELECT` |
| Về Main Menu | icon home trên title bar (`*_btn_home`) | `FRONT` (S7) |
| Di chuyển chọn | chạm trực tiếp hàng/tile/thẻ | `UP/DOWN/LEFT/RIGHT` (S1–S4); lần bấm phím đặt `s_hw_focus = true` để hiện viền/bracket focus |
| Toast | — | — |

- **Toast**: `R_APP_Runtime_ShowToast()` hoặc kết quả lệnh runtime ghi `snapshot.toast` + `toast_ms = 2000`. Nhãn `*_hint` của màn đang mở hiển thị toast màu vàng `0xfde047`; hết 2 s tự trả về text hint mặc định màu cyan `0x38bdf8`. Màn không active luôn hiện hint mặc định.
- **Màu trạng thái**: xanh `0x10b981` (Connected/RUNNING/READY/ON), vàng `0xf59e0b` (Connecting/STOPPED/chờ xác nhận/≤30 s PIN), đỏ `0xef4444` (Disconnected/ERROR/WARNING/quá hạn), xám `0x64748b` (Disabled/Not configured), xanh nhạt `0x38bdf8` (focus/hint).
- **Chọn hàng**: nền `0x16324f`, viền `0x38bdf8`; hàng thường nền `0x131c2e`, viền `0x2a3446`.
- **Thẻ relay**: ON nền `0x0f2a2a`, viền xanh `0x10b981`; OFF nền `0x131c2e`, viền `0x2a3446`; khi focus phím cứng viền `0x38bdf8`.
- **Tile Main Menu**: thường nền `0x17233b`/viền `0x2a3446`; focus phím cứng nền `0x16324f`/viền `0x38bdf8`.
- Mọi ký tự là ASCII + UTF-8 glyph `→` (`\xE2\x86\x92`), `•` (`\xE2\x80\xA2`), `←` (`\xEF\x81\x93`), `→` (`\xEF\x81\x94`); font Montserrat 10/12 không có dấu tiếng Việt.

## 3. Chi tiết từng màn

### 3.1 MAIN_MENU
- 6 tile (3 cột × 2 hàng): Home, Programs, AI Modules, Relay Control, Status, Settings.
- Chạm tile hoặc `SELECT` khi focus → mở màn tương ứng.
- Phím cứng: `LEFT/RIGHT` đổi cột (vòng), `UP/DOWN` đảo hàng.
- Footer `m_soft`: `<device_name> • <Ready|Warning|Error>` (đỏ khi Warning/Error).
- Hint `m_hint`: `Select a function`; chạm hint = mở tile đang focus.

### 3.2 HOME (System Overview)
- `home_ptitle` / `home_pbadge`: `SYSTEM READY`/`READY` (xanh), `SYSTEM WARNING`/`WARNING` (đỏ), `SYSTEM ERROR`/`ERROR` (đỏ).
- `home_v0` (Program): chương trình ưu tiên RUNNING > ERROR > STOPPED > READY > DISABLED, dạng `Office Mode • READY`, màu theo state; rỗng: `No program configured`.
- `home_v1` (AI): `Connected / Connecting... / Disconnected / Not configured` + màu.
- `home_v2` (Active Relays): `x/8 ON`.
- `home_v3` (Network): `Wi-Fi Connected / Connecting... / Wi-Fi Disconnected / Wi-Fi not configured`.
- `home_v4` (Last Event): `<last_event> <HH:MM>` hoặc `No events yet`.
- Chạm 5 dòng shortcut: v0 → PROGRAMS, v1 → AI_MODULES, v2 → RELAY_CONTROL, v3 → STATUS_NETWORK, v4 → STATUS_DIAG.
- Soft/Hint `Menu →` hoặc `SELECT`/`BACK` → MAIN_MENU.

### 3.3 PROGRAMS
- 4 hàng (item0..3): tên chương trình + state (`RUNNING` xanh, `READY` trắng, `STOPPED` vàng, `DISABLED` xám, `ERROR` đỏ).
- Badge `running/total`; ẩn hàng vượt quá `prog_count`; rỗng: `No program configured`.
- Chạm hàng hoặc hint `Details →` / `SELECT` → chọn chương trình (`SelectProgram`) → PROGRAM_DETAIL.
- `UP/DOWN` vòng trong các chương trình hiển thị; soft/`BACK` → MAIN_MENU.

### 3.4 PROGRAM_DETAIL
- Tiêu đề = tên chương trình viết hoa; badge = state (màu).
- `v0` Schedule, `v1` AI (`Not used` xám / `Connected` xanh / `Connecting...` vàng / `Offline` đỏ / `Not configured` xám), `v2` `<rules> rules • R1, R2...` (hoặc `No relays`).
- `k3`/`v3`: khi `STOPPED` và có lý do → `Stop Reason` + lý do (vàng); còn lại `Last Run` + `Today HH:MM` / `Never`.
- Hint `Actions →` hoặc `SELECT` → PROGRAM_ACTIONS; soft/`BACK` → PROGRAMS.

### 3.5 PROGRAM_ACTIONS
- 3 hàng: `Start / Resume Program` (b `OK` xanh nếu đang bật & chưa chạy, `ACTIVE` nếu đang chạy, `--` nếu bị disable), `Stop Program` (b `OK` vàng nếu đang chạy, ngược lại `--`), `Enable Program` / `Disable Program`.
- Chạm hàng hoặc hint `OK: Run` / `SELECT` → post `PROGRAM_START` / `PROGRAM_STOP` / `PROGRAM_TOGGLE_ENABLE` với `prog_selected`.
- Badge = tên chương trình viết hoa. Soft/`BACK` → PROGRAM_DETAIL.

### 3.6 AI_MODULES
- 1 hàng: `Entrance Camera (HuskyLens)` + badge state (`CONNECTED`/`CONNECTING...`/`DISCONNECTED`/`NOT CONFIGURED`).
- Badge `connected/total`; rỗng: `No AI module configured`.
- Chạm hàng / hint `Details →` / `SELECT` → `SelectAi(0)` → AI_DETAIL. Soft/`BACK` → MAIN_MENU.

### 3.7 AI_DETAIL
- Tiêu đề viết hoa, badge = state hoặc `DISABLED`.
- `v0`: `<module> • <iface>` (vd `HuskyLens • UART`); `v1`: function (`Face Recognition`); `v2`: kết quả gần nhất `ID 01 (11:58)` khi Connected, `Waiting for response...` khi Connecting, lỗi (`No response`) khi Offline, `Disabled`/`Not configured`; `v3`: `R1 ON/OFF` (action relay) hoặc `--`.
- Hint `Actions →` / `SELECT` → AI_ACTIONS; soft/`BACK` → AI_MODULES.

### 3.8 AI_ACTIONS
- 4 hàng: `Test Recognition`, `View AI-Relay Rules`, `Reconnect Module`, `Disable Module` / `Enable Module`; badge `4/4`.
- Chạm hàng hoặc hint `OK: Select` / `SELECT`: `AI_TEST` / mở màn động **AI_RULES** / `AI_RECONNECT` / `AI_TOGGLE_ENABLE`.
- `Test Recognition` chỉ đọc kết quả HuskyLens, **không điều khiển relay**. Soft/`BACK` → AI_DETAIL.

### 3.9 RELAY_CONTROL
- 8 thẻ relay (2 cột × 4 hàng): `R1..R8`, tên relay (`Door Lock`, `Alarm Siren`, `Reject Pusher`, `Work Light`, `Fan 1`, `Conveyor`, `Valve A`, `Spare`), switch trạng thái.
- Chạm thân thẻ hoặc `SELECT` → mở **RELAY_DETAILS** cho relay đang chọn (`s_relay_sel`).
- Chạm switch → post `RELAY_MANUAL(ch, trạng thái switch)` trực tiếp (không mở details). Adapter đồng bộ switch từ `snapshot.relay_mask` (có cờ `s_sw_syncing` chống vòng lặp).
- Phím cứng: `UP/DOWN` đổi hàng (vòng), `LEFT/RIGHT` chọn cột 0/1; focus viền xanh dương.
- Badge `x/8 ON`; hint `Schedule →` → RELAY_SCHEDULE (mang `s_relay_sel` theo); soft/`BACK` → MAIN_MENU.

### 3.10 RELAY_DETAILS (màn động thứ 16, dựng bằng LVGL trong adapter)
- `ui_rd_create()` tạo một lần lúc `R_UI_Adapter_Init()`: root 320×240 nền `0x0d1628`, status bar 320×26 (home button, `Relay Details`, `R x/8`, icon Wi-Fi, `AI` + LED, clock), footer 320×26 (soft `← Control`, hint `Pulse →` hoặc toast 2 s), tiêu đề `R<n>  <TÊN RELAY>` + badge trạng thái (`ON` xanh / `OFF` xám / `PULSE` vàng / `SAFE ON|OFF` vàng). Không sửa `screens.c`; trạng thái màn nằm ở `s_rd_active`, `s_rd_channel`, `s_rd_sel`.
- 8 hàng chọn được (y = 46 + 20·i, cao 19 px; focus nền `0x16324f`/viền `0x38bdf8`):
  0. `State`: `ON`/`OFF` (vàng khi đang pulse) — lấy từ `relay_mask` thật sau `R_RELAY_SVC_Process()`.
  1. `Mode`: `MANUAL` (nguồn hiện tại là manual), `AUTO` (Program / Weekly Schedule), `SAFETY` (safe mode toàn cục), `PULSE` (đang chạy pulse).
  2. `Controlled`: `Manual`, `Program: <tên>` (chương trình đang chạy), `Weekly Schedule`, `Pulse timer`, `Safe state`.
  3. `Next action`: `relay_next_action[ch]` (vd `Mon OFF 18:00`), `RTC not set`/`No schedule` xám-vàng; khi pulse: `Auto OFF after pulse`; khi safe mode: `Safe mode active`.
  4. `Safe state`: `ON`/`OFF` — trạng thái safe state cấu hình riêng của relay (`relay_safe_mask`, mặc định OFF).
  5. `Pulse`: preset thời lượng (`500 ms`, `1 s`, `2 s`, `5 s`, `10 s`) hoặc `Pulsing <dur>` khi đang chạy.
  6. `Last action`: `<hành động>  <HH:MM>` (vd `Schedule -> ON  08:00`, `Manual -> ON  --:--`) hoặc `None`.
  7. `Safe mode`: `ACTIVE` (vàng) / `OFF` (xám) — chế độ SAFETY toàn cục.
- **Pulse**: chạm hàng Pulse / hint `Pulse →` / `SELECT` khi chọn hàng 5 → post `RELAY_PULSE(ch, preset)`; engine chỉ nhận khi relay đang OFF và không ở safe mode, gọi `R_RELAY_SVC_PulseChannel(ch, ms)`, ghi `relay_pulse_ms[ch]`, last action `Pulse <dur> -> ON`, event `R<n> <tên>: pulse <dur>`. `R_RELAY_SVC_Process()` tự tắt khi hết giờ; runtime đọc `pulsing_mask` vào `relay_pulse_mask`. `LEFT/RIGHT` ở hàng Pulse đổi preset (post `RELAY_PULSE_DUR`). Relay đang ON → toast `Relay is already ON`; đang safe mode → `Exit safe mode first`.
- **Safe state từng relay**: chạm hàng Safe state / `SELECT` / `LEFT`(OFF)–`RIGHT`(ON) → post `RELAY_SAFE_SET(ch, on|off)` → engine cập nhật `relay_safe_mask`; nếu safe mode đang ACTIVE thì áp dụng ngay ra ngõ ra. Safe state được dùng khi safe mode bật và trước khi restart/factory reset.
- **Safe mode toàn cục**: chạm hàng Safe mode / `SELECT` / `LEFT`(release)–`RIGHT`(apply) → post `SAFETY_SET(0|1)` → `R_APP_Engine_SafetySet()`: bật thì ép mọi kênh theo `relay_safe_mask`, huỷ pulse (`SetMask(..., 0xFF)`), xoá manual latch/override, dừng chương trình đang chạy; tắt thì trả quyền về MANUAL/RULE/SCHEDULE. Trong safe mode: đảo relay manual, pulse, start chương trình đều bị từ chối (`Exit safe mode first`).
- **Phím cứng**: `UP/DOWN` chọn hàng 0..7 (vòng); `LEFT/RIGHT` theo ngữ cảnh hàng (State OFF/ON, Safe state OFF/ON, Pulse giảm/tăng preset, Safe mode release/apply); `SELECT` đảo relay / safe state / chạy pulse / đảo safe mode (các hàng 1,2,3,6 chỉ chọn, không hành động). Chạm hàng tương đương `SELECT`. Footer soft hoặc `BACK` → `RELAY_CONTROL` (giữ relay đang xem); icon home hoặc `FRONT` → `MAIN_MENU`.
- Chưa lưu Flash: safe state, preset pulse và lịch/chương trình đều nằm trong RAM (P6).

### 3.11 RELAY_SCHEDULE (trình soạn lịch tuần)
- 5 hàng trong thẻ `relay_schedule_card`:
  - row 0: `R<relay>-<tên relay>` — chọn relay (vòng 1..8).
  - row 1: `#<slot>` — chọn slot 1..3 (`R_APP_MAX_SCHEDULES`).
  - row 2: 7 ngày `M T W T F S S`, ngày bật là chữ cái, ngày tắt là `-`; khi focus hiện `[M]` quanh ngày đang chọn.
  - row 3: `ON hh:mm → OFF hh:mm`; khi focus hiện bracket quanh field đang chọn `[08]:00 → 18:[00]`.
  - row 4: `ENABLED` (xanh) / `DISABLED` (xám).
- Badge = hành động kế tiếp của relay đang chọn (`Mon ON 08:00` hoặc `RTC not set`/`No schedule` vàng nếu chưa có RTC).
- Chạm thẻ: map tọa độ y thành hàng (biên 30/56/82/108 px trong thẻ): row 0/1 đổi relay/slot; row 2 chạm vào ký tự ngày (chia đều 7 phần ngang nhãn `v2`) để đảo bit ngày; row 3 chạm vào 1 trong 4 phần ngang nhãn `v3` để tăng field đó (giờ +1 mod 24, phút +5 mod 60); row 4 bật/tắt slot.
- Phím cứng: `UP/DOWN` đổi hàng; `LEFT/RIGHT` đổi relay (row 0), slot (row 1), ngày (row 2), field giờ/phút (row 3), bật/tắt (row 4); `SELECT` thực hiện hành động hàng đang chọn (đảo ngày, tăng field, đảo enabled, ...).
- Mọi thay đổi post `SCHEDULE_SET` (`R_APP_SCHED_PACK(relay, slot, field, value)`), engine áp dụng lại ngay và cập nhật `relay_next_action`.
- Hint `Next slot →` chuyển slot kế tiếp; soft/`BACK` → RELAY_CONTROL.

### 3.12 STATUS_SYSTEM
- Badge `READY` xanh / `WARNING` đỏ / `ERROR` đỏ.
- `v0`: tên chương trình đang chạy (xanh) hoặc `None`; `v1`: trạng thái AI; `v2`: `x/8 ON • y warn`; `v3`: `Xd XXh XXm • Vx.y.z` (uptime + firmware).
- Hint `Network →` / `SELECT` → STATUS_NETWORK; soft/`BACK` → MAIN_MENU.

### 3.13 STATUS_NETWORK
- Badge trạng thái Wi-Fi (`CONNECTED`/`CONNECTING...`/`DISCONNECTED`/`NOT CONFIGURED`).
- `v0`: `CONNECTED (-58 dBm)` hoặc trạng thái; `v1`: IP hoặc `--`; `v2`: `ONLINE` xanh / `OFFLINE` xám (Web App); `v3`: `UART OK|...|ERR|-- • USB ON|OFF`.
- Hint `Diag →` / `SELECT` → STATUS_DIAG; soft/`BACK` → STATUS_SYSTEM.

### 3.14 STATUS_DIAG
- **View MAIN**: badge `ALL OK` xanh hoặc `n WARN` đỏ; 3 hàng:
  - `Run System Check` — b `OK`/`ISSUES` (tự chạy self-check các service, cập nhật `last_check_pass`, lỗi RTC/AI/relay).
  - `View Error History` — b = số lỗi hiện có; chạm → HISTORY.
  - `Clear History` — xoá các lỗi đã ACK; runtime báo toast `History cleared`/`Nothing to clear`.
  - Hint `OK: Run` chạy system check; soft/`BACK` → STATUS_NETWORK.
- **View HISTORY**: tiêu đề `ERROR HISTORY`, badge `Page x/y` (3 lỗi/trang); mỗi hàng `E<code> <text>` + `HH:MM` (chưa ACK đỏ/vàng) hoặc `ACK HH:MM` (đã ACK xám); rỗng: `No errors logged`.
  - Chạm hàng hoặc `SELECT` → post `ACK_ERROR(index)`; `LEFT/RIGHT` đổi trang (vòng); hint `Next →` (hoặc `Back →` nếu rỗng) đổi trang/về MAIN; soft (`← Back`)/`BACK` → MAIN.

### 3.15 SETTINGS
- **View LIST** (10 mục, cửa sổ 5 hàng hiển thị, bước 30 px): badge `(sel+1)/10`; `top = clamp(sel-2, 0, 5)`, hàng `i` ở `y = (i-top)*30`.
  - 0 `Scan QR Code →` mở QR_SCREEN.
  - 1 `Language` = `English` → toast `Language: English only`.
  - 2 `Date & Time` = `HH:MM` (hoặc `--:--`) → mở editor.
  - 3 `Network →` mở STATUS_NETWORK.
  - 4 `Display` = `320x240` → toast `Display: 320x240 TFT`.
  - 5 `Device Name` = tên thiết bị → toast `Set name via Web Studio`.
  - 6 `Firmware Update` = phiên bản → toast `OTA not available`.
  - 7 `Device Information →` mở DEVINFO.
  - 8 `Restart Device`, 9 `Factory Reset`: bấm lần 1 đổi b sang `Tap again` màu vàng, cửa sổ 3 s (`lv_tick_get`); bấm lần 2 trong hạn → post `SYSTEM_RESTART` / `FACTORY_RESET` (relay về safe state rồi reset MCU); quá hạn tự huỷ.
  - Soft `← Menu`/`BACK` → MAIN_MENU; hint `OK: Open`/`SELECT` kích hoạt hàng đang chọn; `UP/DOWN` vòng 0..9.
- **View DATETIME** (6 hàng gọn y=0,24,48,72,96,120, cao 22): Year (2000..2099), Month (1..12), Day (theo tháng/năm nhuận), Hour (0..23), Minute (0..59), Save. Khởi tạo từ RTC nếu `rtc_valid`, ngược lại 2026-01-01 00:00. `RIGHT`/`SELECT`/chạm hàng = +1, `LEFT` = −1; Save → `StageDateTime()` + `CMD_RTC_SET` rồi về LIST (runtime toast `Date & time saved`/`RTC write failed`).
- **View DEVINFO** (5 hàng gọn): Firmware, Board, Uptime, Last Reset, MCU UID (`xxxxxxxx..xxxx`); badge = phiên bản FW. Chạm/OK/soft/hint quay về LIST.
- Hint LIST `OK: Open`, DATETIME `OK: +1`, DEVINFO `Back →`; soft đổi thành `← Back` ở hai view con.

### 3.16 QR_SCREEN
- PIN 4 chữ số ngẫu nhiên (xorshift32, seed từ `lv_tick_get()`) hiệu lực 5 phút; badge `PIN xxxx` xanh; hết hạn tự sinh PIN mới.
- `v0`: IP khi Wi-Fi Connected (xanh) hoặc `Not connected`; `v1`: `Scan QR / enter IP` nếu Web App online, ngược lại `Web App not configured`; `v2`: đếm ngược `MM:SS` (vàng khi ≤ 30 s).
- Chưa vẽ ảnh QR (`LV_USE_QRCODE 0`, chưa có HTTP server/Web App) — đây là trạng thái trung thực.
- Hint `New PIN →` / `SELECT` sinh PIN mới; soft/`BACK` → SETTINGS.

### 3.17 AI_RULES (màn động thứ 17, dựng bằng LVGL trong adapter)
- `ui_ar_create()` dùng chung 6 hàng với 2 chế độ: danh sách 8 rule (hiện 6, cuộn theo `s_ar_top`) và editor 6 field (Target / Min count / Relay / Action / Pulse time / Enabled). Không sửa `screens.c`.
- Danh sách: dòng `#<n> ID<id>|ID0|ANY >= <min>` + `R<relay> Pulse <dur>|Follow` (`OFF` tiền tố nếu disabled); xanh khi rule đang MATCH, trắng khi enabled, xám khi disabled. Dòng thông tin hiển thị `Targets/Unknown` từ kết quả HuskyLens thật hoặc trạng thái AI.
- Chạm hàng / `SELECT` mở editor rule đó; `UP/DOWN` chọn rule, `RIGHT` mở editor. Trong editor: `UP/DOWN` chọn field, `LEFT/RIGHT` giảm/tăng (Target xoay `Any → 0 → 1..255 → Any`; Min count 1..32; Relay R1–R8; Action Follow/Pulse; Pulse time preset 500 ms/1/2/3/5/10 s; Enabled ON/OFF); chạm nửa trái/phải hàng để giảm/tăng (hàng Enabled đảo trực tiếp).
- Mọi thay đổi post `AI_RULE_SET` (`R_APP_AI_RULE_PACK(rule, field, value)`); engine áp dụng ngay và cập nhật `ai_rule_active_mask`, `ai_rule_relay_mask`. Soft/`BACK`: editor → danh sách; danh sách → AI_ACTIONS (focus hàng 1). Toast dùng chung thay hint 2 s.

## 4. Ngữ nghĩa Relay / Program / Schedule / AI (engine)

- **Ưu tiên điều khiển relay**: `SAFETY > MANUAL > RULE > SCHEDULE`.
  - Manual ON được latch (`s_manual_on`) cho tới khi người dùng tắt hoặc nguồn ưu tiên cao hơn (SAFETY) tác động.
  - Manual OFF trong khi chương trình/lịch vẫn yêu cầu kênh đó được giữ như override (`s_manual_off`) **chỉ khi** nguồn tự động còn yêu cầu; khi chương trình dừng hoặc cửa sổ lịch hết, override tự nhả (`s_manual_off &= auto_want`).
  - Kênh rảnh giữ nguyên `relay_src` cuối cùng để hiển thị.
  - `R_RELAY_SVC_SetMask()` chỉ được gọi khi mask hiệu dụng đổi, với `update_mask` = các kênh thực sự đổi (hoặc `0xFF` khi vào/thoát safe mode) để không huỷ pulse đang chạy trên kênh khác; nếu ghi lỗi do dwell (bận) engine giữ cờ `s_apply_pending` và retry mỗi tick 5 ms, runtime báo `Relay busy - retrying`; lỗi service chưa mở báo `Relay service not ready`.
- **Safe mode (SAFETY)**: `s_safety_active` buộc mọi kênh theo `relay_safe_mask`; vào safe mode xoá manual latch/override, dừng chương trình đang chạy và huỷ pulse; thoát safe mode áp dụng lại mask MANUAL/RULE/SCHEDULE (lịch vẫn được tính ngầm trong lúc safe mode). `relay_safe_mask` mặc định `0x00` (tất cả OFF), đổi được từng relay trên Relay Details. Trước khi restart/factory reset, runtime ghi `relay_safe_mask` ra ngõ ra (`runtime_apply_safe_outputs()`, cũng là pre-reset callback của `R_SYS_SVC_SoftReset()`).
- **Pulse**: `R_APP_Engine_RelayPulse()` chỉ pulse relay đang OFF (không ở safe mode) qua `R_RELAY_SVC_PulseChannel()`; `R_RELAY_SVC_Process()` tự nhả khi hết giờ. Pulse không đi qua mask arbiter; nếu kênh đang pulse được lệnh manual ON thì `SetMask` chuyển sang ON (huỷ pulse), manual OFF thì `SetChannel(false)` huỷ pulse. `relay_pulse_ms[ch]` lưu preset gần nhất (mặc định 500 ms).
- **Chương trình**: 4 mẫu (Office Mode, Home Security, Night Mode, Machine Access); chỉ 1 chương trình chạy tại một thời điểm; start chương trình khác tự stop chương trình cũ. Chương trình dùng AI không start được khi AI offline (`Cannot start: AI offline`, state STOPPED + reason `AI connection lost`). Khi AI rớt kết nối, runtime tự stop mọi chương trình dùng AI.
- **Lịch tuần**: 3 slot/relay, seed sẵn slot 0 cho R1–R3 (R1 Mon–Fri 08:00–18:00, R2 mỗi ngày 18:00–06:00, R3 Mon–Fri 07:30–17:30); các slot khác mặc định OFF. Cửa sổ qua đêm được hỗ trợ.
- **AI**: 1 module HuskyLens UART (seed). Boot probe sau 600 ms, sau đó 200 ms/lần khi đã kết nối; mất kết nối → lỗi E201 + warning; reconnect thủ công qua AI_ACTIONS. `Test Recognition` chỉ hiển thị kết quả nhận dạng, không ghi relay.
  - Mỗi query cập nhật `ai->detect_count` và `detect_id_count[0..255]` (index 0 = ID 0/unknown, 1..255 = learned ID) từ các `BLOCK` của `R_HUSKY_SVC_Update(QUERY_ALL)`.
  - **AI Rule Engine** (`R_APP_Engine_Tick()` → `engine_evaluate_ai_rules()`): 8 rule `r_ai_rule_t` RAM (seed sẵn: ID 1 → R1 pulse 3 s; ID 0 unknown → R2 follow; các rule 2..7 disabled). WHEN: AI connected + target present; IF: `match_id` (`ANY`/ID 0/1..255) đủ `min_count`; THEN: `FOLLOW` (đóng relay khi còn match, cùng nguồn `RULE` OR với program) hoặc `PULSE` (post `R_RELAY_SVC_PulseChannel()` một lần ở cạnh lên, bỏ qua khi relay đang ON/pulse hoặc safe mode). AI offline/disable làm điều kiện sai → nhả relay follow ngay; rule đổi trạng thái ghi last action `AI Rule -> ON|OFF` và event `AI Rule: ...`.
  - Khi AI rule đang giữ relay, Relay Details hiển thị `Controlled: AI Rule` và `Next action: AI rule active`; ưu tiên vẫn `SAFETY > MANUAL > RULE (program/AI rule) > SCHEDULE`.
- **Chẩn đoán**: self-check kiểm tra service ready, lỗi RTC E100/E101/E102, AI E201; lỗi lưu ring 16 mục trong RAM, ACK từng mục, clear các mục đã ACK.
- **RTC**: đọc 1 s/lần; clock `--:--` và warning nếu chưa set/không thấy DS1307.

## 5. Trạng thái trung thực (chưa làm — P6/P7)

- Wi-Fi CJM410, Web App, ảnh QR thật, Web Studio/HTTP/WS server, lưu Flash, OTA, WDT: hiển thị `NOT CONFIGURED` / `OFFLINE`, toast `OTA not available`, `Set name via Web Studio`; reset/factory reset chỉ khôi phục mặc định RAM.
- Relay Details đã có (màn động thứ 16 dựng trực tiếp bằng LVGL trong adapter); safe state, preset pulse, lịch, chương trình mới lưu RAM, chưa lưu Flash (P6).
- Màn 2.8" đã lên ảnh; touch XPT2046 đã có calibration 4 góc runtime (Settings > Display / Touch, lưu Data Flash `0x08001800`) và footer có vùng chạm trong suốt full-height cho hint/soft. Data Flash đã mở được sau khi sửa HOCO bỏ qua bảo vệ thanh ghi CGC (`PRCR.PRC0`); RTT xác nhận `status=Flash ready - no config`. Việc xác nhận 4 góc, test dot, lưu/reboot calibration và chạm footer trên board thật vẫn đang chờ test (OPEN-009/TEST-HW-003).

## 6. Kiểm chứng build (22/12/2026)

| Cấu hình | Kết quả | text | data | bss | Ghi chú |
|---|---|---|---|---|---|
| `APP_DEMO_APP` | EXIT=0, 0 warning | 361.964 | 240 | 229.244 | LVGL + 15 màn EEZ + Relay Details + AI Rules động + AI rule engine + pulse + safe state + layering qua `R_DISPLAY_SVC` |
| `APP_DEMO_LCDTEST` | EXIT=0, 0 warning | 14.684 | 0 | 7.280 | Không đổi; các file app mới bị gc-sections loại bỏ |

Lệnh build: `make -C "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug" -j8 all`.

Bổ sung lớp hiển thị (21/12/2026): `r_display_service.h/.c` thêm `R_DISPLAY_SVC_BlitRgb565()` (stream RGB565 big-endian, không convert từng pixel) và dùng `R_DISPLAY_SVC_TouchProcess()` cho touch; `ui/core/src/lvgl_port.c` không còn include/gọi trực tiếp `r_ili9341.h`/`r_touch.h`; `r_app_runtime.c` bỏ include trực tiếp `r_rtc.h`/`r_husky.h` (chỉ dùng service header). Kích thước APP tăng 400 B text do `TouchProcess` được link vào.

Sửa lỗi review (22/12/2026): (1) `runtime_weekday()` bọc chỉ số bảng tháng `t[(m - 1U) % 12U]` cho tháng 1–2 (tránh đọc tràn mảng và DOW DS1307 sai); (2) lịch tuần qua đêm tính theo ngày bắt đầu + carry sang ngày kế tiếp, `engine_update_next_actions()` quét ngày −1..+7 để hiện đúng OFF sáng hôm sau và lịch chỉ một ngày/tuần; (3) `engine_apply()` ghi cờ `s_apply_pending` và `R_APP_Engine_Tick()` tự retry mỗi tick khi `R_RELAY_SVC_SetMask()` bận (dwell 50 ms), runtime báo `Relay busy - retrying` thay vì `Relay service not ready`; (4) `R_RELAY_SVC_PulseChannel()` trả `FSP_ERR_IN_USE` nếu kênh đang pulse để không reset timer khi có 2 lệnh trong cùng chu kỳ; (5) lỗi đọc RTC quá ngưỡng xoá luôn `s_rt.rtc_valid`; sửa comment `lvgl_port.h` (`ui_init()` load `SCREEN_ID_HOME`). Build `APP_DEMO_APP`: EXIT=0, 0 warning, **341.200 text / 240 data / 240.992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

Tối ưu mượt UI (22/12/2026): SysTick 1 ms cấp tick LVGL thật, `lvgl_port_delay_ms()` chờ `__WFI()`, runtime đo elapsed thật, flush 320×240 zero-copy fast path (bỏ scale buffer 13,4 KB bss), bảng map X cho panel lớn, `WriteRawStream()` gửi trực tiếp RGB565 wire-order cho panel 2 B/px, mở màn động Relay Details/AI Rules bằng `lv_scr_load()` không fade. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

File mới/đã sửa trong đợt này: `r_app_model.h` (bổ sung toast, cờ, ngữ cảnh AI/program/schedule, `relay_safe_mask`, `safety_active`), `r_app_engine.h/.c` (mới; bổ sung `RelayPulse`, `RelaySafeSet`, `SafetySet`, `SetMask` theo diff), `r_app_runtime.h/.c` (lệnh + xử lý + poll dịch vụ; thêm `RELAY_PULSE`, `RELAY_PULSE_DUR`, `RELAY_SAFE_SET`, `SAFETY_SET`, safe output trước reset), `r_ui_adapter.h/.c` (toàn bộ UI + màn động Relay Details), `r_display_service.h/.c` + `lvgl_port.c` (lớp hiển thị qua service), `Debug/src/applications/src/subdir.mk` (thêm `r_app_engine.o/.d`).

Bổ sung icon set/async scaffold (22/12/2026): `r_ui_icons.c/.h` 14 icon RGB565 16×16/24×24; `r_ui_adapter.c` phủ icon lên nút home statusbar, 6 tile Main Menu (thay `?`) và home/AI của Relay Details/AI Rules, không sửa `screens.c`. Khung async flush gồm `R_ILI9341_WriteRawStreamAsync()`, `R_DISPLAY_SVC_BlitRgb565Async()`, double-buffer + `lv_disp_flush_ready()` trong callback dưới macro `R_ILI9341_ASYNC_ENABLE`/`LVGL_PORT_ASYNC_FLUSH` (mặc định 0, đã compile thử =1 sạch rồi trả 0; fallback blocking nếu DTC chưa nối). Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

Bổ sung PLC rule input/timer/counter (22/12/2026): rule Target trong AI Rules mở rộng ra input X1..X12 (ON/RISE/FALL/OFF), timer 1/2/5/10/30/60 s và counter X edges; runtime poll `R_IOPIN_SVC` thành snapshot `input_*`; engine chạy timer/counter theo elapsed thật. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 / 240 / 229.244**; `APP_DEMO_LCDTEST`: **14.684 / 0 / 7.280**.

Fix clock/SPI cho màn 2.8" ILI9341 (22/12/2026): chuyển CPU từ HOCO 20 MHz lên **PLL 160 MHz** (`bsp_clock_cfg.h` + `configuration.xml`, XTAL 20 ÷2 ×16); ICLK=160, PCLKA=80, PCLKB=10 (giữ baud UART/CJM410/Husky/RS485 & DS1307 I2C), PCLKC=5, PCLKD=20, BCLK=10, FCLK=5; SPI0 `spbr=1, brdv=0` → **20 MHz** (fallback `spbr=2` ~13.3 MHz hoặc `spbr=4` ~8 MHz nếu panel lỗi), touch bit-bang thêm delay 1 µs (`R_TOUCH_CLK_DELAY_US`). Nếu regenerate FSP phải set lại clock/dividers/SPI 20 MHz. Build `APP_DEMO_APP`: **361.964 / 240 / 229.244**; `APP_DEMO_LCDTEST`: **14.684 / 0 / 7.280**. Test thực tế còn chờ: LCDTEST phase ILI9341 đỏ, APP_DEMO_APP, touch 4 góc/calibration.

## 7. Hướng tiếp theo

1. Khi TFT/touch hoạt động: chạy checklist chạm từng màn (đặc biệt 8 hàng của Relay Details, pulse 500 ms/1 s/2 s/5 s/10 s, safe mode ON/OFF, nút home/soft/hint), kiểm tra màu/độ rộng nhãn (đặc biệt `status_diag` lỗi dài, `relay_schedule` badge, `settings` hàng 10 mục, `Next action`/`Last action` của Relay Details).
2. P6: Web Studio + HTTP/WS + lưu Flash (safe state, pulse preset, lịch, chương trình) + rule WHEN-IF-THEN; P7: OTA, WDT, bảo mật PIN.

## Update 2026-12-22 - Dynamic screens 16-18 + PLC editor

- Dynamic screens built directly with LVGL in `src/applications/src/r_ui_adapter.c` (EEZ `screens.c`/`ui.c` untouched):
  - 16: Relay Details (existing).
  - 17: AI Rules / PLC Rules list + 21-field scrolling editor.
  - 18: **Program / Storage** (new, D1-UI-003).
- PLC Rule editor fields (scroll 6 visible rows): Enabled; Target (AI ANY/ID0-255, X1-X12 ON/RISE/FALL/OFF, Timer 1/2/5/10/30/60 s, Counter X1-X12); Min/Preset; Compare (`None > < = >= <=`); Compare val 0-255; Relay; Action Follow/Pulse; Pulse/Time preset; Retentive ON/OFF; AND X1..X12 ON/OFF (12-bit mask).
- List row summary shows target, comparator threshold or `>=min`, AND input count (`&n`), relay and action; active rules green.
- Program/Storage screen shows title badge `SAVED`/`UNSAVED`, storage line `Flash A seq N CRC xxxxxxxx` (or offline/no config), rows: Program edits (UNSAVED*/SAVED), Settings edits, Save Program, Save Settings, Load Config, Storage status. Back returns to Settings row 5.
- Dirty markers: `snapshot.dirty_program` set by rule/schedule/program-enable edits; `snapshot.dirty_settings` set by relay safe state/pulse preset edits; successful Save Program saves all and clears program flag only; Save Settings clears settings flag only; Load clears both.
- Settings row 5 label changed from `Save Config` to `Program / Storage`; row 6 remains `Load Config`.

### 2026-12-22 state machine + AI Rules list fix

- AI Rules list refresh no longer hides rows after populating them (bug fix found during logic review).
- Application state is exposed in snapshot (`app_state`, `app_prev_state`, `app_transition_count`) from `r_app_state_machine.c`.
- Save/load dirty flags and separate Save Program/Save Settings remain as implemented (D1-UI-003).

### 2026-12-22 gap closure - dirty markers

- `*`/UNSAVED markers now shown on Programs list/detail, AI Rules list/editor, Relay Schedule, Relay Details, Settings badge and Program/Storage.
- Program/Storage screen now shows P/S independent slots/sequences (schema v3), non-blocking save status (`SAVING...`), and separate Save Program/Save Settings.
- Self-test results available through Diagnostics System Check `[D1][TEST]`.

### 2026-12-24 - Touch calibration, Display/Touch sub-view, footer hit zones, Data Flash HOCO fix

- Touch calibration runtime (`r_touch.c/.h`): `R_TOUCH_ReadRawCoordinates()` trả cặp raw sau lọc 7 mẫu; `R_TOUCH_CalibrationApply()` giải affine 4 góc (chịu được đổi trục/đảo trục, từ chối mẫu suy biến); lưu record 36 byte (magic `0x4C414354`, version 2, CRC-32) vào Data Flash `0x08001800` (sau vùng slot Program/Settings `0x08000000..0x080017FF`), save có đọc lại so khớp, load kiểm magic/version/CRC, clear xóa block; nếu không có record hoặc lỗi thì dùng công thức legacy trong `r_touch.h`.
- Lớp service: thêm wrapper `R_DISPLAY_SVC_TouchIsPressed/ReadRaw/ReadCoordinates/CalibrationLoad/Apply/Save/Clear/Reset/IsCustom` trong `r_display_service.c/.h`; `r_app_runtime.c` gọi load calibration trước `lvgl_port_init()`; adapter/runtime không còn gọi trực tiếp `R_TOUCH_*`.
- UI Settings > Display / Touch (`UI_SET_DISPLAY`): 5 hàng `Calibrate Touch`, `Reset Calibration`, `Touch Raw`, `Touch Pixel`, `Calibration`; mở overlay LVGL riêng `TOUCH CALIBRATION` với 4 target `(16,16),(303,16),(16,223),(303,223)`, timer 10 ms lấy tối đa 12 burst raw/điểm, chốt khi nhả tay, tự lưu Flash rồi chuyển sang test mode vẽ dot xanh theo toạ độ đã calibrate và hiển thị raw/px; nút Done/Cancel, BACK thoát, FRONT về Main Menu; không sửa `screens.c`.
- Footer taps: `ui_footer_zone()` / `ui_bind_footer_zones()` thêm 2 vùng chạm trong suốt cao 26 px trong footer của tất cả 15 màn EEZ + 3 màn động: trái `x=0..127` = soft/back, phải `x=128..319` = hint/select (Main Menu chỉ có vùng phải). Bao trọn nhãn hint `x=150..312` và soft `x=8..118`, xử lý đúng `Select a function >` và các hint góc phải dưới mà không cần nút vật lý.
- Sửa lỗi storage: `r_storage_flash_hoco_start()` bỏ qua bảo vệ thanh ghi CGC (`R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_CGC)`) trước khi xóa `HOCOCR.HCSTP`, sau đó bật lại; trước đó ghi bị bỏ qua nên `OSCSF.HOCOSF` không bật và `R_STORAGE_FLASH_Open()` báo `HOCO not stable`. RTT boot log xác nhận `[D2][STOR] init: ... status=Flash ready - no config`.
- Build gate 2026-12-24: `APP_DEMO_APP` EXIT=0, 0 warning, **387.192 text / 248 data / 243.964 bss**; `APP_DEMO_LCDTEST` EXIT=0, 0 warning, **14.756 text / 0 data / 7.296 bss**; selector trả về `APP_DEMO_LCDTEST`. Bản APP 387.140 (cùng tính năng người dùng, trước khi bọc wrapper service) đã flash và RTT xác nhận Flash ready; bản 387.192 chưa flash lại được vì J-Link rơi khỏi USB lúc flash cuối. Cần test trên board: calibration 4 góc + test dot + reset + reboot load + chạm footer các màn.
