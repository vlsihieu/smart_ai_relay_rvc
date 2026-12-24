# Kịch bản hoàn thiện UI Smart AI Relay (theo NOTE PDF)

| Mục | Giá trị |
|---|---|
| Tài liệu tham chiếu | `NOTE (1) (1).pdf` (23 trang) - UI + hành vi Smart AI Relay + Web Studio |
| Ngày lập | 20/12/2026 |
| Trạng thái code | As-built: driver đã review/fix, LVGL + EEZ UI tĩnh đã build; **P0–P5 (UI nghiệp vụ) đã code**: runtime 5 ms + engine relay/program/schedule/AI/RTC + adapter đầy đủ 15 màn EEZ + màn động Relay Details (LVGL, không sửa `screens.c`) + pulse + safe state (chạm + 7 phím cứng, toast, cài đặt, chẩn đoán, QR PIN). Xem `docs/SMART_AI_RELAY_UI_SCENARIO.md` |
| Liên quan | `docs/modules/10-ui-lvgl-eez.md`, `docs/SAD.md`, `docs/PLC_DESIGN.md` (kế hoạch cũ, mô hình PLC step khác PDF), `docs/modules/04-display-ili9341.md` |

> Mục tiêu: từ 15 màn EEZ tĩnh hiện tại → UI hoạt động thật theo NOTE: Home / Program / AI / Relay Control / Status / Settings, nối đầy đủ driver qua service layer, rồi mở đường cho Web Studio (WHEN-IF-THEN), lưu Flash, upload/rollback, OTA.

---

## 0. Kết luận audit hiện trạng

### 0.1 Đã tích hợp driver vào UI chưa?

| Hạng mục | Hiện trạng | Bằng chứng |
|---|---|---|
| LCD + touch → LVGL | **Đã tích hợp** (qua `R_DISPLAY_SVC`) | `src/ui/core/src/lvgl_port.c` gọi `R_DISPLAY_SVC_BlitRgb565`, `R_DISPLAY_SVC_TouchProcess`; `src/applications/src/r_demo_ui.c` gọi `R_DISPLAY_SVC_Init()` → `lvgl_port_init()` → `lvgl_port_handler(5)` |
| Driver khác → UI | **Chưa** | Trong `src/ui/**` (trừ LVGL third-party) không có lời gọi `R_RELAY_SVC_*`, `R_RTC_SVC_*`, `R_HUSKY_SVC_*`, `R_CJM410_SVC_*`, `R_IOPIN_SVC_*`, `R_BTN_SVC_*`, `R_SYS_SVC_*`, `R_APP_*` nào |
| Sự kiện chạm | **Chưa** | `screens.c` có **0** `lv_obj_add_event_cb`, **0** `LV_OBJ_FLAG_CLICKABLE`; chỉ có 8 `lv_switch` (relay control) không ai đọc |
| Dữ liệu động | **Chưa** | Toàn bộ label dùng `lv_label_set_text_static(obj, "...mẫu...")`; `ui_tick()` và mọi `tick_screen_*()` đều rỗng |
| Nút cảm ứng/bàn phím | Chưa nối | `r_demo_ui.c` chỉ tự chuyển màn mỗi 4 s (`R_DEMO_UI_SCREEN_MS = 4000`), không đọc `R_BTN_SVC_*` |
| App layer | Scaffold chưa dùng | `r_app_controller.c`, `r_app_state_machine.c` = **0 byte**; `r_app_display/relay/camera/wifi/rtc/iopin/...` là wrapper mẫu, UI không include; `hal_entry.c` chỉ gọi `R_APP_Main()` chọn 1 demo |
| Demo đang chọn | `APP_DEMO_SELECT = APP_DEMO_LCDTEST` | `src/applications/inc/r_app_config.h`; ELF hiện tại 14.684 text / 0 data / 7.280 bss (chưa gồm UI/LVGL do gc-sections) |
| Build UI | Có | `Debug/src/ui/core/src/subdir.mk` build `images.c, lvgl_port.c, screens.c, styles.c, ui.c`; LVGL 8.3.11 ở `src/third_party/lvgl/`; chú ý `src/ui/screens/**` (`r_ui_*.c`) là code cũ đã comment hết, không dùng |

**Tóm tắt:** EEZ UI đã hiển thị được (khi chọn `APP_DEMO_UI=10`) nhưng là **vỏ tĩnh**. Chỉ có driver màn hình/cảm ứng được nối vào LVGL; toàn bộ logic nghiệp vụ (relay, RTC, Wi-Fi, AI camera, IO, nút, system) chưa được UI gọi hay hiển thị.

### 0.2 Logic có theo file NOTE không?

**Nội dung màn hình: bám theo mẫu trong NOTE (khoảng 70%), nhưng logic: chưa có gì.**

Đã khớp với NOTE (dạng text mẫu):
- 15 màn: MAIN_MENU (6 tile), HOME (`SYSTEM OVERVIEW`, 5 dòng), PROGRAMS (Office Mode / Home Security / Night Mode / Machine Access), PROGRAM_DETAIL, PROGRAM_ACTIONS, AI_MODULES (Entrance Camera - HuskyLens), AI_DETAIL, AI_ACTIONS, RELAY_CONTROL (8 relay: Door Lock, Alarm Siren, Reject Pusher, Work Light, Fan 1, Conveyor, Valve A, Spare), RELAY_SCHEDULE, STATUS_SYSTEM, STATUS_NETWORK (`CONNECTIONS`), STATUS_DIAG, SETTINGS (10 mục), QR_SCREEN (`PIN 4829`, `04:59`, `192.168.1.50`).

Chưa khớp / còn thiếu so với NOTE:

| Nhóm | NOTE yêu cầu | Code hiện tại |
|---|---|---|
| Relay Control trang 3/3 | `RELAY DETAILS`: State, Mode, Controlled, Next action, Safe state, Pulse, Last action, Safe mode | **Đã có** dạng màn động thứ 16 dựng trực tiếp bằng LVGL trong `r_ui_adapter.c` (không sửa `screens.c`); pulse + safe state từng relay + safe mode toàn cục hoạt động qua engine/runtime |
| Trạng thái chương trình | RUNNING/READY/STOPPED/DISABLED/ERROR + màu; rỗng: "No program configured / Scan QR..." | Chỉ 4 item tĩnh, không đổi màu, không có empty state, không chọn được |
| Program Details | Name, Status, Schedule, AI, Rules, Relays, Last run + biến thể AI mất kết nối (STOPPED, Disconnected, Reason) | Chỉ 4 dòng tĩnh (`Schedule, AI Status, Rules/Relays, Last run`), không có Name/Status riêng, không có Reason |
| AI | Empty state; Offline + "Error: No response"; Test Recognition **không kích relay**; View Rules; Reconnect; Disable | 3 màn tĩnh, không có hành động, không có trạng thái offline/empty |
| Weekly Schedule | Chọn relay 1–8, chọn ngày kiểu báo thức, đặt ON/OFF, ENABLED/DISABLED, 2–3 lịch/relay | Chỉ hiển thị 1 lịch tĩnh, không edit |
| Relay source | Manual / Weekly Schedule / Program / AI Rule / Web App; ưu tiên `Safety/Error → Manual → AI Rule/Program → Weekly Schedule`; Safe state từng relay | **Đã có** arbiter SAFETY > MANUAL > RULE > SCHEDULE, `relay_src`, `relay_safe_mask`, `safety_active`; nguồn AI Rule/Web App và lưu Flash vẫn thuộc P6 |
| Status | System (có dòng System), Connections (Signal riêng, USB riêng, chú giải màu), Diagnostics (bình thường + lỗi E201, Last check, Last error, Recheck/Acknowledge) | Thiếu một số dòng; Diagnostics chỉ có 3 dòng hành động tĩnh, không có lỗi/lịch sử |
| Settings | 9 mục còn lại đều mở được (Language, Date & Time, Network, Display, Device Name, Firmware Update, Device Information, Restart, Factory Reset) | Chỉ có màn QR; 9 mục kia không có màn con/hành vi |
| QR | QR động theo IP/PIN, PIN hết hạn 2–5 phút | Chỉ label tĩnh, không có ảnh QR (`images[1]={0}`, `LV_USE_QRCODE=0`) |
| Web App | Smart AI Relay Studio: WHEN–IF–THEN kéo–thả, Validate/Simulate, Upload/Download, Online Monitor, Error List, backup/rollback, OTA, AP mode/PIN | **Chưa có** trên firmware: chưa có HTTP/WebSocket server, rule engine, lưu Flash, OTA, WDT. Chỉ có driver AT CJM410 + service SoftAP/TCP cơ bản |
| Nguồn tài liệu | NOTE là spec UI/hành vi "Smart AI Relay" | `docs/PLC_DESIGN.md` là kế hoạch cũ theo mô hình PLC step (`plc_engine`) - **khác mô hình** WHEN-IF-THEN + Web Studio của NOTE; nên dùng tài liệu này làm kế hoạch mới |

