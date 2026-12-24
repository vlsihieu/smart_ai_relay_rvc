# Smart AI Relay UI Completion Scenario (per the NOTE PDF)

| Item | Value |
|---|---|
| Reference document | `NOTE (1) (1).pdf` (23 pages) - UI + Smart AI Relay behavior + Web Studio |
| Written | 20/12/2026 |
| Code status | As-built: drivers reviewed/fixed, LVGL + static EEZ UI builds; **P0–P5 (business UI) coded**: 5 ms runtime + relay/program/schedule/AI/RTC engine + adapter covering all 15 EEZ screens + dynamic Relay Details screen (LVGL, `screens.c` untouched) + pulse + safe state (touch + 7 hardware keys, toast, settings, diagnostics, QR PIN). See `docs/design/SMART_AI_RELAY_UI_SCENARIO.md` |
| Related | `docs/modules/10-ui-lvgl-eez.md`, `docs/design/SAD.md`, `docs/design/PLC_DESIGN.md` (older plan, different step-PLC model from the PDF), `docs/modules/04-display-ili9341.md` |

> Goal: from the current 15 static EEZ screens → a real working UI per the NOTE: Home / Program / AI / Relay Control / Status / Settings, fully wired to drivers through the service layer, then paving the way for Web Studio (WHEN-IF-THEN), Flash storage, upload/rollback, OTA.

> **Status update 2026-12-24:** this document is the original 20/12 plan — the §0 audit describes that point in time. Current as-built status: `docs/FIRMWARE_UI_CHECKLIST.md` (Batch 1+2 code complete, incl. storage v3, GENIE dispatcher, SPI0 DTC, button-cursor UI, input-mode macro and the Siemens light theme, all landed after this plan; hardware verification still pending).

---

## 0. Current-state audit conclusion

### 0.1 Are drivers integrated into the UI yet?

| Item | Current state | Evidence |
|---|---|---|
| LCD + touch → LVGL | **Integrated** (via `R_DISPLAY_SVC`) | `src/ui/core/src/lvgl_port.c` calls `R_DISPLAY_SVC_BlitRgb565`, `R_DISPLAY_SVC_TouchProcess`; `src/applications/src/r_demo_ui.c` calls `R_DISPLAY_SVC_Init()` → `lvgl_port_init()` → `lvgl_port_handler(5)` |
| Other drivers → UI | **No** | Under `src/ui/**` (except third-party LVGL) there are no calls to `R_RELAY_SVC_*`, `R_RTC_SVC_*`, `R_HUSKY_SVC_*`, `R_CJM410_SVC_*`, `R_IOPIN_SVC_*`, `R_BTN_SVC_*`, `R_SYS_SVC_*`, `R_APP_*` |
| Touch events | **No** | `screens.c` has **0** `lv_obj_add_event_cb`, **0** `LV_OBJ_FLAG_CLICKABLE`; only 8 `lv_switch` (relay control) that nobody reads |
| Dynamic data | **No** | Every label uses `lv_label_set_text_static(obj, "...sample...")`; `ui_tick()` and all `tick_screen_*()` are empty |
| Touch/keys buttons | Not wired | `r_demo_ui.c` only auto-advances screens every 4 s (`R_DEMO_UI_SCREEN_MS = 4000`), never reads `R_BTN_SVC_*` |
| App layer | Unused scaffold | `r_app_controller.c`, `r_app_state_machine.c` = **0 bytes**; `r_app_display/relay/camera/wifi/rtc/iopin/...` are sample wrappers the UI does not include; `hal_entry.c` only calls `R_APP_Main()` which picks 1 demo |
| Selected demo | `APP_DEMO_SELECT = APP_DEMO_LCDTEST` | `src/applications/inc/r_app_config.h`; current ELF 14,684 text / 0 data / 7,280 bss (UI/LVGL excluded by gc-sections) |
| UI build | Present | `Debug/src/ui/core/src/subdir.mk` builds `images.c, lvgl_port.c, screens.c, styles.c, ui.c`; LVGL 8.3.11 in `src/third_party/lvgl/`; note `src/ui/screens/**` (`r_ui_*.c`) is old fully-commented code, unused |

**Summary:** the EEZ UI already displays (with `APP_DEMO_UI=10`) but is a **static shell**. Only the display/touch driver is wired into LVGL; all business logic (relay, RTC, Wi-Fi, AI camera, IO, buttons, system) is neither called nor shown by the UI.

### 0.2 Does the logic follow the NOTE file?

**Screen content: follows the NOTE samples (~70%), but logic: nothing yet.**

Already matching the NOTE (as sample text):
- 15 screens: MAIN_MENU (6 tiles), HOME (`SYSTEM OVERVIEW`, 5 rows), PROGRAMS (Office Mode / Home Security / Night Mode / Machine Access), PROGRAM_DETAIL, PROGRAM_ACTIONS, AI_MODULES (Entrance Camera - HuskyLens), AI_DETAIL, AI_ACTIONS, RELAY_CONTROL (8 relays: Door Lock, Alarm Siren, Reject Pusher, Work Light, Fan 1, Conveyor, Valve A, Spare), RELAY_SCHEDULE, STATUS_SYSTEM, STATUS_NETWORK (`CONNECTIONS`), STATUS_DIAG, SETTINGS (10 items), QR_SCREEN (`PIN 4829`, `04:59`, `192.168.1.50`).

Not yet matching / missing vs the NOTE:

| Area | NOTE requirement | Current code |
|---|---|---|
| Relay Control page 3/3 | `RELAY DETAILS`: State, Mode, Controlled, Next action, Safe state, Pulse, Last action, Safe mode | **Exists** as dynamic screen 16 built directly with LVGL in `r_ui_adapter.c` (`screens.c` untouched); pulse + per-relay safe state + global safe mode work through engine/runtime |
| Program states | RUNNING/READY/STOPPED/DISABLED/ERROR + colors; empty: "No program configured / Scan QR..." | Only 4 static items, no color changes, no empty state, not selectable |
| Program Details | Name, Status, Schedule, AI, Rules, Relays, Last run + AI-disconnected variant (STOPPED, Disconnected, Reason) | Only 4 static rows (`Schedule, AI Status, Rules/Relays, Last run`), no dedicated Name/Status, no Reason |
| AI | Empty state; Offline + "Error: No response"; Test Recognition **never drives relays**; View Rules; Reconnect; Disable | 3 static screens, no actions, no offline/empty states |
| Weekly Schedule | Pick relay 1–8, alarm-style day pick, set ON/OFF, ENABLED/DISABLED, 2–3 schedules/relay | Shows 1 static schedule only, no editing |
| Relay source | Manual / Weekly Schedule / Program / AI Rule / Web App; priority `Safety/Error → Manual → AI Rule/Program → Weekly Schedule`; per-relay Safe state | **Exists**: SAFETY > MANUAL > RULE > SCHEDULE arbiter, `relay_src`, `relay_safe_mask`, `safety_active`; AI Rule/Web App sources and Flash storage remain P6 |
| Status | System (with System row), Connections (separate Signal, separate USB, color legend), Diagnostics (normal + E201 error, Last check, Last error, Recheck/Acknowledge) | Some rows missing; Diagnostics only 3 static action rows, no errors/history |
| Settings | The other 9 items all open (Language, Date & Time, Network, Display, Device Name, Firmware Update, Device Information, Restart, Factory Reset) | Only the QR screen exists; the other 9 have no sub-screen/behavior |
| QR | Dynamic QR by IP/PIN, PIN expires in 2–5 min | Static labels only, no QR image (`images[1]={0}`, `LV_USE_QRCODE=0`) |
| Web App | Smart AI Relay Studio: WHEN–IF–THEN drag-and-drop, Validate/Simulate, Upload/Download, Online Monitor, Error List, backup/rollback, OTA, AP mode/PIN | **Absent** on firmware: no HTTP/WebSocket server, rule engine, Flash storage, OTA, WDT yet. Only the CJM410 AT driver + basic SoftAP/TCP service |
| Source of truth | The NOTE is the UI/behavior spec for "Smart AI Relay" | `docs/design/PLC_DESIGN.md` is an older plan around a step-PLC model (`plc_engine`) - **a different model** from the NOTE's WHEN-IF-THEN + Web Studio; use this document as the new plan |