---

## 1. Kiến trúc đích

```
┌──────────────────────────── UI (LVGL 8.3 + EEZ screens, giữ nguyên screens.c) ───────────────────────────┐
│  src/ui/core/**            (EEZ export: 15 màn + object toàn cục `objects`)                               │
│  r_ui_adapter.c  (MỚI)     - nghe sự kiện chạm/switch/nút vật lý → gửi lệnh                                    │
│                            - refresh 200 ms: snapshot → label/màu/switch/visibility                        │
│  r_ui_extra.c    (MỚI)     - màn động bổ sung: Relay Details, Settings sub-pages, dialog xác nhận         │
└───────────────────────────────────────────────────────────────────────────────────────────────────────────┘
                    │ lệnh (r_app_cmd_t)                         ▲ snapshot (r_app_snapshot_t, read-only)
                    ▼                                             │
┌──────────────────────────── APP / RUNTIME (bare-metal, 1 vòng lặp 5 ms) ──────────────────────────────────┐
│  r_app_runtime.c (MỚI)  - init service theo thứ tự ưu tiên, vòng lặp 5 ms, lịch refresh, idle hook        │
│  r_app_model.h   (MỚI)  - snapshot + enum + bảng relay/program/AI/schedule/lỗi                              │
│  r_app_store.c   (MỚI)  - cấu hình hiện hành (RAM) + lưu/đọc Flash + backup/rollback (phase 6)             │
│  r_app_engine.c  (MỚI)  - Rule Engine (WHEN-IF-THEN) + Weekly Schedule + ưu tiên nguồn relay + safe state  │
│  r_app_web.c     (MỚI)  - Web API/WebSocket + auth PIN (phase 6)                                            │
└───────────────────────────────────────────────────────────────────────────────────────────────────────────┘
                    │ R_*_SVC_* (service layer hiện có)
                    ▼
   R_RELAY_SVC · R_RTC_SVC · R_HUSKY_SVC · R_CJM410_SVC · R_IOPIN_SVC · R_BTN_SVC · R_SYS_SVC · R_USB_SVC · R_RS485_SVC
                    │
                    ▼
   driver → FSP → hardware (8 relay, DS1307, HuskyLens, CJM410, XPT2046, ILI9341, ...)
```

Nguyên tắc:
1. **Không sửa `screens.c`/`screens.h`** (EEZ sinh lại sẽ mất). Mọi binding nằm ở adapter qua `objects.*` toàn cục.
2. UI **không gọi driver trực tiếp**; chỉ đọc snapshot và gửi command. Runtime quyết định thực thi (kiểm tra ưu tiên/safe state).
3. Một nguồn dữ liệu duy nhất: service → runtime cập nhật `r_app_snapshot_t` → adapter vẽ.
4. Cooperative, không RTOS: giữ vòng lặp 5 ms; refresh text 200 ms, đồng hồ 1 s/lần, cập nhật ngay khi có command/touch.
5. Giữ `APP_DEMO_SELECT = APP_DEMO_LCDTEST` trong lúc phát triển; thêm `APP_DEMO_APP = 12` cho firmware hoàn chỉnh; không copy `src` sang project download.

---

## 2. Data model (`src/applications/inc/r_app_model.h`)

```c
/* Thứ tự ưu tiên nguồn điều khiển relay (số nhỏ = ưu tiên cao). */
typedef enum {
    R_SRC_SAFETY = 0,   /* fault / safe state / stop khẩn cấp */
    R_SRC_MANUAL,       /* người dùng: UI Relay Control, nút vật lý, Web App manual */
    R_SRC_RULE,         /* AI Rule + Program (WHEN-IF-THEN) */
    R_SRC_SCHEDULE,     /* Weekly Schedule */
    R_SRC_COUNT
} r_src_t;

typedef enum { PGM_UNCONFIGURED, PGM_READY, PGM_RUNNING, PGM_STOPPED, PGM_DISABLED, PGM_ERROR } r_pgm_state_t;
typedef enum { AI_NOT_CONFIGURED, AI_OFFLINE, AI_CONNECTING, AI_CONNECTED } r_ai_state_t;
typedef enum { NET_NOT_CONFIGURED, NET_DISCONNECTED, NET_CONNECTING, NET_CONNECTED } r_net_state_t;
typedef enum { SYS_READY, SYS_WARNING, SYS_ERROR } r_sys_state_t;

#define R_MAX_PROGRAMS      20u   /* giới hạn NOTE: 20-50, chốt 20 cho RAM/Flash nội */
#define R_MAX_BLOCKS        20u   /* block / chương trình */
#define R_MAX_SCHEDULES     3u    /* lịch / relay */
#define R_MAX_AI_MODULES    4u
#define R_ERR_LOG_SIZE      16u
#define R_NAME_LEN          24u

typedef struct { uint8_t days_mask; uint8_t on_h, on_m, off_h, off_m; bool enabled; } r_schedule_t; /* days_mask: bit0=Mon .. bit6=Sun */
typedef struct {
    char           name[R_NAME_LEN];
    r_pgm_state_t  state;
    bool           uses_ai, enabled;
    uint8_t        relay_mask, rule_count;
    char           schedule_text[24];   /* "Mon-Fri 08:00-18:00" */
    char           last_run_text[16];   /* "Today 08:00" */
    char           reason[32];          /* "AI connection lost" khi lỗi */
} r_program_info_t;
typedef struct {
    char          name[R_NAME_LEN];     /* "Entrance Camera" */
    char          module[16];           /* "HuskyLens" */
    char          iface[8];             /* "UART" */
    r_ai_state_t  state;
    bool          enabled;
    char          function[24];         /* "Face Recognition" */
    char          last_result[24];      /* "Tim / ID 01" */
    char          last_detect[8];       /* "11:58" */
    uint8_t       action_relay;         /* 0..7, 0xFF = none */
    char          error[24];            /* "No response" */
} r_ai_info_t;
typedef struct {
    uint8_t       code;                 /* 201 = E201 ... */
    char          text[32];             /* "AI connection lost" */
    char          time[8];              /* "11:58" */
    char          action[32];           /* "Check UART cable" */
    bool          acknowledged;
} r_err_entry_t;

typedef struct {
    /* system */
    r_sys_state_t sys_state; uint32_t uptime_s; char fw_version[12];
    uint8_t       warning_count;
    /* clock */
    bool          rtc_valid; uint8_t hour, minute, second;
    /* relay */
    uint8_t       relay_mask;                 /* trạng thái thực từ R_RELAY_SVC_GetMask() */
    r_src_t       relay_src[8];               /* nguồn đang điều khiển từng relay */
    bool          relay_pulse[8];
    uint8_t       relay_safe_mask;
    char          relay_name[8][R_NAME_LEN];  /* "Door Lock"... từ cấu hình, mặc định như NOTE */
    char          relay_last_action[8][40];   /* "Schedule -> R1 ON" */
    char          relay_last_time[8][8];      /* "08:00" */
    char          relay_next_action[8][24];   /* "OFF at 18:00" */
    /* schedules */
    r_schedule_t  schedule[8][R_MAX_SCHEDULES];
    /* chương trình */
    r_program_info_t prog[R_MAX_PROGRAMS]; uint8_t prog_count, prog_selected, prog_running;
    /* AI */
    r_ai_info_t   ai[R_MAX_AI_MODULES]; uint8_t ai_count;
    /* network */
    r_net_state_t wifi_state; int8_t wifi_rssi_dbm; char ip[16];
    bool          webapp_online, usb_connected;
    /* chẩn đoán */
    r_err_entry_t errors[R_ERR_LOG_SIZE]; uint8_t error_count;
    bool          last_check_pass;
    char          last_error[32];
    /* sự kiện gần nhất cho Home */
    char          last_event[48]; char last_event_time[8];
} r_app_snapshot_t;
```

Ghi chú: các trường `char[]` cố định để không dùng malloc; kích thước ước tính < 4 KB cho snapshot, an toàn RAM (512 KB).

---

## 3. Ma trận màn hình ↔ dữ liệu / hành vi (theo NOTE)

Ký hiệu: `T` = text label, `C` = màu/nền, `V` = ẩn/hiện, `S` = switch, `E` = sự kiện chạm.

| Màn (screen ID) | Binding từ snapshot | Hành vi (command) |
|---|---|---|
| MAIN_MENU (1) | `m_title,m_relay_cnt,m_wifi,m_ai,m_ai_led,m_clock,m_soft`; màu LED AI/WiFi; `m_soft` = "SAR-000128 • Ready/Warning" | `E`: 6 tile → `loadScreen` HOME/PROGRAMS/AI_MODULES/RELAY_CONTROL/STATUS_SYSTEM/SETTINGS |
| HOME (2) | `home_pbadge` + `home_k3/v3` (Network) + `home_v0..v4`; chế độ thường `SYSTEM OVERVIEW`/`READY` xanh; cảnh báo `SYSTEM WARNING`/đỏ, Program STOPPED, AI Disconnected, Relays 0/8, Last event "AI connection lost" | `E`: `home_soft` (← Menu) → MAIN_MENU; `home_btn_home` → MAIN_MENU |
| PROGRAMS (3) | 4 item `_a/_b`: tên + trạng thái; màu theo state (RUNNING xanh, READY trắng, STOPPED vàng, DISABLED xám, ERROR đỏ); empty state khi `prog_count==0` ("No program configured / Scan QR code...") | `E` item: chọn + mở PROGRAM_DETAIL (hoặc chọn rồi OK); `soft` → MAIN_MENU; `hint` → chi tiết; highlight item đang chọn |
| PROGRAM_DETAIL (4) | `ptitle`=tên; `pbadge` + màu = state; `k0..v3` = Schedule / AI Status / Rules + Relays / Last run; khi AI offline: thêm `Reason: AI connection lost` (dùng `k3/v3` hoặc label động) | `E`: `soft` → PROGRAMS; `hint` → PROGRAM_ACTIONS; back → list |
| PROGRAM_ACTIONS (5) | `item0..2`: Start/Resume (đổi thành Pause khi RUNNING), Stop, Enable/Disable | `E` OK: gửi `CMD_PROG_START/STOP/TOGGLE_ENABLE(prog_selected)`; cập nhật badge/hint |
| AI_MODULES (6) | `item0_a/b` = "Entrance Camera (HuskyLens)" + CONNECTED/OFFLINE; màu; empty state khi `ai_count==0` | `E`: item → AI_DETAIL; `soft` → MAIN_MENU |
| AI_DETAIL (7) | `ptitle` = tên; `pbadge` = CONNECTED/OFFLINE + màu; `k0..v3` = Hardware/Port, Function, Last Result + time, Action; offline thêm `Error: No response` | `E`: `soft` → AI_MODULES; `hint` → AI_ACTIONS |
| AI_ACTIONS (8) | `item0..3`: Test Recognition, View AI-Relay Rules, Reconnect Module, Disable/Enable Module | `E` OK: `CMD_AI_TEST` (chỉ query, **không đóng relay**), `CMD_AI_VIEW_RULES` (màn/overlay danh sách rule), `CMD_AI_RECONNECT` (re-init/Update), `CMD_AI_DISABLE` |
| RELAY_CONTROL (9) | 8 card `_n/_d` (tên relay lấy từ cấu hình), `relay_sw0..7` = bit `relay_mask`; màu card theo ON/OFF + nguồn (AUTO/MANUAL) | `E` `LV_EVENT_VALUE_CHANGED` trên `relay_swN`: `CMD_RELAY_MANUAL(n, checked)`; refresh lại switch theo snapshot thực (nếu bị reject thì revert) |
| RELAY_SCHEDULE (10) | `v0` = "R1 - Door Lock"; `v1` = slot #; `v2` = "MTWTF--"; `v3` = "08:00 → 18:00"; `v4` = ENABLED/DISABLED + màu | `E`: chọn relay (item/‹›), chọn slot, chọn ngày (toggle 7 nút), sửa giờ ON/OFF (nút +/- hoặc keypad), toggle ENABLED; `soft` → Relay Control; `hint` → Relay Details |
| **RELAY_DETAILS (MỚI, 16)** | `v`: Relay, State, Mode (AUTO/MANUAL), Controlled (Manual/Schedule/Program/AI Rule/Web App), Next action, Safe state, Pulse, Last action + time | `E`: `soft` → Schedule; `hint` → Relay Control; đổi Safe state / Pulse (nếu cho phép) |
| STATUS_SYSTEM (11) | `pbadge` + màu = READY/WARNING/ERROR; `k0..v3` = System, Program, AI, Relays, Warnings, Uptime, Firmware (cần bổ sung dòng hoặc gộp khéo) | `E`: `soft` → MAIN_MENU; `hint` → STATUS_NETWORK |
| STATUS_NETWORK (12) | `k0..v3`: Wi-Fi + màu, Signal (dBm), IP, Web App, AI Module + Interface, USB | `E`: `soft` → STATUS_SYSTEM; `hint` → STATUS_DIAG |
| STATUS_DIAG (13) | Bình thường: "No active errors", Last check PASS, Last error None; khi lỗi: active warnings, E201 + text + time + action, list item đổi thành Recheck/Acknowledge/View History | `E`: Run System Check → chạy self-test các service; Acknowledge → đánh dấu lỗi; Clear History → xoá ring buffer |
| SETTINGS (14) | 10 item; `pbadge` = 1/10 (hoặc số mục hiện có) | `E`: Scan QR → QR_SCREEN; các mục khác → màn con tương ứng (phase 5) |
| QR_SCREEN (15) | IP hiện tại, PIN ngẫu nhiên (6 số), đếm ngược hết hạn (2–5 phút), ảnh QR (LVGL qrcode hoặc canvas) | `E`: `soft` → SETTINGS; hết PIN → tự sinh PIN mới + QR mới |
| **SETTINGS_*** (MỚI) | Language, Date & Time (RTC), Network (Wi-Fi AP/STA), Display (brightness/rotation nếu HW cho phép), Device Name, Firmware Update, Device Information, Restart confirm, Factory Reset confirm | `E`: lưu cấu hình / `R_RTC_SVC_SetDateTime` / `R_SYS_SVC_SoftReset` / reset store |
| **WEB_STUDIO** | Phần mềm web chạy trên điện thoại/laptop (không phải màn TFT) - giai đoạn 6-7 | Ngoài phạm vi firmware UI |

**Font/language:** text mẫu đang là tiếng Anh; font Montserrat **không có dấu tiếng Việt**. Nếu UI cần tiếng Việt phải tạo font subset (Roboto/Be Vietnam Pro) và thay trong EEZ; nếu giữ tiếng Anh như NOTE thì không cần.

---

## 4. Kịch bản code theo giai đoạn

Ước lượng: UI firmware (P1–P5) ≈ 8–11 ngày công; Web App + engine + Flash/OTA (P6–P7) ≈ 8–13 ngày công nữa. Mỗi phase đều build được và test được độc lập.

### Phase 0 - Chuẩn bị (0.5 ngày)

Việc làm:
1. Thêm `APP_DEMO_APP 12` vào `src/applications/inc/r_app_config.h`, thêm nhánh vào `R_APP_Main()` (`r_app_main.c`) và prototype `R_DEMO_App_Run()` trong `r_demo.h`. **Giữ nguyên `APP_DEMO_SELECT = APP_DEMO_LCDTEST`.**
2. Tạo file mới:
   - `src/applications/inc/r_app_model.h`
   - `src/applications/inc/r_app_runtime.h`, `src/applications/src/r_app_runtime.c`
   - `src/applications/inc/r_ui_adapter.h`, `src/applications/src/r_ui_adapter.c`
   - `src/applications/src/r_demo_app.c` (chứa `R_DEMO_App_Run()`)