---

## 1. Target architecture

```
┌──────────────────────────── UI (LVGL 8.3 + EEZ screens, screens.c kept as-is) ───────────────────────────┐
│  src/ui/core/**            (EEZ export: 15 screens + global `objects` object)                            │
│  r_ui_adapter.c  (NEW)     - listens to touch/switch/physical-key events → sends commands                │
│                            - refresh 200 ms: snapshot → labels/colors/switches/visibility                │
│  r_ui_extra.c    (NEW)     - extra dynamic screens: Relay Details, Settings sub-pages, confirm dialogs   │
└───────────────────────────────────────────────────────────────────────────────────────────────────────────┘
                    │ commands (r_app_cmd_t)                         ▲ snapshot (r_app_snapshot_t, read-only)
                    ▼                                             │
┌──────────────────────────── APP / RUNTIME (bare-metal, one 5 ms loop) ──────────────────────────────────┐
│  r_app_runtime.c (NEW)  - service init in priority order, 5 ms loop, refresh cadence, idle hook       │
│  r_app_model.h   (NEW)  - snapshot + enums + relay/program/AI/schedule/error tables                      │
│  r_app_store.c   (NEW)  - live configuration (RAM) + Flash save/load + backup/rollback (phase 6)         │
│  r_app_engine.c  (NEW)  - Rule Engine (WHEN-IF-THEN) + Weekly Schedule + relay source priority + safe  │
│  r_app_web.c     (NEW)  - Web API/WebSocket + PIN auth (phase 6)                                         │
└───────────────────────────────────────────────────────────────────────────────────────────────────────────┘
                    │ R_*_SVC_* (existing service layer)
                    ▼
   R_RELAY_SVC · R_RTC_SVC · R_HUSKY_SVC · R_CJM410_SVC · R_IOPIN_SVC · R_BTN_SVC · R_SYS_SVC · R_USB_SVC · R_RS485_SVC
                    │
                    ▼
   driver → FSP → hardware (8 relays, DS1307, HuskyLens, CJM410, XPT2046, ILI9341, ...)
```

Principles:
1. **Never edit `screens.c`/`screens.h`** (EEZ regeneration would lose it). All bindings live in the adapter via the global `objects.*`.
2. The UI **never calls drivers directly**; it only reads the snapshot and posts commands. The runtime decides execution (priority/safe-state checks).
3. One data source: services → runtime updates `r_app_snapshot_t` → adapter draws.
4. Cooperative, no RTOS: keep the 5 ms loop; text refresh 200 ms, clock once per second, immediate updates on command/touch.
5. Keep `APP_DEMO_SELECT = APP_DEMO_LCDTEST` during development; add `APP_DEMO_APP = 12` for the full firmware; never copy `src` into a downloaded project.

---

## 2. Data model (`src/applications/inc/r_app_model.h`)

```c
/* Relay control source priority (smaller = higher priority). */
typedef enum {
    R_SRC_SAFETY = 0,   /* fault / safe state / emergency stop */
    R_SRC_MANUAL,       /* user: UI Relay Control, physical buttons, Web App manual */
    R_SRC_RULE,         /* AI Rule + Program (WHEN-IF-THEN) */
    R_SRC_SCHEDULE,     /* Weekly Schedule */
    R_SRC_COUNT
} r_src_t;

typedef enum { PGM_UNCONFIGURED, PGM_READY, PGM_RUNNING, PGM_STOPPED, PGM_DISABLED, PGM_ERROR } r_pgm_state_t;
typedef enum { AI_NOT_CONFIGURED, AI_OFFLINE, AI_CONNECTING, AI_CONNECTED } r_ai_state_t;
typedef enum { NET_NOT_CONFIGURED, NET_DISCONNECTED, NET_CONNECTING, NET_CONNECTED } r_net_state_t;
typedef enum { SYS_READY, SYS_WARNING, SYS_ERROR } r_sys_state_t;

#define R_MAX_PROGRAMS      20u   /* NOTE limit: 20-50, settled at 20 for internal RAM/Flash */
#define R_MAX_BLOCKS        20u   /* blocks / program */
#define R_MAX_SCHEDULES     3u    /* schedules / relay */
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
    char           reason[32];          /* "AI connection lost" on error */
} r_program_info_t;
typedef struct {
    char          name[R_NAME_LEN];     /* "Entrance Camera" */
    char          module[16];           /* "HuskyLens" */
    char          iface[8];             /* "UART" */
    r_ai_state_t  state;
    bool          enabled;
    char          function[24];         /* "Face Recognition" */
    char          last_result[24];      /* "Found / ID 01" */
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
    uint8_t       relay_mask;                 /* real state from R_RELAY_SVC_GetMask() */
    r_src_t       relay_src[8];               /* source currently driving each relay */
    bool          relay_pulse[8];
    uint8_t       relay_safe_mask;
    char          relay_name[8][R_NAME_LEN];  /* "Door Lock"... from configuration, NOTE defaults */
    char          relay_last_action[8][40];   /* "Schedule -> R1 ON" */
    char          relay_last_time[8][8];      /* "08:00" */
    char          relay_next_action[8][24];   /* "OFF at 18:00" */
    /* schedules */
    r_schedule_t  schedule[8][R_MAX_SCHEDULES];
    /* programs */
    r_program_info_t prog[R_MAX_PROGRAMS]; uint8_t prog_count, prog_selected, prog_running;
    /* AI */
    r_ai_info_t   ai[R_MAX_AI_MODULES]; uint8_t ai_count;
    /* network */
    r_net_state_t wifi_state; int8_t wifi_rssi_dbm; char ip[16];
    bool          webapp_online, usb_connected;
    /* diagnostics */
    r_err_entry_t errors[R_ERR_LOG_SIZE]; uint8_t error_count;
    bool          last_check_pass;
    char          last_error[32];
    /* latest event for Home */
    char          last_event[48]; char last_event_time[8];
} r_app_snapshot_t;
```

Note: all `char[]` fields are fixed-size (no malloc); the snapshot is estimated < 4 KB, safe for the 512 KB RAM.

---

## 3. Screen ↔ data / behavior matrix (per the NOTE)