3. Cập nhật `Debug/src/applications/src/subdir.mk` thêm 4 object mới (theo đúng mẫu e2studio); nếu e2studio regenerate makefile thì thêm lại (ghi chú như `lvgl_eez.mk` cũ). Có thể tách `Debug/r_app.mk` + `-include r_app.mk` trong `Debug/makefile` để đỡ bị ghi đè.
4. Chốt: thứ tự init service, chu kỳ refresh, ai sở hữu touch (LVGL).

Tiêu chí: build `make -C Debug -j8 all` pass; `APP_DEMO_APP` biên dịch được (riêng khi đổi selector); ELF LCDTEST không đổi.

### Phase 1 - Model + Runtime + Adapter khung, bind statusbar/clock (1–1.5 ngày)

File: `r_app_runtime.c`, `r_ui_adapter.c`, `r_demo_app.c`.

`r_demo_app.c`:
```c
void R_DEMO_App_Run(void)
{
    (void) R_APP_Runtime_Init();        /* display + LVGL trước, service sau */
    for (;;)
    {
        R_APP_Runtime_Loop5ms();        /* poll services + engine + lvgl_port_handler(5) */
        R_BSP_SoftwareDelay(5U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
```

`r_app_runtime.c` (khung):
```c
static uint32_t s_now_ms;

fsp_err_t R_APP_Runtime_Init(void)
{
    /* 1. Hiển thị trước để màn hình lên sớm (như backup hal_entry_bringup_all.c.bak) */
    if (FSP_SUCCESS != R_DISPLAY_SVC_Init()) { return FSP_ERR_NOT_OPEN; }
    lvgl_port_init();
    lvgl_port_handler(5U);

    /* 2. Service: từng cái độc lập, lỗi thì ghi warning chứ không halt */
    (void) R_SYS_SVC_Init();
    (void) R_RELAY_SVC_Init();
    (void) R_BTN_SVC_Init();
    (void) R_RTC_SVC_Init();
    (void) R_CAMERA_APP_Init();  /* R_HUSKY_SVC_Init() - xem phase 4 */
    /* Wi-Fi: khởi tạo sau cùng vì AT boot lâu; idle_hook phải pump LVGL/USB/RS485 */
    /* (void) R_CJM410_SVC_Init(app_idle_hook); */
    R_UI_Adapter_Init();
    return FSP_SUCCESS;
}

void R_APP_Runtime_Loop5ms(void)
{
    r_btn_svc_output_t btn = {0};
    r_relay_svc_status_t relay = {0};
    static uint32_t last_ui_ms;

    s_now_ms += 5U;
    (void) R_BTN_SVC_Process(5U, &btn);       /* nút vật lý (nếu có) */
    (void) R_RELAY_SVC_Process(5U, &relay);   /* bắt buộc để pulse/anti-chatter chạy */
    (void) R_SYS_SVC_Process(5U, &sys_status);
    s_app.btn_actions = btn.actions;

    /* service khác: RTC đọc mỗi 1 s; Husky mỗi 200 ms; Wi-Fi poll line; ... */

    lvgl_port_handler(5U);                    /* LVGL sở hữu touch */
    if ((s_now_ms - last_ui_ms) >= 200U)
    {
        last_ui_ms = s_now_ms;
        R_UI_Adapter_Refresh();
    }
}
```

`r_ui_adapter.c` - helper cập nhật label không churn heap:
```c
static char s_txt[64];                 /* buffer tĩnh dùng chung khi format xong copy ngay */
static void ui_set_text(lv_obj_t * lbl, char const * txt)
{
    if (NULL == lbl) { return; }
    if (0 != strcmp(lv_label_get_text(lbl), txt)) { lv_label_set_text(lbl, txt); }
}
```
> Lưu ý: **không** truyền con trỏ buffer tạm vào `lv_label_set_text_static` (LVGL không copy). Dùng `lv_label_set_text` (copy) và chỉ gọi khi text đổi; hoặc buffer tĩnh riêng cho từng label. Tránh gọi mỗi 200 ms cho label không đổi.

Bind statusbar dùng chung cho 15 màn: mỗi màn có prefix khác nhau (`m_`, `home_`, `programs_`, ...), nên tạo bảng con trỏ:
```c
typedef struct { lv_obj_t * relay, * wifi, * ai, * ai_led, * clock; } sb_ptrs_t;
static sb_ptrs_t s_sb[] = {
    { objects.m_relay_cnt, objects.m_wifi, objects.m_ai, objects.m_ai_led, objects.m_clock },
    { objects.home_relay_cnt, objects.home_wifi, objects.home_ai, objects.home_ai_led, objects.home_clock },
    /* ... 13 màn còn lại ... */
};
```
Màu trạng thái (dùng lại palette trong screens.c): xanh `0x10b981`/`0x22c55e`, vàng `0xf59e0b`, đỏ `0xef4444`, xám `0x64748b`, trắng `0xf1f5f9`.

Tiêu chí nghiệm thu (đã điều chỉnh theo phạm vi P1 thực tế):
- Build `APP_DEMO_APP` pass (link kèm LVGL + UI), build mặc định `APP_DEMO_LCDTEST` giữ nguyên ELF (14.684 text / 0 data / 7.280 bss). Với APP: 291.900 text / 236 data / 239.692 bss (nguồn: `Debug/spi_ek_ra6m5_ep.elf`).
- Lên màn HOME sau ~1–2 s; statusbar 15 màn đổi `R x/8` theo `R_RELAY_SVC_Process()`; đồng hồ `HH:MM` đổi theo RTC DS1307 (mỗi giây đọc 1 lần).
- RTC lỗi/không có module hoặc chưa set giờ → clock `--:--`, Home `SYSTEM WARNING` + badge `WARNING` đỏ, Main Menu footer `SAR-000128 • Warning`, Diagnostics có E100/E101; RTC đọc lại được thì tự xoá cảnh báo.
- Chưa làm trong P1 (đúng kế hoạch P4/P5): camera HuskyLens, Wi-Fi CJM410 → AI/Wi-Fi hiển thị `Not configured` (LED/icon xám) cho tới khi P4/P5 cập nhật snapshot.

> **Đã thực hiện (20/12/2026):** `r_app_model.h`, `r_app_runtime.h/.c`, `r_ui_adapter.h/.c`, `r_demo_app.c`; `r_app_config.h` thêm `APP_DEMO_APP 12`; `r_app_main.c` + `r_demo.h` thêm nhánh `R_DEMO_App_Run()`; `Debug/src/applications/src/subdir.mk` thêm 3 object (`r_app_runtime`, `r_demo_app`, `r_ui_adapter`).
> Lưu ý triển khai: `R_APP_Runtime_Init()` trả `bool` (không phụ thuộc FSP trong header), snapshot là biến tĩnh `s_snap` (4.912 byte), `s_rt` 96 byte, bảng statusbar `s_sb` 240 byte; adapter chỉ gọi `lv_label_set_text`/style khi giá trị khác (so sánh `.full` cho màu) để tránh churn heap. Chọn màn mới là P2 (hiện `ui_init()` load HOME, không có sự kiện chạm).

> **Đã thực hiện tiếp P2–P5 (20/12/2026):** viết lại `r_ui_adapter.c` cho toàn bộ 15 màn (điều hướng chạm + phím cứng, chọn hàng, toast 2 s màu vàng thay hint, settings 10 mục cửa sổ 5 hàng + editor Date & Time + Device Info + xác nhận 2 lần, Diagnostics main/history phân trang + ACK, Relay Schedule editor 5 hàng, QR PIN 5 phút); thêm `r_app_engine.c/.h` (ưu tiên SAFETY > MANUAL > RULE > SCHEDULE, manual latch/override, 4 chương trình mẫu, 3 slot lịch/relay, next action) và mở rộng `r_app_runtime.c/.h` (hàng đợi lệnh, AI poll/reconnect, self-check, error log E100/E101/E102/E201, RTC set, restart/factory reset). Build `APP_DEMO_APP`: EXIT=0, 0 warning, **333.384 text / 240 data / 240.880 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**. Kịch bản chi tiết từng màn: `docs/SMART_AI_RELAY_UI_SCENARIO.md`. P6–P7 (Web Studio/HTTP/Flash/OTA/WDT) vẫn để sau.

> **Đã thực hiện tiếp Relay Details + pulse + safe state (20/12/2026):** thêm màn động thứ 16 `RELAY_DETAILS` dựng trực tiếp bằng LVGL trong `r_ui_adapter.c` (`ui_rd_create`, không sửa `screens.c`): status bar/footer theo palette EEZ, 8 hàng State / Mode / Controlled / Next action / Safe state / Pulse / Last action / Safe mode, điều hướng chạm + phím cứng, toast dùng chung; Relay Control đổi thân thẻ/`SELECT` → mở Relay Details (switch trên thẻ vẫn bật/tắt trực tiếp, hint `Schedule →` giữ nguyên). Bổ sung model `relay_safe_mask`, `safety_active`; engine `R_APP_Engine_RelayPulse`, `RelaySafeSet`, `SafetySet` và ghi `R_RELAY_SVC_SetMask()` theo diff kênh (không huỷ pulse kênh khác); runtime lệnh `RELAY_PULSE`, `RELAY_PULSE_DUR`, `RELAY_SAFE_SET`, `SAFETY_SET`, áp safe state trước restart/factory reset. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **340.500 text / 240 data / 240.992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**. Safe state/preset/lịch/chương trình mới lưu RAM (Flash ở P6).

> **Đã bổ sung lớp hiển thị qua service (21/12/2026):** thêm `R_DISPLAY_SVC_BlitRgb565()` (stream RGB565 big-endian cho framebuffer LVGL, không convert từng pixel) vào `r_display_service.h/.c`; `lvgl_port.c` chuyển sang chỉ dùng `R_DISPLAY_SVC_BlitRgb565()` + `R_DISPLAY_SVC_TouchProcess()` (bỏ include trực tiếp `r_ili9341.h`/`r_touch.h`); `r_app_runtime.c` bỏ include trực tiếp `r_rtc.h`/`r_husky.h` (chỉ dùng service header). Build `APP_DEMO_APP`: EXIT=0, 0 warning, **340.900 text / 240 data / 240.992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

> **Sửa lỗi review (22/12/2026):** `r_app_runtime.c` sửa chỉ số bảng tháng `runtime_weekday()` và xoá `s_rt.rtc_valid` khi lỗi đọc RTC; báo `Relay busy - retrying` khi `R_RELAY_SVC_SetMask()` bận; `r_app_engine.c` xử lý lịch qua đêm theo ngày bắt đầu/carry, quét ngày −1..+7 cho next action, thêm `s_apply_pending` retry mỗi tick; `r_relay_service.c` chặn pulse trùng (`FSP_ERR_IN_USE`); sửa comment `lvgl_port.h`. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **341.200 text / 240 data / 240.992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

> **Thêm AI Rule Engine điều khiển relay + màn TFT AI_RULES (22/12/2026):** `r_app_model.h` thêm `r_ai_rule_t[8]`, `ai_rule_active_mask`, `ai_rule_relay_mask`, `detect_count`, `detect_id_count[256]`; `r_app_engine.c` thêm `engine_evaluate_ai_rules()` (WHEN AI connected/target, IF match ID ANY/0/1..255 đủ `min_count`, THEN FOLLOW hoặc PULSE cạnh lên; RULE = program OR AI follow; seed ID1→R1 pulse 3 s, unknown→R2 follow) và `R_APP_Engine_AiRuleSetField()`; `r_app_runtime.c` cập nhật detection từ mỗi query HuskyLens (kể cả unknown ID 0), lệnh `R_APP_CMD_AI_RULE_SET`, clear detection khi offline/disable; `r_ui_adapter.c` thêm màn động thứ 17 **AI_RULES** (6 hàng dùng chung cho danh sách 8 rule và editor 6 field, touch + phím cứng, live MATCH, toast) mở từ AI_ACTIONS → `View AI-Relay Rules`; Relay Details hiển thị `Controlled: AI Rule` / `Next action: AI rule active`; AI Detail hiển thị rule đang match. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **347.904 text / 240 data / 242.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**. Rule/timer/counter vẫn lưu RAM (Flash ở P6).

> **Tối ưu mượt UI (22/12/2026):** `lvgl_port.c` dùng SysTick 1 ms (ISR `SysTick_Handler` chỉ build cho `APP_DEMO_APP`/`APP_DEMO_UI`) cấp tick LVGL thật; `lvgl_port_delay_ms()` chờ bằng `__WFI()` thay busy delay trong `r_demo_app.c`/`r_demo_ui.c`; `r_app_runtime.c` đo elapsed thật qua tick thay bước 5 ms cứng; flush có fast path zero-copy khi panel 320×240 trùng độ phân giải LVGL (bỏ qua scale buffer, bss giảm 13,4 KB), panel lớn dùng bảng map X thay chia trong vòng lặp; `R_ILI9341_WriteRawStream()` gửi trực tiếp byte RGB565 đã đúng wire-order cho panel 2 B/px; mở Relay Details/AI Rules bằng `lv_scr_load()` (bỏ fade 200 ms) để giảm full-screen redraw. SPI vẫn blocking theo chunk 512 B (DTC trong FSP chưa được gắn vào `g_spi_master_cfg`, cần cấu hình DTC + flush async/double-buffer khi có board thật để test). Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

> **Icon set RGB565 + khung async flush (22/12/2026):** thêm `src/applications/inc/r_ui_icons.h` + `src/applications/src/r_ui_icons.c` (14 icon 16×16/24×24, byte RGB565 big-endian đúng `LV_COLOR_16_SWAP=1`, chroma key 0x07E0); `r_ui_adapter.c` thêm `ui_overlay_icon()`/`ui_apply_icon_overlays()` phủ icon lên 15 nút home statusbar, 6 tile Main Menu (thay ký tự `?`) và statusbar động Relay Details/AI Rules (home + AI), hide label glyph cũ, không sửa `screens.c`. Thêm scaffold async: `R_ILI9341_WriteRawStreamAsync()` + `R_ILI9341_AsyncBusy()` (mặc định `R_ILI9341_ASYNC_ENABLE=0`), `R_DISPLAY_SVC_BlitRgb565Async()`, `lvgl_port.c` double-buffer + callback `lv_disp_flush_ready()` dưới `LVGL_PORT_ASYNC_FLUSH=0`; đã test compile cả hai macro=1 (EXIT=0, 0 warning) rồi trả về 0; khi bật async mà DTC chưa nối thì tự fallback blocking. Build mặc định `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 text / 0 data / 7.280 bss**.

> **PLC rule mở rộng input/timer/counter (22/12/2026):** `r_app_model.h` thêm selector `R_APP_RULE_TARGET_INPUT_*` (X1..X12 ON/RISE/FALL/OFF), `TIMER` (1/2/5/10/30/60 s), `COUNTER` (đếm cạnh lên X) và snapshot `input_mask/input_rising/input_falling/input_ready`; `r_app_engine.c` thêm `engine_rule_condition()` + `s_rule_timer_phase`/`s_rule_counter`, timer chạy theo elapsed thật, counter phát event khi đủ `min_count`; `r_app_runtime.c` khởi tạo/poll `R_IOPIN_SVC` (optional, thiếu pin thì input rule inactive) và truyền elapsed vào `R_APP_Engine_Tick()`; `r_ui_adapter.c` mở rộng Target trong AI Rules (AI ID/ANY, X ON/RISE/FALL/OFF, Timer, Counter), giữ 6 field. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, giữ nguyên **14.684 / 0 / 7.280**. Flash/Web/OTA/WDT/PIN vẫn chưa làm do chưa có FSP flash/WDT stack, cần bổ sung trong FSP Configurator.

> **Fix clock/SPI cho màn 2.8" ILI9341 (22/12/2026):** `ra_gen/bsp_clock_cfg.h` + `configuration.xml` chuyển nguồn clock từ HOCO 20MHz sang **PLL 160MHz** (XTAL 20 ÷2 ×16): ICLK 160MHz, PCLKA 80MHz, PCLKB giữ 10MHz (div16) để UART/IIC/RTC baud tables không đổi, PCLKC 5MHz, PCLKD 20MHz, BCLK 10MHz, FCLK 5MHz; USB UCLK vẫn PLL2 240/5=48MHz. `ra_gen/hal_data.c` SPI0 `spck_div` đổi `spbr=1, brdv=0` → **20MHz** (fallback nếu panel lỗi: spbr=2 ≈13.3MHz hoặc spbr=4 ≈8MHz), `configuration.xml` bitrate 20MHz. `r_touch.c/.h` thêm delay bit-bang 1µs để XPT2046 không bị quá tốc độ khi CPU 160MHz. Lưu ý nếu mở FSP Configurator regenerate phải set lại clock source PLL ×16, các divider tương ứng và SPI 20MHz. Build `APP_DEMO_APP`: EXIT=0, 0 warning, **361.964 text / 240 data / 229.244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, **14.684 text / 0 data / 7.280 bss**. Cần test thật LCDTEST (phase ILI9341 đỏ) + APP_DEMO_APP + 4 góc touch.

### Phase 2 - Điều hướng chạm + Home/Programs/AI/Status read-only (1.5–2 ngày)

Việc làm trong `r_ui_adapter.c`:
1. Hàm đăng ký sự kiện:
```c
typedef enum { UI_CMD_GOTO_HOME, UI_CMD_GOTO_PROGRAMS, /* ... */ UI_CMD_BACK, UI_CMD_NEXT } ui_cmd_t;