Legend: `T` = text label, `C` = color/background, `V` = show/hide, `S` = switch, `E` = touch event.

| Screen (screen ID) | Binding from snapshot | Behavior (command) |
|---|---|---|
| MAIN_MENU (1) | `m_title,m_relay_cnt,m_wifi,m_ai,m_ai_led,m_clock,m_soft`; AI/WiFi LED colors; `m_soft` = "SAR-000128 • Ready/Warning" | `E`: 6 tiles → `loadScreen` HOME/PROGRAMS/AI_MODULES/RELAY_CONTROL/STATUS_SYSTEM/SETTINGS |
| HOME (2) | `home_pbadge` + `home_k3/v3` (Network) + `home_v0..v4`; normal mode `SYSTEM OVERVIEW`/`READY` green; warning `SYSTEM WARNING`/red, Program STOPPED, AI Disconnected, Relays 0/8, Last event "AI connection lost" | `E`: `home_soft` (← Menu) → MAIN_MENU; `home_btn_home` → MAIN_MENU |
| PROGRAMS (3) | 4 items `_a/_b`: name + state; color by state (RUNNING green, READY primary, STOPPED amber, DISABLED gray, ERROR red); empty state when `prog_count==0` ("No program configured / Scan QR code...") | `E` item: select + open PROGRAM_DETAIL (or select then OK); `soft` → MAIN_MENU; `hint` → detail; highlight the selected item |
| PROGRAM_DETAIL (4) | `ptitle`=name; `pbadge` + color = state; `k0..v3` = Schedule / AI Status / Rules + Relays / Last run; when AI offline add `Reason: AI connection lost` (via `k3/v3` or a dynamic label) | `E`: `soft` → PROGRAMS; `hint` → PROGRAM_ACTIONS; back → list |
| PROGRAM_ACTIONS (5) | `item0..2`: Start/Resume (becomes Pause when RUNNING), Stop, Enable/Disable | `E` OK: send `CMD_PROG_START/STOP/TOGGLE_ENABLE(prog_selected)`; update badge/hint |
| AI_MODULES (6) | `item0_a/b` = "Entrance Camera (HuskyLens)" + CONNECTED/OFFLINE; color; empty state when `ai_count==0` | `E`: item → AI_DETAIL; `soft` → MAIN_MENU |
| AI_DETAIL (7) | `ptitle` = name; `pbadge` = CONNECTED/OFFLINE + color; `k0..v3` = Hardware/Port, Function, Last Result + time, Action; offline adds `Error: No response` | `E`: `soft` → AI_MODULES; `hint` → AI_ACTIONS |
| AI_ACTIONS (8) | `item0..3`: Test Recognition, View AI-Relay Rules, Reconnect Module, Disable/Enable Module | `E` OK: `CMD_AI_TEST` (query only, **never drives relays**), `CMD_AI_VIEW_RULES` (rule list screen/overlay), `CMD_AI_RECONNECT` (re-init/Update), `CMD_AI_DISABLE` |
| RELAY_CONTROL (9) | 8 cards `_n/_d` (relay names from configuration), `relay_sw0..7` = `relay_mask` bits; card color by ON/OFF + source (AUTO/MANUAL) | `E` `LV_EVENT_VALUE_CHANGED` on `relay_swN`: `CMD_RELAY_MANUAL(n, checked)`; refresh switches from the real snapshot (revert if rejected) |
| RELAY_SCHEDULE (10) | `v0` = "R1 - Door Lock"; `v1` = slot #; `v2` = "MTWTF--"; `v3` = "08:00 → 18:00"; `v4` = ENABLED/DISABLED + color | `E`: pick relay (item/‹›), pick slot, pick days (toggle 7 buttons), edit ON/OFF times (+/- buttons or keypad), toggle ENABLED; `soft` → Relay Control; `hint` → Relay Details |
| **RELAY_DETAILS (NEW, 16)** | `v`: Relay, State, Mode (AUTO/MANUAL), Controlled (Manual/Schedule/Program/AI Rule/Web App), Next action, Safe state, Pulse, Last action + time | `E`: `soft` → Schedule; `hint` → Relay Control; change Safe state / Pulse (if allowed) |
| STATUS_SYSTEM (11) | `pbadge` + color = READY/WARNING/ERROR; `k0..v3` = System, Program, AI, Relays, Warnings, Uptime, Firmware (extra rows or careful merging needed) | `E`: `soft` → MAIN_MENU; `hint` → STATUS_NETWORK |
| STATUS_NETWORK (12) | `k0..v3`: Wi-Fi + color, Signal (dBm), IP, Web App, AI Module + Interface, USB | `E`: `soft` → STATUS_SYSTEM; `hint` → STATUS_DIAG |
| STATUS_DIAG (13) | Normal: "No active errors", Last check PASS, Last error None; on error: active warnings, E201 + text + time + action, list items become Recheck/Acknowledge/View History | `E`: Run System Check → run the service self-test; Acknowledge → mark the error; Clear History → clear the ring buffer |
| SETTINGS (14) | 10 items; `pbadge` = 1/10 (or the item count) | `E`: Scan QR → QR_SCREEN; other items → their sub-screens (phase 5) |
| QR_SCREEN (15) | Current IP, random PIN (6 digits), expiry countdown (2–5 min), QR image (LVGL qrcode or canvas) | `E`: `soft` → SETTINGS; PIN expiry → auto-generate a new PIN + QR |
| **SETTINGS_* (NEW)** | Language, Date & Time (RTC), Network (Wi-Fi AP/STA), Display (brightness/rotation if HW allows), Device Name, Firmware Update, Device Information, Restart confirm, Factory Reset confirm | `E`: save configuration / `R_RTC_SVC_SetDateTime` / `R_SYS_SVC_SoftReset` / reset store |
| **WEB_STUDIO** | Web software running on a phone/laptop (not a TFT screen) - phases 6-7 | Out of firmware-UI scope |

**Font/language:** the sample text is English; the Montserrat font **has no Vietnamese diacritics**. A Vietnamese UI would need a subset font (Roboto/Be Vietnam Pro) swapped in EEZ; keeping English as in the NOTE needs nothing.

---

## 4. Phased code plan

Estimate: firmware UI (P1–P5) ≈ 8–11 man-days; Web App + engine + Flash/OTA (P6–P7) ≈ another 8–13 man-days. Every phase builds and is testable independently.

### Phase 0 - Preparation (0.5 day)

Tasks:
1. Add `APP_DEMO_APP 12` to `src/applications/inc/r_app_config.h`, add the branch in `R_APP_Main()` (`r_app_main.c`) and the `R_DEMO_App_Run()` prototype in `r_demo.h`. **Keep `APP_DEMO_SELECT = APP_DEMO_LCDTEST`.**
2. Create new files:
   - `src/applications/inc/r_app_model.h`
   - `src/applications/inc/r_app_runtime.h`, `src/applications/src/r_app_runtime.c`
   - `src/applications/inc/r_ui_adapter.h`, `src/applications/src/r_ui_adapter.c`
   - `src/applications/src/r_demo_app.c` (holds `R_DEMO_App_Run()`)
3. Update `Debug/src/applications/src/subdir.mk` with the 4 new objects (following the e2studio pattern exactly); if e2studio regenerates the makefiles, re-add them (note as with the old `lvgl_eez.mk`). Optionally split into `Debug/r_app.mk` + `-include r_app.mk` in `Debug/makefile` to resist overwrites.
4. Decide: service init order, refresh cadence, who owns touch (LVGL).

Criteria: `make -C Debug -j8 all` passes; `APP_DEMO_APP` compiles (when the selector is switched); the LCDTEST ELF is unchanged.

### Phase 1 - Model + Runtime + adapter skeleton, bind status bar/clock (1–1.5 days)

Files: `r_app_runtime.c`, `r_ui_adapter.c`, `r_demo_app.c`.

`r_demo_app.c`:
```c
void R_DEMO_App_Run(void)
{
    (void) R_APP_Runtime_Init();        /* display + LVGL first, services after */
    for (;;)
    {
        R_APP_Runtime_Loop5ms();        /* poll services + engine + lvgl_port_handler(5) */
        R_BSP_SoftwareDelay(5U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
```

`r_app_runtime.c` (skeleton):
```c
static uint32_t s_now_ms;

fsp_err_t R_APP_Runtime_Init(void)
{
    /* 1. Display first so the screen comes up early (like the hal_entry_bringup_all.c.bak backup) */
    if (FSP_SUCCESS != R_DISPLAY_SVC_Init()) { return FSP_ERR_NOT_OPEN; }
    lvgl_port_init();
    lvgl_port_handler(5U);

    /* 2. Services: each independent, failures warn instead of halting */
    (void) R_SYS_SVC_Init();
    (void) R_RELAY_SVC_Init();
    (void) R_BTN_SVC_Init();
    (void) R_RTC_SVC_Init();
    (void) R_CAMERA_APP_Init();  /* R_HUSKY_SVC_Init() - see phase 4 */
    /* Wi-Fi: init last because AT boot is slow; the idle_hook must pump LVGL/USB/RS485 */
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
    (void) R_BTN_SVC_Process(5U, &btn);       /* physical buttons (if any) */
    (void) R_RELAY_SVC_Process(5U, &relay);   /* required for pulses/anti-chatter */
    (void) R_SYS_SVC_Process(5U, &sys_status);
    s_app.btn_actions = btn.actions;

    /* other services: RTC read every 1 s; Husky every 200 ms; Wi-Fi line poll; ... */

    lvgl_port_handler(5U);                    /* LVGL owns touch */
    if ((s_now_ms - last_ui_ms) >= 200U)
    {
        last_ui_ms = s_now_ms;
        R_UI_Adapter_Refresh();
    }
}
```

`r_ui_adapter.c` - heap-churn-free label helper:
```c
static char s_txt[64];                 /* shared static buffer, copied right after formatting */
static void ui_set_text(lv_obj_t * lbl, char const * txt)
{
    if (NULL == lbl) { return; }
    if (0 != strcmp(lv_label_get_text(lbl), txt)) { lv_label_set_text(lbl, txt); }
}
```
> Note: **never** pass a temporary buffer pointer to `lv_label_set_text_static` (LVGL does not copy). Use `lv_label_set_text` (copies) and call only when the text changed; or give each label its own static buffer. Avoid calling every 200 ms for unchanged labels.

Shared status-bar binding for all 15 screens: each screen has a different prefix (`m_`, `home_`, `programs_`, ...), so build a pointer table:
```c
typedef struct { lv_obj_t * relay, * wifi, * ai, * ai_led, * clock; } sb_ptrs_t;
static sb_ptrs_t s_sb[] = {
    { objects.m_relay_cnt, objects.m_wifi, objects.m_ai, objects.m_ai_led, objects.m_clock },
    { objects.home_relay_cnt, objects.home_wifi, objects.home_ai, objects.home_ai_led, objects.home_clock },
    /* ... the other 13 screens ... */
};
```
Status colors (reuse the palette in screens.c): green `0x10b981`/`0x22c55e`, amber `0xf59e0b`, red `0xef4444`, gray `0x64748b`, white `0xf1f5f9`.

Acceptance criteria (adjusted to the actual P1 scope):
- Build `APP_DEMO_APP` passes (linked with LVGL + UI), the default `APP_DEMO_LCDTEST` build keeps its ELF (14,684 text / 0 data / 7,280 bss). With APP: 291,900 text / 236 data / 239,692 bss (source: `Debug/spi_ek_ra6m5_ep.elf`).
- HOME comes up after ~1–2 s; the 15 status bars track `R x/8` from `R_RELAY_SVC_Process()`; the `HH:MM` clock follows the DS1307 (read once per second).
- RTC fault/missing/unset → clock `--:--`, Home `SYSTEM WARNING` + red `WARNING` badge, Main Menu footer `SAR-000128 • Warning`, Diagnostics shows E100/E101; a readable RTC clears the warning by itself.
- Not done in P1 (per the P4/P5 plan): HuskyLens camera, CJM410 Wi-Fi → AI/Wi-Fi display `Not configured` (gray LED/icon) until P4/P5 update the snapshot.

> **Implemented (20/12/2026):** `r_app_model.h`, `r_app_runtime.h/.c`, `r_ui_adapter.h/.c`, `r_demo_app.c`; `r_app_config.h` gained `APP_DEMO_APP 12`; `r_app_main.c` + `r_demo.h` gained the `R_DEMO_App_Run()` branch; `Debug/src/applications/src/subdir.mk` gained 3 objects (`r_app_runtime`, `r_demo_app`, `r_ui_adapter`).
> Implementation notes: `R_APP_Runtime_Init()` returns `bool` (no FSP dependency in the header), the snapshot is the static `s_snap` (4,912 bytes), `s_rt` 96 bytes, the status-bar table `s_sb` 240 bytes; the adapter only calls `lv_label_set_text`/styles when the value changed (`.full` compare for colors) to avoid heap churn. Screen switching is P2 (currently `ui_init()` loads HOME, no touch events).

> **Implemented next, P2–P5 (20/12/2026):** rewrote `r_ui_adapter.c` for all 15 screens (touch + hardware-key navigation, row selection, 2 s amber toast replacing the hint, 10-item settings with a 5-row window + Date & Time editor + Device Info + double-press confirm, Diagnostics main/history paging + ACK, 5-row Relay Schedule editor, 5-minute QR PIN); added `r_app_engine.c/.h` (SAFETY > MANUAL > RULE > SCHEDULE priority, manual latch/override, 4 sample programs, 3 schedule slots/relay, next action) and extended `r_app_runtime.c/.h` (command queue, AI poll/reconnect, self-check, error log E100/E101/E102/E201, RTC set, restart/factory reset). Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **333,384 text / 240 data / 240,880 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**. Per-screen details: `docs/design/SMART_AI_RELAY_UI_SCENARIO.md`. P6–P7 (Web Studio/HTTP/Flash/OTA/WDT) still deferred.