static void ui_click_cb(lv_event_t * e)
{
    ui_cmd_t cmd = (ui_cmd_t)(uintptr_t)lv_event_get_user_data(e);
    R_APP_Runtime_PostCommand(cmd, 0U);      /* không gọi service trực tiếp trong callback */
}

static void ui_bind_click(lv_obj_t * obj, ui_cmd_t cmd)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, ui_click_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)cmd);
}
```
   - Tile: `m_tile_home`, `m_tile_program`, `m_tile_ai`, `m_tile_relay`, `m_tile_status`, `m_tile_user` → `loadScreen(...)`.
   - Nút quay lại: `*_soft` (← Menu/List/...) của từng màn; `*_btn_home` → MAIN_MENU.
   - Nút sang phải/OK: `*_hint` (Details →, Actions →, Schedule →, Connections →, Diag →) → màn kế tiếp.
   - `*_pbadge` / trang: có thể map sang cùng `hint` để chuyển page.
2. Danh sách chọn (Programs, AI, Relay cards, AI actions, Program actions, Settings): adapter giữ con trỏ `selected` theo từng màn; cập nhật style highlight (ví dụ `lv_obj_set_style_bg_color(item, lv_color_hex(SEL), 0)`, border) — cần lưu màu gốc để khôi phục; đơn giản hơn: đổi màu text/border của item đang chọn.
3. Map nút vật lý: trong refresh/lệnh, đọc `btn_actions`: UP/DOWN đổi selection, SELECT = OK, BACK = soft, FRONT/HOME = `*_btn_home`.
4. Refresh nội dung:
   - Programs: 4 item (hoặc tối đa 4 hiển thị/trang), màu state; nếu `prog_count==0` đổi text item0_a/b thành "No program configured" / "Scan QR code to create a program on Web App" và ẩn item1..3 (`lv_obj_add_flag(item, LV_OBJ_FLAG_HIDDEN)`).
   - Program detail: cập nhật động theo `prog_selected`; khi AI offline & chương trình dùng AI → state STOPPED, reason.
   - AI modules/detail: trạng thái CONNECTED/OFFLINE + empty state.
   - Status System/Network/Diag: đúng field NOTE (bổ sung dòng System, Signal, USB); Diagnostics tự chạy self-check khi mở màn hoặc khi bấm Run System Check: kiểm tra `R_*_SVC_IsReady()`, ghi `last_check_pass`.
5. Chống double refresh: chỉ gọi `lv_label_set_text` khi khác; gọi refresh ngay sau khi đổi màn/command.

Tiêu chí: chạm được mọi tile/nút; Home/Programs/AI/Status hiển thị dữ liệu thật; rút/cắm camera & Wi-Fi đổi trạng thái trong ≤ 1 s; lỗi AI sinh warning + Diagnostics E201.

### Phase 3 - Relay Control thật + ưu tiên nguồn + Relay Details + Weekly Schedule (2–3 ngày)

1. **Arbitration trong `r_app_engine.c`** (dùng chung cho mọi nguồn):
```c
/* Mỗi relay: yêu cầu theo từng nguồn; nguồn ưu tiên cao nhất thắng. */
typedef struct { bool req[R_SRC_COUNT]; } relay_arb_t;
/* Thứ tự: SAFETY > MANUAL > RULE > SCHEDULE */
static uint8_t relay_effective_mask(void);
static void    relay_apply(uint8_t want_mask);   /* R_RELAY_SVC_SetMask(want, changed) */
```
   - Khi lệnh manual từ UI (`CMD_RELAY_MANUAL(ch,on)`): đặt `req[MANUAL]` cho kênh đó (xóa khi chương trình/schedule muốn tiếp quản theo rule đã chốt), ghi `relay_src[ch]=MANUAL`, `last_action="Manual"`, cập nhật snapshot.
   - Schedule/rule đặt `req[SCHEDULE]`/`req[RULE]`; safety (fault, stop khẩn, watchdog) đặt `req[SAFETY]=safe_mask` và thắng tất cả.
   - `R_RELAY_SVC_PulseChannel()` cho relay pulse; theo dõi `pulsing_mask` từ `R_RELAY_SVC_Process`.
2. **Relay Control**: gắn `LV_EVENT_VALUE_CHANGED` cho 8 switch:
```c
static void ui_sw_cb(lv_event_t * e)
{
    lv_obj_t * sw = lv_event_get_target(e);
    uintptr_t ch = (uintptr_t)lv_event_get_user_data(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    R_APP_Runtime_PostCommand(UI_CMD_RELAY_MANUAL, (uint32_t)((ch << 1) | (on ? 1U : 0U)));
}
```
   Refresh đặt lại `LV_STATE_CHECKED` theo `relay_mask` (dùng `lv_obj_add_state/clear_state`; tránh vòng lặp sự kiện bằng cờ `s_updating`).
3. **Cấu hình relay**: `relay_name[8]` mặc định lấy từ NOTE; lưu trong store để Web App sửa (phase 6).
4. **RELAY_DETAILS (màn 16)**: thêm vào EEZ project (nếu có file `.eez`) rồi export lại; nếu chưa có, tạo màn động trong `r_ui_extra.c` (cùng kích thước 320×240, cùng style, đăng ký `loadScreen` không dùng được vì enum ScreensEnum cố định — thay bằng `lv_scr_load_anim(s_extra_relay_details, ...)` và adapter quản lý `active_screen` riêng; hoặc tạo overlay trên `objects.relay_schedule`). Nội dung theo bảng mục 3.
5. **Weekly Schedule editor** (chỉ RAM trước, lưu Flash ở phase 6):
   - Trạng thái edit trong adapter: `relay_idx` (‹ ›), `slot` (1..3), `field` (days / on_h / on_m / off_h / off_m / enabled).
   - Touch: chạm `v0` đổi relay; `v1` đổi slot; `v2` 7 nút ngày (M T W T F S S) toggle; `v3` chọn ON/OFF rồi +/-; `v4` toggle; `soft` = lưu & quay lại Relay Control; `hint` = Relay Details.
   - Engine mỗi 10 ms kiểm tra phút hiện tại (từ `R_RTC_SVC_GetDateTime`): nếu `enabled` + ngày khớp + giờ ON → đặt `req[SCHEDULE]` kênh ON, `last_action="Schedule -> R1 ON"`; giờ OFF → OFF; tính `next_action` cho màn Details.
   - Weekly schedule chỉ được ghi khi RTC hợp lệ; nếu RTC invalid → trạng thái SCHEDULE không chạy + warning.

Tiêu chí: bật/tắt từng relay trên màn hình đóng/cắt đúng kênh; schedule ON/OFF đúng phút; manual thắng schedule; Stop/fault → về safe state; Relay Details hiển thị đúng nguồn + next action.

### Phase 4 - Program + AI (2–3 ngày)

1. **Program store + state** (`r_app_store.c`): 4 chương trình mẫu (Office Mode, Home Security, Night Mode, Machine Access) với state ban đầu như NOTE; lưu relay mask, schedule, AI flag, rule count.
   - `PROGRAM_ACTIONS`: Start/Resume → `PGM_RUNNING`; Stop → `PGM_STOPPED` + relay về safe; Enable/Disable → toggle.
   - Chương trình dùng AI mà AI offline → `PGM_STOPPED` + reason "AI connection lost" + warning E201 (giống NOTE p4, p13).
2. **AI** (HuskyLens trước; chord module chuẩn `r_ai_info_t` để sau thêm OpenMV/khác theo NOTE p22):
   - `R_HUSKY_SVC_Update(R_HUSKY_SVC_QUERY_ALL, &snap)` mỗi 200 ms trong runtime (không trong UI); map `result_count`, `last_status`, `active_algorithm` → snapshot; đọc `R_HUSKY_SVC_GetResult(i)` cho last result.
   - `CMD_AI_TEST`: gọi update + hiển thị kết quả trên AI_DETAIL, **không** gửi lệnh relay (đúng NOTE: "Test Recognition không kích hoạt relay thật"). Có thể bật cờ `test_mode` để engine bỏ qua rule AI trong lúc test.
   - `CMD_AI_VIEW_RULES`: mở overlay/list các rule AI–Relay (từ engine/store).
   - `CMD_AI_RECONNECT`: gọi lại `R_HUSKY_SVC_Init()` (hoặc đóng/mở) — chạy có kiểm soát, không block lâu; ghi trạng thái CONNECTING → CONNECTED/OFFLINE.
   - `CMD_AI_DISABLE`: đặt `enabled=false` → state NOT_CONFIGURED/disabled, không dùng trong rule.
   - Chú ý: lần đầu `R_HUSKY_SVC_Init()` có thể block vài trăm ms → gọi sau khi UI đã lên (trong idle hoặc bước riêng), ghi warning nếu fail.

Tiêu chí: Start/Stop/Disable chương trình đổi trạng thái + relay thật; rút HuskyLens khi chương trình AI chạy → STOPPED + lý do + E201; Test Recognition không làm relay đổi; Reconnect khôi phục CONNECTED.

### Phase 5 - Settings, QR động, Wi-Fi provisioning (2–3 ngày)

1. **Settings sub-screens** (màn động trong `r_ui_extra.c` hoặc bổ sung EEZ):
   - `Date & Time`: hiển thị/set `r_rtc_datetime_t` qua `R_RTC_SVC_SetDateTime` (dùng nút +/- hoặc keypad đơn giản).
   - `Device Name`: sửa chuỗi `SAR-000128` (lưu store).
   - `Device Information`: firmware, FSP version, MCU UID (`R_SYS_SVC_GetInfo`), bộ nhớ, reset reason.
   - `Display`: nếu HW cho phép (BL không nối GPIO → chỉnh được gì cần chốt; có thể chỉ hiển thị rotation/theme).
   - `Language`: nếu giữ tiếng Anh thì chỉ hiển thị; nếu thêm tiếng Việt cần font mới.
   - `Firmware Update` / `OTA`: phase 7.
   - `Restart Device`: dialog xác nhận → `R_SYS_SVC_SoftReset()` (đăng ký pre-reset callback để relay về safe).
   - `Factory Reset`: xoá store + nạp mặc định + reset.
2. **QR động**: bật `LV_USE_QRCODE 1` trong `lv_conf.h` (hoặc vẽ QR bằng canvas) + dùng URL dạng `http://<ip>/studio?pin=<6 số>`; sinh PIN ngẫu nhiên (RNG từ UID/tick), hết hạn 2–5 phút, đếm ngược trên màn; hết hạn tự sinh mã mới; QR_SCREEN refresh mỗi giây.
3. **Wi-Fi**: dùng `R_CJM410_SVC_StartSoftApTcpServer()`/`ConnectStation()`; trạng thái AP (SSID/pass) hiển thị ở Network/QR; đọc RSSI/IP qua AT (cần bổ sung hàm lấy IP/RSSI trong `r_cjm410` nếu chưa có); cập nhật `wifi_state`, `wifi_rssi_dbm`, `ip` mỗi 1–2 s (không block vòng lặp UI).

Tiêu chí: đổi giờ RTC từ UI → đồng hồ đổi; Restart hoạt động; QR quét ra đúng IP + PIN; PIN hết hạn sinh mã mới; Wi-Fi AP/STA lên và hiển thị đúng ở Connections.

### Phase 6 - Web Studio + Rule Engine + Upload an toàn + Lưu Flash (5–8 ngày)

Phần lớn nhất; tách firmware và web:
1. **Firmware `r_app_engine.c`** - Rule Engine WHEN–IF–THEN:
   - Block model: Trigger (Digital Input thay đổi, AI event, AI count, Timer/Schedule, Boot, AI error/lost), Condition (Input ON/OFF, >, <, =, Confidence ≥ ngưỡng, time/day, Relay ON/OFF, AI Ready/Offline, AND/OR/NOT), Action (Relay ON/OFF, Relay Pulse, Relay ON sau trễ, Stop program, Switch program, Log event/warning, Reset counter).
   - Chuẩn kết quả AI: `{module_id, event, class, count, confidence, status, error, timestamp}`.
   - Giới hạn: 20 chương trình, 20 block/chương trình, timer/counter biên, pulse min/max (ví dụ 50 ms–60 s), safe state từng relay.
   - Vòng quét 10 ms: đọc input (IOPIN khi có pin), AI event, timer/counter → evaluate → ghi `req[RULE]` → arbitration → relay.
2. **Web API** (`r_app_web.c`): HTTP/WebSocket nội bộ chạy trên kết nối TCP của CJM410 (AT socket) hoặc chế độ AP; endpoints đề xuất:
   - `POST /api/login` (PIN tạm) → token; `GET /api/status`; `GET /api/config`; `POST /api/config/validate`; `POST /api/config/upload`; `POST /api/simulate`; `GET /api/monitor` (poll/WS); `POST /api/relay/{n}`; `GET /api/errors`.
   - Upload an toàn: nhận JSON → validate (schema + giới hạn + tham chiếu relay/AI hợp lệ) → lưu bản cũ (backup) → ghi bản mới vào Flash → verify (đọc lại + CRC) → chạy thử → nếu lỗi tự khôi phục bản cũ + báo lỗi; chỉ báo "Program running" khi kiểm tra thành công.
3. **Lưu trữ**: thêm FSP Data Flash (8 KB) hoặc sector code flash / QSPI ngoài — 20×20 block ước tính > 8 KB nên cần chốt vị trí lưu; format header (magic, version, length, CRC16) + JSON/binary nén; chỉ ghi khi dừng hoặc khi Upload.
4. **Web Studio** (repo/thư mục riêng, HTML/JS thuần, không cloud): layout theo NOTE p23 — Project tree (Device, Device Configuration, Main Program, AI Modules, Digital Inputs, Relay Outputs, Weekly Schedule, Diagnostics), Block Library (Triggers/Conditions/Logic/Timer-Counter/Actions), Workspace kéo–thả & nối khối, Properties (Name, Description, Block Type, Configuration, Advanced, Diagnostics), Online Monitor (Status/Value/Details/Time), Error List, Toolbar (New/Open/Save/Validate/Simulate/Upload/Download/Undo/Redo/Run/Stop/Monitor). Lưu/mở file dự án; AP/STA; đăng nhập PIN tạm hết hạn 2–5 phút.
5. **Tích hợp lên thiết bị**: UI TFT hiển thị danh sách chương trình/rule count/schedule do Web App nạp; trạng thái "Running/Ready/Stopped/Disabled/Error" đồng bộ.

Tiêu chí: Studio tạo 1 chương trình WHEN–IF–THEN (ví dụ NOTE p19: WHEN AI detects Product Defect / IF Confidence ≥ 90% AND Input 1 = ON / THEN Relay 3 ON 500 ms), Validate → Simulate → Upload → chạy thật → rút nguồn vẫn còn cấu hình; upload bản lỗi bị từ chối và giữ bản cũ.

### Phase 7 - Chẩn đoán, watchdog, OTA, bảo mật, dọn dẹp (3–5 ngày)

- WDT: thêm instance WDT trong FSP Configurator (hiện `hal_data.h` chưa có `g_wdt*`), refresh khi vòng quét kịp; timeout → reset → relay về safe.
- Error log ring buffer (E201 AI lost, step/rule timeout, UART/I2C/SPI lỗi, upload fail) + màn Diagnostics đầy đủ.
- OTA: cập nhật firmware qua Web App/Wi-Fi, xác thực ảnh (chữ ký/hash), ghi vùng đối ứng/backup, rollback nếu boot lỗi; hiển thị tiến độ/Reset ở Settings.
- Bảo mật: PIN ngẫu nhiên hết hạn, token phiên, giới hạn đăng nhập sai, đổi mật khẩu AP; thay VID USB `0x045B` bằng VID riêng.
- Dọn: trim font LVGL, gộp label refresh, kiểm tra RAM/Flash, sửa bridge service (nếu cần 2 cổng USB), calibration touch (OPEN-009), RGB/BGR (MADCTL bit 0x08 — TEST-HW-002).
- Roadmap NOTE: Prototype (Wi-Fi + Web cơ bản + 8 relay) → Alpha (WHEN-IF-THEN, Timer/Counter, AI Event) → Beta (Upload/Monitor/Simulation/lưu dự án/phục hồi) → Pilot (HuskyLens/OpenMV thực tế) → Commercial (bảo mật, OTA).

---

## 5. Danh sách file dự kiến

| File | Loại | Nội dung |
|---|---|---|
| `src/applications/inc/r_app_model.h` | Mới | Snapshot, enum, giới hạn (mục 2) |
| `src/applications/inc/r_app_runtime.h`, `src/applications/src/r_app_runtime.c` | Mới | Init service, vòng lặp 5 ms, command queue, refresh 200 ms |
| `src/applications/src/r_ui_adapter.c` (+ `.h`) | Mới | Bind `objects.*`, event callbacks, selection, màu/ẩn hiện, refresh |
| `src/applications/src/r_ui_extra.c` (+ `.h`) | Mới | Relay Details, Settings sub-screens, dialog xác nhận, QR động |
| `src/applications/src/r_app_store.c` (+ `.h`) | Mới | Cấu hình RAM + Flash + backup/rollback (phase 6) |
| `src/applications/src/r_app_engine.c` (+ `.h`) | Mới | Arbitration, schedule, rule engine WHEN-IF-THEN |
| `src/applications/src/r_app_web.c` (+ `.h`) | Mới | HTTP/WS API, auth PIN (phase 6) |
| `src/applications/src/r_demo_app.c` | Mới | `R_DEMO_App_Run()` cho `APP_DEMO_APP` |
| `src/applications/inc/r_app_config.h` | Sửa | Thêm `APP_DEMO_APP 12` (giữ nguyên `APP_DEMO_SELECT`) |
| `src/applications/src/r_app_main.c`, `inc/r_demo.h` | Sửa | Nhánh demo mới |
| `Debug/src/applications/src/subdir.mk` (hoặc `Debug/r_app.mk` + `Debug/makefile`) | Sửa | Thêm object mới; nhớ re-add nếu e2studio regenerate |
| `src/third_party/lvgl/lv_conf.h` | Sửa | `LV_USE_QRCODE 1` (phase 5) |
| `src/ui/core/**` | **Không sửa** trong giai đoạn đầu | Chỉ export lại EEZ nếu chủ động thêm màn (có file `.eez`) |
| Web Studio (thư mục/repo riêng) | Mới | HTML/JS kéo–thả, upload/download, monitor (phase 6) |

Quy ước build: thêm file `.c` mới nhớ thêm include path nếu tạo thư mục mới (hiện `src/applications/inc`, `src/ui/core/inc`, `src/third_party`, ... đã có trong subdir.mk). Build kiểm tra:
`make -C "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug" -j8 all` (Debug bắt buộc có `-ffunction-sections`/`-fdata-sections`).

---

## 6. Rủi ro / quyết định cần chốt trước khi code

| # | Vấn đề | Đề xuất |
|---|---|---|
| 1 | Không có file project EEZ (`.eez`) trong repo, chỉ có C export | Xin file `.eez` để bổ sung RELAY_DETAILS + Settings sub-screens; nếu không có thì làm màn động `r_ui_extra.c` (không sửa `screens.c`) |
| 2 | Ngôn ngữ UI: NOTE mẫu tiếng Anh, người dùng tiếng Việt | Giữ tiếng Anh như mẫu trước (không cần font mới); nếu cần tiếng Việt → tạo font subset có dấu |
| 3 | Màn hình đang trắng do lỗi D/C phần cứng | UI chỉ test được qua RTT/log cho đến khi sửa board hoặc thay màn 2.8" ILI9341 (xem ghi chú mua màn trước) |
| 4 | Chưa có instance Flash/WDT trong FSP Configurator | Thêm Data Flash (8 KB) hoặc QSPI; cân nhắc dung lượng 20 chương trình×20 block; thêm WDT ở phase 7 |
| 5 | Wi-Fi CJM410 là AT command, chưa có HTTP/WS server | Chốt mô hình Web App: server chạy trên MCU qua AT socket (poll) hay AP; kích thước HTML/JS lưu ở đâu (2 MB code flash / flash ngoài) |
| 6 | Cảm ứng XPT2046 calibration (OPEN-009), RGB/BGR (TEST-HW-002) | Hiệu chỉnh trên bo sau khi màn hoạt động; kiểm tra màu đỏ/xanh |
| 7 | `R_HUSKY_SVC_Init()`, Wi-Fi init có thể block | Gọi sau khi UI đã lên; dùng idle hook pump LVGL/USB/RS485 như backup cũ |
| 8 | IOPIN 12 kênh chưa có pin trong FSP | Rule "Digital Input" tạm dùng 7 nút; mở IOPIN khi có schematic/pin |
| 9 | RAM khi build UI: bss ~228 KB (LVGL 192 KB pool + 425 widget) | Ổn với 512 KB; khi thêm màn động theo dõi `LV_MEM_SIZE`; trim font cuối dự án |
| 10 | Web App/rule engine khác mô hình `docs/PLC_DESIGN.md` cũ | Dùng tài liệu này làm baseline; giữ `PLC_DESIGN.md` như tài liệu lịch sử, cập nhật lại khi chốt phase 6 |

---

## 7. Thứ tự thực hiện đề xuất

1. **P0 → P1 → P2** liền mạch: có UI sống (đồng hồ, relay count, trạng thái AI/Wi-Fi, điều hướng chạm) — nhìn thấy kết quả ngay.
2. **P3**: điều khiển relay thật + schedule + Relay Details (giá trị sử dụng cao nhất).
3. **P4**: Program + AI (HuskyLens) — hoàn thiện nhóm màn Program/AI theo NOTE.
4. **P5**: Settings + QR/PIN + Wi-Fi.
5. **P6 → P7**: Web Studio + rule engine + Flash + OTA/WDT (khối lớn, nên tách sprint riêng, cần chốt các quyết định ở mục 6 trước).

## Implementation update 2026-12-22 - D1-UI-003 / D1-PLC-002

- Added 18th dynamic screen **Program / Storage** as the dedicated save/load status hub (D1-UI-003).
- `snapshot.dirty_program` / `snapshot.dirty_settings` added; `R_APP_CMD_SAVE_CONFIG` arg target (`0=ALL`, `1=PROGRAM`, `2=SETTINGS`); storage record stays single A/B schema v2 record.
- AI/PLC Rules editor expanded to 21 scrolling fields (6-row window): Enabled, Target, Min/Preset, Compare, Compare val, Relay, Action, Pulse/Time, Retentive, AND X1-X12.
- Settings list row 5 now opens Program/Storage instead of immediate Save Config; row 6 stays Load Config.
- Model/engine changes: `r_ai_rule_t` adds `and_mask`, `compare_op`, `compare_value`, `retentive`; storage schema v2; `r_app_storage` validate updates; `r_app_engine` compare/AND/retentive evaluation.
- Build frozen: APP 374.360/240/234.792; LCDTEST 14.588/0/7.296; selector `APP_DEMO_LCDTEST`.

### 2026-12-22 state machine + AI Rules list fix

- AI Rules list refresh no longer hides rows after populating them (bug fix found during logic review).
- Application state is exposed in snapshot (`app_state`, `app_prev_state`, `app_transition_count`) from `r_app_state_machine.c`.
- Save/load dirty flags and separate Save Program/Save Settings remain as implemented (D1-UI-003).

### 2026-12-22 gap closure - dirty markers

- `*`/UNSAVED markers now shown on Programs list/detail, AI Rules list/editor, Relay Schedule, Relay Details, Settings badge and Program/Storage.
- Program/Storage screen now shows P/S independent slots/sequences (schema v3), non-blocking save status (`SAVING...`), and separate Save Program/Save Settings.
- Self-test results available through Diagnostics System Check `[D1][TEST]`.