> **Implemented next, Relay Details + pulse + safe state (20/12/2026):** added dynamic screen 16 `RELAY_DETAILS` built directly with LVGL in `r_ui_adapter.c` (`ui_rd_create`, `screens.c` untouched): EEZ-palette status bar/footer, 8 rows State / Mode / Controlled / Next action / Safe state / Pulse / Last action / Safe mode, touch + hardware-key navigation, shared toast; Relay Control card body/`SELECT` now opens Relay Details (card switches still toggle directly, hint `Schedule →` unchanged). Added model `relay_safe_mask`, `safety_active`; engine `R_APP_Engine_RelayPulse`, `RelaySafeSet`, `SafetySet` with diff-based `R_RELAY_SVC_SetMask()` writes (does not cancel other channels' pulses); runtime commands `RELAY_PULSE`, `RELAY_PULSE_DUR`, `RELAY_SAFE_SET`, `SAFETY_SET`, safe-state outputs before restart/factory reset. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **340,500 text / 240 data / 240,992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**. Safe state/presets/schedules/programs still RAM-only (Flash in P6).

> **Display layer via service added (21/12/2026):** added `R_DISPLAY_SVC_BlitRgb565()` (big-endian RGB565 stream for the LVGL framebuffer, no per-pixel conversion) to `r_display_service.h/.c`; `lvgl_port.c` now uses only `R_DISPLAY_SVC_BlitRgb565()` + `R_DISPLAY_SVC_TouchProcess()` (no direct `r_ili9341.h`/`r_touch.h` includes); `r_app_runtime.c` dropped direct `r_rtc.h`/`r_husky.h` includes (service headers only). Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **340,900 text / 240 data / 240,992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

> **Review fixes (22/12/2026):** `r_app_runtime.c` fixed the `runtime_weekday()` month-table index and clears `s_rt.rtc_valid` on RTC read failure; toasts `Relay busy - retrying` when `R_RELAY_SVC_SetMask()` is busy; `r_app_engine.c` handles overnight schedules by start day/carry, scans days −1..+7 for next action, adds `s_apply_pending` retry every tick; `r_relay_service.c` blocks duplicate pulses (`FSP_ERR_IN_USE`); fixed the `lvgl_port.h` comment. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **341,200 text / 240 data / 240,992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

> **AI Rule Engine driving relays + TFT AI_RULES screen (22/12/2026):** `r_app_model.h` gained `r_ai_rule_t[8]`, `ai_rule_active_mask`, `ai_rule_relay_mask`, `detect_count`, `detect_id_count[256]`; `r_app_engine.c` gained `engine_evaluate_ai_rules()` (WHEN AI connected/target present, IF match ID ANY/0/1..255 reaches `min_count`, THEN FOLLOW or rising-edge PULSE; RULE = program OR AI follow; seeds ID1→R1 pulse 3 s, unknown→R2 follow) and `R_APP_Engine_AiRuleSetField()`; `r_app_runtime.c` updates detections from every HuskyLens query (including unknown ID 0), command `R_APP_CMD_AI_RULE_SET`, clears detections when offline/disabled; `r_ui_adapter.c` gained dynamic screen 17 **AI_RULES** (6 shared rows for the 8-rule list and the 6-field editor, touch + hardware keys, live MATCH, toast) opened from AI_ACTIONS → `View AI-Relay Rules`; Relay Details shows `Controlled: AI Rule` / `Next action: AI rule active`; AI Detail shows the matching rule. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **347,904 text / 240 data / 242,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**. Rules/timers/counters still RAM-only (Flash in P6).

> **UI smoothness (22/12/2026):** `lvgl_port.c` uses the 1 ms SysTick (the `SysTick_Handler` ISR is built only for `APP_DEMO_APP`/`APP_DEMO_UI`) to feed a real LVGL tick; `lvgl_port_delay_ms()` waits with `__WFI()` instead of busy delays in `r_demo_app.c`/`r_demo_ui.c`; `r_app_runtime.c` measures real elapsed time via tick instead of a hard 5 ms step; flush has a zero-copy fast path when the panel is 320×240 matching the LVGL resolution (skips the scale buffer, bss −13.4 KB), large panels use an X-map table instead of division in the loop; `R_ILI9341_WriteRawStream()` sends RGB565 bytes already in wire order for 2 B/px panels; Relay Details/AI Rules dynamic screens open via `lv_scr_load()` (no 200 ms fade) to cut full-screen redraws. SPI is still blocking in 512 B chunks (the FSP DTC is not yet attached to `g_spi_master_cfg`, needs DTC config + async/double-buffered flush with a real board to test). Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

> **RGB565 icon set + async flush scaffold (22/12/2026):** added `src/applications/inc/r_ui_icons.h` + `src/applications/src/r_ui_icons.c` (14 icons 16×16/24×24, RGB565 big-endian bytes matching `LV_COLOR_16_SWAP=1`, chroma key 0x07E0); `r_ui_adapter.c` gained `ui_overlay_icon()`/`ui_apply_icon_overlays()` overlaying icons on the 15 status-bar home buttons, the 6 Main Menu tiles (replacing `?`) and the dynamic Relay Details/AI Rules status bars (home + AI), hiding the old glyph labels, without editing `screens.c`. Async scaffold: `R_ILI9341_WriteRawStreamAsync()` + `R_ILI9341_AsyncBusy()` (default `R_ILI9341_ASYNC_ENABLE=0`), `R_DISPLAY_SVC_BlitRgb565Async()`, double-buffer + `lv_disp_flush_ready()` callback in `lvgl_port.c` under `LVGL_PORT_ASYNC_FLUSH=0`; both macros compile-tested at =1 (EXIT=0, 0 warnings) then returned to 0; enabling async without DTC falls back to blocking. Default build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

> **PLC rule input/timer/counter extension (22/12/2026):** `r_app_model.h` gained the `R_APP_RULE_TARGET_INPUT_*` selectors (X1..X12 ON/RISE/FALL/OFF), `TIMER` (1/2/5/10/30/60 s), `COUNTER` (counts X rising edges) and snapshot `input_mask/input_rising/input_falling/input_ready`; `r_app_engine.c` gained `engine_rule_condition()` + `s_rule_timer_phase`/`s_rule_counter`, timers run on real elapsed time, counters emit an event at `min_count`; `r_app_runtime.c` initializes/polls `R_IOPIN_SVC` (optional, input rules inactive without pins) and passes elapsed into `R_APP_Engine_Tick()`; `r_ui_adapter.c` extended the Target in AI Rules (AI ID/ANY, X ON/RISE/FALL/OFF, Timer, Counter), keeping 6 fields. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 / 0 / 7,280**. Flash/Web/OTA/WDT/PIN still missing for lack of an FSP flash/WDT stack (to be added in the FSP Configurator).

> **Clock/SPI fix for the 2.8" ILI9341 (22/12/2026):** `ra_gen/bsp_clock_cfg.h` + `configuration.xml` moved the clock source from HOCO 20 MHz to **PLL 160 MHz** (XTAL 20 ÷2 ×16): ICLK 160 MHz, PCLKA 80 MHz, PCLKB kept at 10 MHz (div16) so UART/IIC/RTC baud tables are unchanged, PCLKC 5 MHz, PCLKD 20 MHz, BCLK 10 MHz, FCLK 5 MHz; USB UCLK stays PLL2 240/5=48 MHz. `ra_gen/hal_data.c` SPI0 `spck_div` changed to `spbr=1, brdv=0` → **20 MHz** (fallback if the panel misbehaves: spbr=2 ≈13.3 MHz or spbr=4 ≈8 MHz), `configuration.xml` bitrate 20 MHz. `r_touch.c/.h` gained a 1 µs bit-bang delay so XPT2046 is not oversped at 160 MHz CPU. Note: if the FSP Configurator regenerates, set the PLL ×16 source, the matching dividers and SPI 20 MHz again. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, **14,684 text / 0 data / 7,280 bss**. Real-board test still pending: LCDTEST (ILI9341-red phase) + APP_DEMO_APP + 4-corner touch.

### Phase 2 - Touch navigation + Home/Programs/AI/Status read-only (1.5–2 days)

Work in `r_ui_adapter.c`:
1. Event registration helper:
```c
typedef enum { UI_CMD_GOTO_HOME, UI_CMD_GOTO_PROGRAMS, /* ... */ UI_CMD_BACK, UI_CMD_NEXT } ui_cmd_t;

static void ui_click_cb(lv_event_t * e)
{
    ui_cmd_t cmd = (ui_cmd_t)(uintptr_t)lv_event_get_user_data(e);
    R_APP_Runtime_PostCommand(cmd, 0U);      /* never call services directly in callbacks */
}

static void ui_bind_click(lv_obj_t * obj, ui_cmd_t cmd)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, ui_click_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)cmd);
}
```
   - Tiles: `m_tile_home`, `m_tile_program`, `m_tile_ai`, `m_tile_relay`, `m_tile_status`, `m_tile_user` → `loadScreen(...)`.
   - Back buttons: `*_soft` (← Menu/List/...) of each screen; `*_btn_home` → MAIN_MENU.
   - Right/OK buttons: `*_hint` (Details →, Actions →, Schedule →, Connections →, Diag →) → the next screen.
   - `*_pbadge` / page: can map to the same `hint` to page.
2. Selectable lists (Programs, AI, Relay cards, AI actions, Program actions, Settings): the adapter keeps a per-screen `selected` cursor; update highlight styles (e.g. `lv_obj_set_style_bg_color(item, lv_color_hex(SEL), 0)`, borders) — store original colors to restore; simpler: change the selected item's text/border color.
3. Physical-key mapping: in refresh/commands read `btn_actions`: UP/DOWN change selection, SELECT = OK, BACK = soft, FRONT/HOME = `*_btn_home`.
4. Content refresh:
   - Programs: 4 items (or at most 4 shown per page), state colors; if `prog_count==0` set item0_a/b to "No program configured" / "Scan QR code to create a program on Web App" and hide item1..3 (`lv_obj_add_flag(item, LV_OBJ_FLAG_HIDDEN)`).
   - Program detail: dynamic from `prog_selected`; when the AI is offline and the program uses AI → state STOPPED, reason.
   - AI modules/detail: CONNECTED/OFFLINE states + empty state.
   - Status System/Network/Diag: the exact NOTE fields (add the System, Signal, USB rows); Diagnostics runs its self-check when opened or when Run System Check is pressed: checks `R_*_SVC_IsReady()`, records `last_check_pass`.
5. Anti double-refresh: call `lv_label_set_text` only on change; refresh immediately after a screen/command change.

Criteria: every tile/button is tappable; Home/Programs/AI/Status show real data; unplug/replug camera & Wi-Fi changes state within ≤ 1 s; an AI error raises a warning + Diagnostics E201.

### Phase 3 - Real Relay Control + source priority + Relay Details + Weekly Schedule (2–3 days)

1. **Arbitration in `r_app_engine.c`** (shared by all sources):
```c
/* Per relay: request per source; the highest-priority source wins. */
typedef struct { bool req[R_SRC_COUNT]; } relay_arb_t;
/* Order: SAFETY > MANUAL > RULE > SCHEDULE */
static uint8_t relay_effective_mask(void);
static void    relay_apply(uint8_t want_mask);   /* R_RELAY_SVC_SetMask(want, changed) */
```
   - On a manual UI command (`CMD_RELAY_MANUAL(ch,on)`): set `req[MANUAL]` for that channel (cleared when a program/schedule takes over per the agreed rule), write `relay_src[ch]=MANUAL`, `last_action="Manual"`, update the snapshot.
   - Schedule/rules set `req[SCHEDULE]`/`req[RULE]`; safety (fault, emergency stop, watchdog) sets `req[SAFETY]=safe_mask` and wins over everything.
   - `R_RELAY_SVC_PulseChannel()` for relay pulses; track `pulsing_mask` from `R_RELAY_SVC_Process`.
2. **Relay Control**: attach `LV_EVENT_VALUE_CHANGED` to the 8 switches:
```c
static void ui_sw_cb(lv_event_t * e)
{
    lv_obj_t * sw = lv_event_get_target(e);
    uintptr_t ch = (uintptr_t)lv_event_get_user_data(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    R_APP_Runtime_PostCommand(UI_CMD_RELAY_MANUAL, (uint32_t)((ch << 1) | (on ? 1U : 0U)));
}
```
   Refresh reapplies `LV_STATE_CHECKED` from `relay_mask` (use `lv_obj_add_state/clear_state`; avoid event loops with an `s_updating` flag).
3. **Relay configuration**: `relay_name[8]` defaults from the NOTE; stored so the Web App can edit them (phase 6).
4. **RELAY_DETAILS (screen 16)**: add it to the EEZ project (if an `.eez` file exists) and re-export; otherwise build a dynamic screen in `r_ui_extra.c` (same 320×240 size and style; `loadScreen` cannot be used because the ScreensEnum is fixed — use `lv_scr_load_anim(s_extra_relay_details, ...)` and let the adapter manage its own `active_screen`; or overlay it on `objects.relay_schedule`). Content per the §3 table.
5. **Weekly Schedule editor** (RAM only first, Flash in phase 6):
   - Edit state in the adapter: `relay_idx` (‹ ›), `slot` (1..3), `field` (days / on_h / on_m / off_h / off_m / enabled).
   - Touch: tap `v0` changes relay; `v1` changes slot; `v2` 7 day buttons (M T W T F S S) toggle; `v3` picks ON/OFF then +/-; `v4` toggles; `soft` = save & back to Relay Control; `hint` = Relay Details.
   - The engine checks the current minute every 10 ms (from `R_RTC_SVC_GetDateTime`): if `enabled` + day matches + ON time → set `req[SCHEDULE]` channel ON, `last_action="Schedule -> R1 ON"`; OFF time → OFF; compute `next_action` for the Details screen.
   - Weekly schedules apply only with a valid RTC; invalid RTC → SCHEDULE never runs + warning.

Criteria: toggling each relay on screen drives the right channel; schedule ON/OFF fires on the right minute; manual beats schedule; Stop/fault → safe state; Relay Details shows the correct source + next action.

### Phase 4 - Program + AI (2–3 days)

1. **Program store + state** (`r_app_store.c`): 4 sample programs (Office Mode, Home Security, Night Mode, Machine Access) with NOTE initial states; store relay mask, schedule, AI flag, rule count.
   - `PROGRAM_ACTIONS`: Start/Resume → `PGM_RUNNING`; Stop → `PGM_STOPPED` + relays to safe; Enable/Disable → toggle.
   - An AI-using program with the AI offline → `PGM_STOPPED` + reason "AI connection lost" + warning E201 (as in NOTE p4, p13).
2. **AI** (HuskyLens first; keep the `r_ai_info_t` module shape so OpenMV/others can be added later per NOTE p22):
   - `R_HUSKY_SVC_Update(R_HUSKY_SVC_QUERY_ALL, &snap)` every 200 ms in the runtime (not in the UI); map `result_count`, `last_status`, `active_algorithm` → snapshot; read `R_HUSKY_SVC_GetResult(i)` for the last result.
   - `CMD_AI_TEST`: call update + show results on AI_DETAIL, **never** send relay commands (per the NOTE: "Test Recognition does not drive real relays"). Optionally set a `test_mode` flag so the engine ignores AI rules while testing.
   - `CMD_AI_VIEW_RULES`: open an overlay/list of the AI–Relay rules (from engine/store).
   - `CMD_AI_RECONNECT`: re-call `R_HUSKY_SVC_Init()` (or close/open) — controlled, non-blocking; record CONNECTING → CONNECTED/OFFLINE.
   - `CMD_AI_DISABLE`: set `enabled=false` → state NOT_CONFIGURED/disabled, excluded from rules.
   - Note: the first `R_HUSKY_SVC_Init()` can block for a few hundred ms → call it after the UI is up (idle step), warn on failure.

Criteria: Start/Stop/Disable changes program state + real relays; unplugging HuskyLens while an AI program runs → STOPPED + reason + E201; Test Recognition never changes relays; Reconnect restores CONNECTED.

### Phase 5 - Settings, dynamic QR, Wi-Fi provisioning (2–3 days)

1. **Settings sub-screens** (dynamic screens in `r_ui_extra.c` or EEZ additions):
   - `Date & Time`: show/set `r_rtc_datetime_t` via `R_RTC_SVC_SetDateTime` (+/- buttons or a simple keypad).
   - `Device Name`: edit the `SAR-000128` string (stored).
   - `Device Information`: firmware, FSP version, MCU UID (`R_SYS_SVC_GetInfo`), memory, reset reason.
   - `Display`: if HW allows (BL not wired to a GPIO → decide what is adjustable; possibly rotation/theme display only).
   - `Language`: display-only if English is kept; a Vietnamese addition needs a new font.
   - `Firmware Update` / `OTA`: phase 7.
   - `Restart Device`: confirm dialog → `R_SYS_SVC_SoftReset()` (register a pre-reset callback so relays reach safe state).
   - `Factory Reset`: clear the store + load defaults + reset.
2. **Dynamic QR**: enable `LV_USE_QRCODE 1` in `lv_conf.h` (or draw QR via canvas) + use a URL like `http://<ip>/studio?pin=<6 digits>`; generate a random PIN (RNG from UID/tick), 2–5 min expiry, on-screen countdown; auto-generate a new code on expiry; refresh QR_SCREEN every second.
3. **Wi-Fi**: use `R_CJM410_SVC_StartSoftApTcpServer()`/`ConnectStation()`; AP state (SSID/pass) shown on Network/QR; read RSSI/IP via AT (add IP/RSSI getters in `r_cjm410` if missing); update `wifi_state`, `wifi_rssi_dbm`, `ip` every 1–2 s (never block the UI loop).

Criteria: changing the RTC time from the UI changes the clock; Restart works; scanning the QR yields the right IP + PIN; an expired PIN regenerates; Wi-Fi AP/STA comes up and shows correctly in Connections.

### Phase 6 - Web Studio + Rule Engine + safe upload + Flash storage (5–8 days)

The biggest part; split firmware and web:
1. **Firmware `r_app_engine.c`** - WHEN–IF–THEN Rule Engine:
   - Block model: Trigger (Digital Input change, AI event, AI count, Timer/Schedule, Boot, AI error/lost), Condition (Input ON/OFF, >, <, =, Confidence ≥ threshold, time/day, Relay ON/OFF, AI Ready/Offline, AND/OR/NOT), Action (Relay ON/OFF, Relay Pulse, Relay ON after delay, Stop program, Switch program, Log event/warning, Reset counter).
   - Standardized AI result: `{module_id, event, class, count, confidence, status, error, timestamp}`.
   - Limits: 20 programs, 20 blocks/program, bounded timer/counter, pulse min/max (e.g. 50 ms–60 s), per-relay safe state.
   - 10 ms scan cycle: read inputs (IOPIN when pins exist), AI events, timers/counters → evaluate → write `req[RULE]` → arbitration → relays.
2. **Web API** (`r_app_web.c`): an internal HTTP/WebSocket server over the CJM410 TCP connection (AT sockets) or AP mode; proposed endpoints:
   - `POST /api/login` (temporary PIN) → token; `GET /api/status`; `GET /api/config`; `POST /api/config/validate`; `POST /api/config/upload`; `POST /api/simulate`; `GET /api/monitor` (poll/WS); `POST /api/relay/{n}`; `GET /api/errors`.
   - Safe upload: receive JSON → validate (schema + limits + valid relay/AI references) → save the old copy (backup) → write the new copy to Flash → verify (read back + CRC) → trial-run → on failure auto-restore the old copy + report the error; only report "Program running" after a successful check.
3. **Storage**: add FSP Data Flash (8 KB) or a code-flash sector / external QSPI — 20×20 blocks exceed 8 KB, so the location must be decided; header format (magic, version, length, CRC16) + JSON/compressed binary; write only when stopped or on Upload.
4. **Web Studio** (separate repo/folder, plain HTML/JS, no cloud): layout per NOTE p23 — Project tree (Device, Device Configuration, Main Program, AI Modules, Digital Inputs, Relay Outputs, Weekly Schedule, Diagnostics), Block Library (Triggers/Conditions/Logic/Timer-Counter/Actions), drag-and-drop workspace & block wiring, Properties (Name, Description, Block Type, Configuration, Advanced, Diagnostics), Online Monitor (Status/Value/Details/Time), Error List, Toolbar (New/Open/Save/Validate/Simulate/Upload/Download/Undo/Redo/Run/Stop/Monitor). Project save/open files; AP/STA; temporary-PIN login expiring in 2–5 min.
5. **Device integration**: the TFT UI shows the program/rule-count/schedule list loaded by the Web App; "Running/Ready/Stopped/Disabled/Error" states stay in sync.

Criteria: Studio creates a WHEN–IF–THEN program (e.g. NOTE p19: WHEN AI detects Product Defect / IF Confidence ≥ 90% AND Input 1 = ON / THEN Relay 3 ON 500 ms), Validate → Simulate → Upload → runs for real → power-cycle keeps the configuration; an invalid upload is rejected and the old copy kept.

### Phase 7 - Diagnostics, watchdog, OTA, security, cleanup (3–5 days)

- WDT: add a WDT instance in the FSP Configurator (currently no `g_wdt*` in `hal_data.h`), refresh when the scan cycle is timely; timeout → reset → relays to safe.
- Error log ring buffer (E201 AI lost, step/rule timeout, UART/I2C/SPI errors, upload failures) + a full Diagnostics screen.
- OTA: firmware update over the Web App/Wi-Fi, image authentication (signature/hash), write to the alternate/backup area, rollback on boot failure; progress/Reset shown in Settings.
- Security: expiring random PIN, session tokens, login attempt limits, AP password change; replace the USB VID `0x045B` with a private VID.
- Cleanup: trim LVGL fonts, batch label refreshes, check RAM/Flash, fix the bridge service (if 2 USB ports are needed), touch calibration (OPEN-009), RGB/BGR (MADCTL bit 0x08 — TEST-HW-002).
- NOTE roadmap: Prototype (Wi-Fi + basic Web + 8 relays) → Alpha (WHEN-IF-THEN, Timer/Counter, AI Event) → Beta (Upload/Monitor/Simulation/project save/recovery) → Pilot (real HuskyLens/OpenMV) → Commercial (security, OTA).

---

## 5. Expected file list

| File | Type | Content |
|---|---|---|
| `src/applications/inc/r_app_model.h` | New | Snapshot, enums, limits (§2) |
| `src/applications/inc/r_app_runtime.h`, `src/applications/src/r_app_runtime.c` | New | Service init, 5 ms loop, command queue, 200 ms refresh |
| `src/applications/src/r_ui_adapter.c` (+ `.h`) | New | Binds `objects.*`, event callbacks, selection, colors/visibility, refresh |
| `src/applications/src/r_ui_extra.c` (+ `.h`) | New | Relay Details, Settings sub-screens, confirm dialogs, dynamic QR |
| `src/applications/src/r_app_store.c` (+ `.h`) | New | RAM config + Flash + backup/rollback (phase 6) |
| `src/applications/src/r_app_engine.c` (+ `.h`) | New | Arbitration, schedule, WHEN-IF-THEN rule engine |
| `src/applications/src/r_app_web.c` (+ `.h`) | New | HTTP/WS API, PIN auth (phase 6) |
| `src/applications/src/r_demo_app.c` | New | `R_DEMO_App_Run()` for `APP_DEMO_APP` |
| `src/applications/inc/r_app_config.h` | Edit | Add `APP_DEMO_APP 12` (keep `APP_DEMO_SELECT`) |
| `src/applications/src/r_app_main.c`, `inc/r_demo.h` | Edit | New demo branch |
| `Debug/src/applications/src/subdir.mk` (or `Debug/r_app.mk` + `Debug/makefile`) | Edit | Add new objects; remember to re-add if e2studio regenerates |
| `src/third_party/lvgl/lv_conf.h` | Edit | `LV_USE_QRCODE 1` (phase 5) |
| `src/ui/core/**` | **Do not edit** in the early phases | Re-export from EEZ only when deliberately adding screens (needs the `.eez` file) |
| Web Studio (separate folder/repo) | New | Drag-and-drop HTML/JS, upload/download, monitor (phase 6) |

Build convention: when adding a new `.c` file, remember the include paths (currently `src/applications/inc`, `src/ui/core/inc`, `src/third_party`, ... are already in subdir.mk). Check build:
`make -C "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug" -j8 all` (Debug must have `-ffunction-sections`/`-fdata-sections`).

---

## 6. Risks / decisions to settle before coding

| # | Issue | Proposal |
|---|---|---|
| 1 | No EEZ project file (`.eez`) in the repo, only the C export | Get the `.eez` file to add RELAY_DETAILS + Settings sub-screens; without it, build dynamic screens in `r_ui_extra.c` (never edit `screens.c`) |
| 2 | UI language: NOTE samples are English, users are Vietnamese | Keep English as sampled (no new font needed); Vietnamese would require a diacritic subset font |
| 3 | Screen blank due to a HW D/C fault | UI testable only via RTT/log until the board is fixed or the 2.8" ILI9341 is replaced (see the display purchase note) |
| 4 | No Flash/WDT instance in the FSP Configurator yet | Add Data Flash (8 KB) or QSPI; size for 20 programs×20 blocks; add WDT in phase 7 |
| 5 | CJM410 Wi-Fi is AT-command based, no HTTP/WS server | Decide the Web App model: MCU server over AT sockets (polling) or AP; where the HTML/JS lives (2 MB code flash / external flash) |
| 6 | XPT2046 touch calibration (OPEN-009), RGB/BGR (TEST-HW-002) | Calibrate on the board once the panel works; check red/blue colors |
| 7 | `R_HUSKY_SVC_Init()`, Wi-Fi init can block | Call after the UI is up; use an idle hook pumping LVGL/USB/RS485 like the old backup |
| 8 | 12-channel IOPIN has no FSP pins yet | "Digital Input" rules temporarily use the 7 buttons; enable IOPIN once schematic/pins exist |
| 9 | RAM with the UI built: bss ~228 KB (LVGL 192 KB pool + 425 widgets) | Fine within 512 KB; watch `LV_MEM_SIZE` when adding dynamic screens; trim fonts at project end |
| 10 | Web App/rule engine differs from the older `docs/design/PLC_DESIGN.md` model | Use this document as the baseline; keep `PLC_DESIGN.md` as a historical document, revisit at phase 6 |

---

## 7. Recommended execution order

1. **P0 → P1 → P2** seamlessly: a living UI (clock, relay count, AI/Wi-Fi states, touch navigation) — visible results immediately.
2. **P3**: real relay control + schedule + Relay Details (highest user value).
3. **P4**: Program + AI (HuskyLens) — complete the Program/AI screen group per the NOTE.
4. **P5**: Settings + QR/PIN + Wi-Fi.
5. **P6 → P7**: Web Studio + rule engine + Flash + OTA/WDT (the big block; split into its own sprint, decide §6 items first).

## Implementation update 2026-12-22 - D1-UI-003 / D1-PLC-002

- Added 18th dynamic screen **Program / Storage** as the dedicated save/load status hub (D1-UI-003).
- `snapshot.dirty_program` / `snapshot.dirty_settings` added; `R_APP_CMD_SAVE_CONFIG` arg target (`0=ALL`, `1=PROGRAM`, `2=SETTINGS`); storage record stays single A/B schema v2 record.
- AI/PLC Rules editor expanded to 21 scrolling fields (6-row window): Enabled, Target, Min/Preset, Compare, Compare val, Relay, Action, Pulse/Time, Retentive, AND X1-X12.
- Settings list row 5 now opens Program/Storage instead of immediate Save Config; row 6 stays Load Config.
- Model/engine changes: `r_ai_rule_t` adds `and_mask`, `compare_op`, `compare_value`, `retentive`; storage schema v2; `r_app_storage` validate updates; `r_app_engine` compare/AND/retentive evaluation.
- Build frozen: APP 374,360/240/234,792; LCDTEST 14,588/0/7,296; selector `APP_DEMO_LCDTEST`.

### 2026-12-22 state machine + AI Rules list fix

- AI Rules list refresh no longer hides rows after populating them (bug fix found during logic review).
- Application state is exposed in snapshot (`app_state`, `app_prev_state`, `app_transition_count`) from `r_app_state_machine.c`.
- Save/load dirty flags and separate Save Program/Save Settings remain as implemented (D1-UI-003).

### 2026-12-22 gap closure - dirty markers

- `*`/UNSAVED markers now shown on Programs list/detail, AI Rules list/editor, Relay Schedule, Relay Details, Settings badge and Program/Storage.
- Program/Storage screen now shows P/S independent slots/sequences (schema v3), non-blocking save status (`SAVING...`), and separate Save Program/Save Settings.
- Self-test results available through Diagnostics System Check `[D1][TEST]`.
