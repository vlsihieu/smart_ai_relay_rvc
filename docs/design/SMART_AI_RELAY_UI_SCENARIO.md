# Smart AI Relay UI Scenario (as-built P2–P5)

| Item | Value |
|---|---|
| Date | 20/12/2026 |
| Scope | The existing 15 EEZ screens + 3 dynamic screens (**Relay Details**, **AI Rules**, **Program/Storage**) built directly with LVGL in the adapter; `screens.c` / `screens.h` / `ui.c` untouched |
| Core files | `r_ui_adapter.c`, `r_app_engine.c`, `r_app_runtime.c`, `r_app_model.h` |
| Demo selection | `APP_DEMO_APP` (the repo default remains `APP_DEMO_LCDTEST`) |
| Original plan | `docs/design/SMART_AI_RELAY_UI_PLAN.md` |

> The TFT was blank at the time due to a D/C hardware fault (a replacement 2.8" ILI9341 module was on order); everything below was verified by clean builds + ELF sizes, not yet filmed on the board.

---

## 1. Control architecture

```
User (touch / 7 hardware keys)
        │
        ▼
r_ui_adapter.c  ── PostCommand(cmd, arg) ──►  r_app_runtime.c (command queue)
        │                                            │
        │ reads snapshot (read-only)                 ▼
        └──────────────────────────────  r_app_engine.c (relay arbiter, program, schedule)
                                                     │
                                                     ▼
                                            R_RELAY_SVC_* / R_RTC_SVC_* / R_HUSKY_SVC_* / R_SYS_SVC_*
```

- 5 ms cooperative loop: `runtime_drain_commands()` → poll buttons → `R_RELAY_SVC_Process()` → uptime → AI → RTC (1 s) → `R_APP_Engine_Tick()` → toast → `R_UI_Adapter_ProcessInput()` → `lvgl_port_handler(5)` → `R_UI_Adapter_Refresh()` every 200 ms.
- LVGL callbacks **only** navigate (`ui_goto`) or call `R_APP_Runtime_PostCommand()`; they never call drivers directly.
- Refresh writes text/colors only when the value changed (string compare and color `.full`) to avoid LVGL heap churn.

## 2. Navigation map

```
                         ┌──────────── HOME ◄────────────┐
                         │  (soft/hint/FRONT → MAIN_MENU)│
                         ▼                               │
                    MAIN_MENU (6 tiles) ─────────────────┘
   ┌──────────┬────────────┬────────────┬──────────────┬──────────────┐
   ▼          ▼            ▼            ▼              ▼              ▼
 HOME     PROGRAMS     AI_MODULES   RELAY_CONTROL  STATUS_SYSTEM  SETTINGS
             │            │            │  │  │        │   │          │  │
             ▼            ▼            │  │  ▼        │   ▼          │  ▼
      PROGRAM_DETAIL  AI_DETAIL        │  │ RELAY_    │ STATUS_NETWORK QR_SCREEN
             │            │            │  │ SCHEDULE  │      │
             ▼            ▼            │  │           │      ▼
      PROGRAM_ACTIONS AI_ACTIONS       │  └───────────┘  STATUS_DIAG
             (dynamic Relay Details ◄──┘  soft/BACK to    ├─ MAIN
              soft/BACK → Relay Control)                  └─ HISTORY (3 rows/page)
```

- `RELAY_DETAILS` is dynamic screen 16 (not in `ScreensEnum`/`objects`); `soft`/`BACK` → `RELAY_CONTROL`; `FRONT`/home icon → `MAIN_MENU`.
- `RELAY_CONTROL`: card body or `SELECT` → `RELAY_DETAILS`; the switch on the card still toggles the relay directly; hint `Schedule →` → `RELAY_SCHEDULE`.

General rules:

| Action | Touch | Hardware keys |
|---|---|---|
| Previous screen / soft key | `*_soft` label | `BACK` (S6) |
| Primary action / move right | `*_hint` label | `SELECT` (S5) or arrows + `SELECT` |
| To Main Menu | home icon on the title bar (`*_btn_home`) | `FRONT` (S7) |
| Move selection | tap the row/tile/card directly | `UP/DOWN/LEFT/RIGHT` (S1–S4); the first key press sets `s_hw_focus = true` to show the focus border/cursor |
| Toast | — | — |

- **Toast**: `R_APP_Runtime_ShowToast()` or a runtime command result writes `snapshot.toast` + `toast_ms = 2000`. The `*_hint` label of the open screen shows the toast in deep petrol (`UI_COLOR_TOAST`); after 2 s it returns to the default hint text in petrol blue (`UI_COLOR_HINT`). Inactive screens always show their default hint.
- **Status colors** (Siemens light theme since 2026-12-24, via the `UI_COLOR_*` palette): muted green `0x1E7A46` (Connected/RUNNING/READY/ON), dark amber `0x9A6B00` (Connecting/STOPPED/pending-confirm/≤30 s PIN), muted red `0xB3261E` (Disconnected/ERROR/WARNING/overdue), gray `0x8496A0` (Disabled/Not configured), petrol blue `0x007A87` (focus/hint). (The original dark theme used bright Tailwind accents; see the dated build notes in §6.)
- **Row selection**: selected row background `0xD8E9EE` with petrol border `0x007A87`; idle rows white `0xFFFFFF`, border `0xB9CDD6`.
- **Relay card**: ON background `0xE2EFE6` (pale green tint) with green border; OFF white `0xFFFFFF`; hardware-key focus border petrol `0x007A87`.
- **Main Menu tile**: idle white `0xFFFFFF` / border `0xB9CDD6`; hardware-key focus background `0xD8E9EE` / border `0x007A87`.
- All text is ASCII + UTF-8 glyphs `→` (`\xE2\x86\x92`), `•` (`\xE2\x80\xA2`), `←` (`\xEF\x81\x93`), `→` (`\xEF\x81\x94`); the Montserrat 10/12 fonts have no Vietnamese diacritics.

## 3. Per-screen details

### 3.1 MAIN_MENU
- 6 tiles (3 columns × 2 rows): Home, Programs, AI Modules, Relay Control, Status, Settings.
- Tap a tile or `SELECT` while focused → open the matching screen.
- Hardware keys: `LEFT/RIGHT` change column (wrapping), `UP/DOWN` toggle row.
- Footer `m_soft`: `<device_name> • <Ready|Warning|Error>` (red on Warning/Error).
- Hint `m_hint`: `Select a function`; tapping the hint opens the focused tile.

### 3.2 HOME (System Overview)
- `home_ptitle` / `home_pbadge`: `SYSTEM READY`/`READY` (green title), `SYSTEM WARNING`/`WARNING` (red), `SYSTEM ERROR`/`ERROR` (red).
- `home_v0` (Program): priority RUNNING > ERROR > STOPPED > READY > DISABLED, formatted `Office Mode • READY`, colored by state; empty: `No program configured`.
- `home_v1` (AI): `Connected / Connecting... / Disconnected / Not configured` + color.
- `home_v2` (Active Relays): `x/8 ON`.
- `home_v3` (Network): `Wi-Fi Connected / Connecting... / Wi-Fi Disconnected / Wi-Fi not configured`.
- `home_v4` (Last Event): `<last_event> <HH:MM>` or `No events yet`.
- Tap the 5 shortcut rows: v0 → PROGRAMS, v1 → AI_MODULES, v2 → RELAY_CONTROL, v3 → STATUS_NETWORK, v4 → STATUS_DIAG. Hardware keys: Up/Down move the `>` cursor over the same 5 rows, SELECT opens the highlighted shortcut.
- Soft/Hint `Menu →` or `SELECT`/`BACK` → MAIN_MENU (with the key cursor active, the hint becomes `Open →`).

### 3.3 PROGRAMS
- 4 rows (item0..3) per page: program name + state (`RUNNING` green, `READY` primary, `STOPPED` amber, `DISABLED` gray, `ERROR` red).
- Badge `running/total`; rows beyond `prog_count` hidden; empty: `No program configured`. The cursor is absolute over all programs (the 4-row window follows it), LEFT/RIGHT page by 4 — programs past the first four are reachable by keys and touch alike.
- Tap a row or hint `Details →` / `SELECT` → select the program (`SelectProgram`) → PROGRAM_DETAIL.
- `UP/DOWN` cycles through all programs; soft/`BACK` → MAIN_MENU.

### 3.4 PROGRAM_DETAIL
- Title = uppercase program name; badge = state (colored).
- `v0` Schedule, `v1` AI (`Not used` gray / `Connected` green / `Connecting...` amber / `Offline` red / `Not configured` gray), `v2` `<rules> rules • R1, R2...` (or `No relays`).
- `k3`/`v3`: when `STOPPED` with a reason → `Stop Reason` + reason (amber); otherwise `Last Run` + `Today HH:MM` / `Never`.
- Hint `Actions →` or `SELECT` → PROGRAM_ACTIONS; soft/`BACK` → PROGRAMS.

### 3.5 PROGRAM_ACTIONS
- 3 rows: `Start / Resume Program` (b `OK` green if enabled and not running, `ACTIVE` if running, `--` if disabled), `Stop Program` (b `OK` amber if running, else `--`), `Enable Program` / `Disable Program`.
- Tap a row or hint `OK: Run` / `SELECT` → post `PROGRAM_START` / `PROGRAM_STOP` / `PROGRAM_TOGGLE_ENABLE` with `prog_selected`.
- Badge = uppercase program name. Soft/`BACK` → PROGRAM_DETAIL.

### 3.6 AI_MODULES
- 1 row: `Entrance Camera (HuskyLens)` + state badge (`CONNECTED`/`CONNECTING...`/`DISCONNECTED`/`NOT CONFIGURED`).
- Badge `connected/total`; empty: `No AI module configured`.
- Tap the row / hint `Details →` / `SELECT` → `SelectAi(0)` → AI_DETAIL. Soft/`BACK` → MAIN_MENU.

### 3.7 AI_DETAIL
- Uppercase title, badge = state or `DISABLED`.
- `v0`: `<module> • <iface>` (e.g. `HuskyLens • UART`); `v1`: function (`Face Recognition`); `v2`: latest result `ID 01 (11:58)` when Connected, `Waiting for response...` when Connecting, error (`No response`) when Offline, `Disabled`/`Not configured`; `v3`: `R1 ON/OFF` (action relay) or `--`.
- Hint `Actions →` / `SELECT` → AI_ACTIONS; soft/`BACK` → AI_MODULES.

### 3.8 AI_ACTIONS
- 4 rows: `Test Recognition`, `View AI-Relay Rules`, `Reconnect Module`, `Disable Module` / `Enable Module`; badge `4/4`.
- Tap a row or hint `OK: Select` / `SELECT`: `AI_TEST` / open the dynamic **AI_RULES** screen / `AI_RECONNECT` / `AI_TOGGLE_ENABLE`.
- `Test Recognition` only reads HuskyLens results and **never drives relays**. Soft/`BACK` → AI_DETAIL.

### 3.9 RELAY_CONTROL
- 8 relay cards (2 columns × 4 rows): `R1..R8`, relay names (`Door Lock`, `Alarm Siren`, `Reject Pusher`, `Work Light`, `Fan 1`, `Conveyor`, `Valve A`, `Spare`), state switches.
- Tap a card body or `SELECT` → open **RELAY_DETAILS** for the selected relay (`s_relay_sel`).
- Tap a switch → post `RELAY_MANUAL(ch, switch state)` directly (does not open details). The adapter syncs switches from `snapshot.relay_mask` (flag `s_sw_syncing` prevents loops).
- Hardware keys: `UP/DOWN` change row (wrapping), `LEFT/RIGHT` pick column 0/1; focus border in petrol blue.
- Badge `x/8 ON`; hint `Schedule →` → RELAY_SCHEDULE (carrying `s_relay_sel`); soft/`BACK` → MAIN_MENU.

### 3.10 RELAY_DETAILS (dynamic screen 16, built with LVGL in the adapter)
- `ui_rd_create()` creates it once at `R_UI_Adapter_Init()`: 320×240 root on the screen tint (`UI_COLOR_SCREEN_BG`), 26 px status bar (home button, `Relay Details`, `R x/8`, Wi-Fi icon, `AI` + LED, clock), 26 px footer (`← Control` soft, `Pulse →` hint or 2 s toast), title `R<n>  <RELAY NAME>` + state badge (`ON` green / `OFF` gray / `PULSE` amber / `SAFE ON|OFF` amber). `screens.c` untouched; screen state lives in `s_rd_active`, `s_rd_channel`, `s_rd_sel`.
- 8 selectable rows (y = 46 + 20·i, 19 px high; focus background `UI_COLOR_SEL_BG` / border `UI_COLOR_HINT`):
  0. `State`: `ON`/`OFF` (amber while pulsing) — from the real `relay_mask` after `R_RELAY_SVC_Process()`.
  1. `Mode`: `MANUAL` (current source is manual), `AUTO` (Program / Weekly Schedule), `SAFETY` (global safe mode), `PULSE` (pulse running).
  2. `Controlled`: `Manual`, `Program: <name>` (running program), `Weekly Schedule`, `Pulse timer`, `Safe state`.
  3. `Next action`: `relay_next_action[ch]` (e.g. `Mon OFF 18:00`), `RTC not set`/`No schedule` gray-amber; while pulsing: `Auto OFF after pulse`; in safe mode: `Safe mode active`.
  4. `Safe state`: `ON`/`OFF` — this relay's configured safe state (`relay_safe_mask`, default OFF).
  5. `Pulse`: duration preset (`500 ms`, `1 s`, `2 s`, `5 s`, `10 s`) or `Pulsing <dur>` while running.
  6. `Last action`: `<action>  <HH:MM>` (e.g. `Schedule -> ON  08:00`, `Manual -> ON  --:--`) or `None`.
  7. `Safe mode`: `ACTIVE` (amber) / `OFF` (gray) — the global SAFETY mode.
- **Pulse**: tap the Pulse row / hint `Pulse →` / `SELECT` on row 5 → post `RELAY_PULSE(ch, preset)`; the engine accepts it only when the relay is OFF and not in safe mode, calls `R_RELAY_SVC_PulseChannel(ch, ms)`, records `relay_pulse_ms[ch]`, last action `Pulse <dur> -> ON`, event `R<n> <name>: pulse <dur>`. `R_RELAY_SVC_Process()` auto-releases at timeout; the runtime reads `pulsing_mask` into `relay_pulse_mask`. `LEFT/RIGHT` on the Pulse row changes the preset (posts `RELAY_PULSE_DUR`). Relay already ON → toast `Relay is already ON`; safe mode → `Exit safe mode first`.
- **Per-relay safe state**: tap the Safe state row / `SELECT` / `LEFT`(OFF)–`RIGHT`(ON) → post `RELAY_SAFE_SET(ch, on|off)` → engine updates `relay_safe_mask`; applied immediately to the output if safe mode is ACTIVE. The safe state is used when safe mode is on and before restart/factory reset.
- **Global safe mode**: tap the Safe mode row / `SELECT` / `LEFT`(release)–`RIGHT`(apply) → post `SAFETY_SET(0|1)` → `R_APP_Engine_SafetySet()`: applying forces every channel to `relay_safe_mask`, cancels pulses (`SetMask(..., 0xFF)`), clears manual latches/overrides, stops the running program; releasing returns control to MANUAL/RULE/SCHEDULE. In safe mode: manual relay toggles, pulses and program starts are refused (`Exit safe mode first`).
- **Hardware keys**: `UP/DOWN` select rows 0..7 (wrapping); `LEFT/RIGHT` act per row (State OFF/ON, Safe state OFF/ON, Pulse preset down/up, Safe mode release/apply); `SELECT` toggles relay / safe state / fires pulse / toggles safe mode (rows 1,2,3,6 are display-only). Tapping a row equals `SELECT`. Footer soft or `BACK` → `RELAY_CONTROL` (keeping the viewed relay); home icon or `FRONT` → `MAIN_MENU`.
- Persisted since Batch 2: safe state, pulse presets, schedules, programs and rules all save to Data Flash through the schema-v3 storage layer (separate Save Program / Save Settings).

### 3.11 RELAY_SCHEDULE (weekly schedule editor)
- 5 rows inside the `relay_schedule_card`:
  - row 0: `R<relay>-<relay name>` — pick the relay (wraps 1..8).
  - row 1: `#<slot>` — pick slot 1..3 (`R_APP_MAX_SCHEDULES`).
  - row 2: 7 days `M T W T F S S`, enabled day = letter, disabled = `-`; on focus `[M]` brackets the selected day.
  - row 3: `ON hh:mm → OFF hh:mm`; on focus brackets around the selected field `[08]:00 → 18:[00]`.
  - row 4: `ENABLED` (green) / `DISABLED` (gray).
- Badge = the selected relay's next action (`Mon ON 08:00`, or amber `RTC not set`/`No schedule` without an RTC).
- Card taps map the y coordinate to a row (boundaries 30/56/82/108 px inside the card): rows 0/1 change relay/slot; row 2 taps the day character (the `v2` label split into 7 equal parts) to toggle the day bit; row 3 taps one of the 4 horizontal parts of the `v3` label to increment that field (hour +1 mod 24, minute +5 mod 60); row 4 toggles the slot.
- Hardware keys: `UP/DOWN` change row; `LEFT/RIGHT` change relay (row 0), slot (row 1), day (row 2), hour/minute field (row 3), toggle on/off (row 4); `SELECT` performs the selected row's action (toggle day, increment field, toggle enabled, ...).
- Every change posts `SCHEDULE_SET` (`R_APP_SCHED_PACK(relay, slot, field, value)`); the engine applies it immediately and updates `relay_next_action`.
- Hint `Next slot →` moves to the next slot; soft/`BACK` → RELAY_CONTROL.

### 3.12 STATUS_SYSTEM
- Badge `READY` green / `WARNING` red / `ERROR` red.
- `v0`: running program name (green) or `None`; `v1`: AI state; `v2`: `x/8 ON • y warn`; `v3`: `Xd XXh XXm • Vx.y.z` (uptime + firmware).
- Hint `Network →` / `SELECT` → STATUS_NETWORK; soft/`BACK` → MAIN_MENU.

### 3.13 STATUS_NETWORK
- Wi-Fi state badge (`CONNECTED`/`CONNECTING...`/`DISCONNECTED`/`NOT CONFIGURED`).
- `v0`: `CONNECTED (-58 dBm)` or the state; `v1`: IP or `--`; `v2`: `ONLINE` green / `OFFLINE` gray (Web App); `v3`: `UART OK|...|ERR|-- • USB ON|OFF`.
- Hint `Diag →` / `SELECT` → STATUS_DIAG; soft/`BACK` → STATUS_SYSTEM.

### 3.14 STATUS_DIAG
- **MAIN view**: badge `ALL OK` green or `n WARN` red; 3 rows:
  - `Run System Check` — b `OK`/`ISSUES` (runs the service self-check, updates `last_check_pass`, RTC/AI/relay errors).
  - `View Error History` — b = current error count; tap → HISTORY.
  - `Clear History` — deletes ACKed errors; runtime toasts `History cleared`/`Nothing to clear`.
  - Hint `OK: Run` runs the system check; soft/`BACK` → STATUS_NETWORK.
- **HISTORY view**: title `ERROR HISTORY`, badge `Page x/y` (3 errors/page); each row `E<code> <text>` + `HH:MM` (unACKed red/amber) or `ACK HH:MM` (ACKed gray); empty: `No errors logged`.
  - Tap a row or `SELECT` → post `ACK_ERROR(index)`; `LEFT/RIGHT` change page (wrapping); hint `Next →` (or `Back →` when empty) pages back to MAIN; soft (`← Back`)/`BACK` → MAIN.

### 3.15 SETTINGS
- **LIST view** (10 items, 5 visible rows, 30 px step): badge `(sel+1)/10`; `top = clamp(sel-2, 0, 5)`, row `i` at `y = (i-top)*30`.
  - 0 `Scan QR Code →` opens QR_SCREEN.
  - 1 `Language` = `English` → toast `Language: English only`.
  - 2 `Date & Time` = `HH:MM` (or `--:--`) → opens the editor.
  - 3 `Network →` opens STATUS_NETWORK.
  - 4 `Display` = `320x240` → opens the Display/Touch sub-view (calibration, reset, raw/pixel readouts).
  - 5 `Program / Storage` → opens the dynamic Program/Storage screen (dirty markers, separate Save Program/Save Settings, Load Config, storage status).
  - 6 `Load Config` → posts `CMD_LOAD_CONFIG` (restores the highest valid stored config).
  - 7 `Device Information →` opens DEVINFO.
  - 8 `Restart Device`, 9 `Factory Reset`: first press switches b to `Tap again` in amber with a 3 s window (`lv_tick_get`); second press within the window → post `SYSTEM_RESTART` / `FACTORY_RESET` (relays to safe state, then MCU reset); expiry cancels.
  - Soft `← Menu`/`BACK` → MAIN_MENU; hint `OK: Open`/`SELECT` activates the selected row; `UP/DOWN` wraps 0..9.
- **DATETIME view** (6 compact rows y=0,24,48,72,96,120, height 22): Year (2000..2099), Month (1..12), Day (per month/leap year), Hour (0..23), Minute (0..59), Save. Initialized from the RTC when `rtc_valid`, else 2026-01-01 00:00. `RIGHT`/`SELECT`/tap = +1, `LEFT` = −1; Save → `StageDateTime()` + `CMD_RTC_SET`, then back to LIST (runtime toasts `Date & time saved`/`RTC write failed`).
- **DEVINFO view** (5 compact rows): Firmware, Board, Uptime, Last Reset, MCU UID (`xxxxxxxx..xxxx`); badge = FW version. Tap/OK/soft/hint return to LIST.
- LIST hint `OK: Open`, DATETIME `OK: +1`, DEVINFO `Back →`; soft becomes `← Back` in the two sub-views.

### 3.16 QR_SCREEN
- Random 4-digit PIN (xorshift32, seeded from `lv_tick_get()`), valid 5 minutes; badge `PIN xxxx` green; auto-regenerates on expiry.
- `v0`: IP when Wi-Fi Connected (green) or `Not connected`; `v1`: `Scan QR / enter IP` if the Web App is online, else `Web App not configured`; `v2`: `MM:SS` countdown (amber when ≤ 30 s).
- No QR image is drawn yet (`LV_USE_QRCODE 0`, no HTTP server/Web App) — this is the honest state.
- Hint `New PIN →` / `SELECT` generates a new PIN; soft/`BACK` → SETTINGS.

### 3.17 AI_RULES (dynamic screen 17, built with LVGL in the adapter)
- `ui_ar_create()` shares 6 rows between two modes: the 8-rule list (6 shown, scrolling with `s_ar_top`) and the field editor (Target / Min count / Relay / Action / Pulse time / Enabled, expanded to 21 fields in scroll windows). `screens.c` untouched.
- List: `#<n> ID<id>|ID0|ANY >= <min>` + `R<relay> Pulse <dur>|Follow` (`OFF` prefix when disabled); green while the rule MATCHes, primary text when enabled, gray when disabled. The info line shows `Targets/Unknown` from real HuskyLens results or the AI state.
- Tap a row / `SELECT` opens that rule's editor; `UP/DOWN` select a rule, `RIGHT` opens the editor. In the editor: `UP/DOWN` select a field, `LEFT/RIGHT` decrease/increase (Target cycles `Any → 0 → 1..255 → Any`; Min count 1..32; Relay R1–R8; Action Follow/Pulse; Pulse time presets 500 ms/1/2/3/5/10 s; Enabled ON/OFF); tap the left/right half of a row to decrease/increase (the Enabled row toggles directly).
- Every change posts `AI_RULE_SET` (`R_APP_AI_RULE_PACK(rule, field, value)`); the engine applies it immediately and updates `ai_rule_active_mask`, `ai_rule_relay_mask`. Soft/`BACK`: editor → list; list → AI_ACTIONS (focus row 1). The shared 2 s toast replaces the hint.

## 4. Relay / Program / Schedule / AI semantics (engine)

- **Relay control priority**: `SAFETY > MANUAL > RULE > SCHEDULE`.
  - Manual ON is latched (`s_manual_on`) until the user turns it off or a higher-priority source (SAFETY) acts.
  - Manual OFF while a program/schedule still requests the channel is kept as an override (`s_manual_off`) **only while** the automatic source still requests it; when the program stops or the schedule window ends, the override self-releases (`s_manual_off &= auto_want`).
  - Idle channels keep their last `relay_src` for display.
  - `R_RELAY_SVC_SetMask()` is called only when the effective mask changes, with `update_mask` = the channels that actually changed (or `0xFF` when entering/leaving safe mode) so pulses on other channels are not cancelled; if the write fails due to dwell (busy) the engine keeps `s_apply_pending` and retries every 5 ms tick, the runtime toasts `Relay busy - retrying`; a not-open service reports `Relay service not ready`.
- **Safe mode (SAFETY)**: `s_safety_active` forces every channel to `relay_safe_mask`; entering safe mode clears manual latches/overrides, stops the running program and cancels pulses; leaving safe mode reapplies the MANUAL/RULE/SCHEDULE mask (schedules keep being evaluated underneath). `relay_safe_mask` defaults to `0x00` (all OFF) and is editable per relay on Relay Details. Before restart/factory reset the runtime writes `relay_safe_mask` to the outputs (`runtime_apply_safe_outputs()`, also the `R_SYS_SVC_SoftReset()` pre-reset callback).
- **Pulse**: `R_APP_Engine_RelayPulse()` pulses only a relay that is OFF (and not in safe mode) via `R_RELAY_SVC_PulseChannel()`; `R_RELAY_SVC_Process()` auto-releases at timeout. Pulse bypasses the arbiter mask; a manual ON on a pulsing channel converts it via `SetMask` (cancelling the pulse), manual OFF cancels it via `SetChannel(false)`. `relay_pulse_ms[ch]` stores the latest preset (default 500 ms).
- **Programs**: 4 samples (Office Mode, Home Security, Night Mode, Machine Access); only 1 program runs at a time; starting another auto-stops the previous one. An AI-dependent program cannot start while the AI is offline (`Cannot start: AI offline`, state STOPPED + reason `AI connection lost`). When the AI disconnects, the runtime auto-stops every AI-dependent program.
- **Weekly schedule**: 3 slots/relay, slot 0 seeded for R1–R3 (R1 Mon–Fri 08:00–18:00, R2 every day 18:00–06:00, R3 Mon–Fri 07:30–17:30); other slots default OFF. Overnight windows are supported.
- **AI**: 1 seeded HuskyLens UART module. Boot probe after 600 ms, then every 200 ms once connected; disconnect → error E201 + warning; manual reconnect from AI_ACTIONS. `Test Recognition` only displays recognition results, never drives relays.
  - Each query updates `ai->detect_count` and `detect_id_count[0..255]` (index 0 = ID 0/unknown, 1..255 = learned IDs) from the `BLOCK` results of `R_HUSKY_SVC_Update(QUERY_ALL)`.
  - **AI Rule Engine** (`R_APP_Engine_Tick()` → `engine_evaluate_ai_rules()`): 8 RAM rules `r_ai_rule_t` (seeded: ID 1 → R1 pulse 3 s; ID 0 unknown → R2 follow; rules 2..7 disabled). WHEN: AI connected + target present; IF: `match_id` (`ANY`/ID 0/1..255) reaches `min_count`; THEN: `FOLLOW` (hold the relay while matching, same `RULE` source ORed with programs) or `PULSE` (post `R_RELAY_SVC_PulseChannel()` once on the rising edge, skipped while the relay is ON/pulsing or in safe mode). AI offline/disabled falsifies the condition → follow relays release immediately; rule transitions record last action `AI Rule -> ON|OFF` and event `AI Rule: ...`.
  - While an AI rule holds a relay, Relay Details shows `Controlled: AI Rule` and `Next action: AI rule active`; priority stays `SAFETY > MANUAL > RULE (program/AI rule) > SCHEDULE`.
- **Diagnostics**: self-check verifies service readiness, RTC errors E100/E101/E102, AI E201; errors are kept in a 16-entry RAM ring, ACK per entry, clear ACKed entries.
- **RTC**: read every 1 s; clock shows `--:--` with a warning if unset or the DS1307 is missing.

## 5. Honest status (not yet done — P6/P7)

- CJM410 Wi-Fi runtime wiring, Web App, real QR images, Web Studio/HTTP/WS servers, OTA: screens show `NOT CONFIGURED` / `OFFLINE`, toasts `OTA not available`, `Set name via Web Studio`. (Flash persistence via storage schema v3 and both watchdogs landed in Batch 2 — factory reset now factory-clears the Flash records, then resets to RAM defaults.)
- Relay Details exists (dynamic screen 16 built directly with LVGL in the adapter); per-relay safe state, pulse presets, schedules and programs persist via the schema-v3 storage records.
- The 2.8" panel now shows images; XPT2046 touch has runtime 4-corner calibration (Settings > Display/Touch, saved to Data Flash `0x08001800`) and full-height transparent footer touch zones for hint/soft. Data Flash opened after fixing the skipped HOCO CGC register protection (`PRCR.PRC0`); RTT confirmed `status=Flash ready - no config`. Confirming the 4 corners, test dot, calibration save/reboot load and footer taps on the real board is still pending (OPEN-009/TEST-HW-003).

## 6. Build verification (22/12/2026)

| Configuration | Result | text | data | bss | Note |
|---|---|---|---|---|---|
| `APP_DEMO_APP` | EXIT=0, 0 warnings | 361,964 | 240 | 229,244 | LVGL + 15 EEZ screens + Relay Details + dynamic AI Rules + AI rule engine + pulse + safe state + layering via `R_DISPLAY_SVC` |
| `APP_DEMO_LCDTEST` | EXIT=0, 0 warnings | 14,684 | 0 | 7,280 | Unchanged; the new app files are removed by gc-sections |

Build command: `make -C "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug" -j8 all`.

Display-layer addition (21/12/2026): `r_display_service.h/.c` gained `R_DISPLAY_SVC_BlitRgb565()` (big-endian RGB565 stream, no per-pixel conversion) and uses `R_DISPLAY_SVC_TouchProcess()` for touch; `ui/core/src/lvgl_port.c` no longer includes/calls `r_ili9341.h`/`r_touch.h` directly; `r_app_runtime.c` dropped direct `r_rtc.h`/`r_husky.h` includes (service headers only). APP size grew 400 B of text because `TouchProcess` got linked in.

Review fixes (22/12/2026): (1) `runtime_weekday()` wraps the month-table index `t[(m - 1U) % 12U]` for Jan–Feb (avoids out-of-bounds reads and wrong DS1307 DOW); (2) overnight weekly schedules compute from the start day + carry into the next day, `engine_update_next_actions()` scans days −1..+7 to show the correct next-morning OFF and single-day-per-week schedules; (3) `engine_apply()` sets `s_apply_pending` and `R_APP_Engine_Tick()` auto-retries every tick while `R_RELAY_SVC_SetMask()` is busy (50 ms dwell), the runtime toasts `Relay busy - retrying` instead of `Relay service not ready`; (4) `R_RELAY_SVC_PulseChannel()` returns `FSP_ERR_IN_USE` if the channel is already pulsing so a second command in the same cycle does not reset the timer; (5) an RTC read failure past the threshold also clears `s_rt.rtc_valid`; fixed the `lvgl_port.h` comment (`ui_init()` loads `SCREEN_ID_HOME`). Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **341,200 text / 240 data / 240,992 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

UI smoothness (22/12/2026): 1 ms SysTick feeds a real LVGL tick, `lvgl_port_delay_ms()` waits with `__WFI()`, the runtime measures real elapsed time, 320×240 zero-copy flush fast path (13.4 KB scale buffer removed from bss), X-map table for large panels, `WriteRawStream()` sends RGB565 in wire order directly for 2 B/px panels, dynamic Relay Details/AI Rules screens open via `lv_scr_load()` with no fade. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

New/changed files in this batch: `r_app_model.h` (toast, flags, AI/program/schedule context, `relay_safe_mask`, `safety_active`), `r_app_engine.h/.c` (new; `RelayPulse`, `RelaySafeSet`, `SafetySet`, diff-based `SetMask`), `r_app_runtime.h/.c` (commands + handling + service polling; `RELAY_PULSE`, `RELAY_PULSE_DUR`, `RELAY_SAFE_SET`, `SAFETY_SET`, safe outputs before reset), `r_ui_adapter.h/.c` (the whole UI + dynamic Relay Details screen), `r_display_service.h/.c` + `lvgl_port.c` (display layer via service), `Debug/src/applications/src/subdir.mk` (`r_app_engine.o/.d` added).

Icon set / async scaffold (22/12/2026): `r_ui_icons.c/.h` with 14 RGB565 icons 16×16/24×24; `r_ui_adapter.c` gained `ui_overlay_icon()`/`ui_apply_icon_overlays()` overlaying icons on the 15 status-bar home buttons, the 6 Main Menu tiles (replacing `?`) and the dynamic Relay Details/AI Rules status bars (home + AI), hiding the old glyph labels, without editing `screens.c`. Async flush scaffold: `R_ILI9341_WriteRawStreamAsync()` + `R_ILI9341_AsyncBusy()` (default `R_ILI9341_ASYNC_ENABLE=0`), `R_DISPLAY_SVC_BlitRgb565Async()`, double-buffer + `lv_disp_flush_ready()` callback in `lvgl_port.c` under `LVGL_PORT_ASYNC_FLUSH=0`; both macros were compile-tested at =1 (EXIT=0, 0 warnings) then returned to 0; enabling async without DTC falls back to blocking. Default build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 text / 240 data / 229,244 bss**; `APP_DEMO_LCDTEST`: EXIT=0, unchanged **14,684 text / 0 data / 7,280 bss**.

PLC rule input/timer/counter (22/12/2026): rule Target in AI Rules extended to inputs X1..X12 (ON/RISE/FALL/OFF), timers 1/2/5/10/30/60 s and X-edge counters; the runtime polls `R_IOPIN_SVC` into snapshot `input_*`; the engine runs timers/counters on real elapsed time. Build `APP_DEMO_APP`: EXIT=0, 0 warnings, **361,964 / 240 / 229,244**; `APP_DEMO_LCDTEST`: **14,684 / 0 / 7,280**. Flash/Web/OTA/WDT/PIN are still missing for lack of an FSP flash/WDT stack (to be added in the FSP Configurator).

Clock/SPI fix for the 2.8" ILI9341 (22/12/2026): CPU moved from HOCO 20 MHz to **PLL 160 MHz** (`bsp_clock_cfg.h` + `configuration.xml`, XTAL 20 ÷2 ×16): ICLK=160, PCLKA=80, PCLKB=10 (keeps UART/CJM410/Husky/RS485 baud tables & DS1307 I2C), PCLKC=5, PCLKD=20, BCLK=10, FCLK=5; SPI0 `spbr=1, brdv=0` → **20 MHz** (fallback `spbr=2` ~13.3 MHz or `spbr=4` ~8 MHz if the panel misbehaves), touch bit-bang gained a 1 µs delay (`R_TOUCH_CLK_DELAY_US`). If FSP is regenerated, clock/dividers/SPI 20 MHz must be set again. Build `APP_DEMO_APP`: **361,964 / 240 / 229,244**; `APP_DEMO_LCDTEST`: **14,684 / 0 / 7,280**. Real-board test still pending: LCDTEST ILI9341-red phase, APP_DEMO_APP, 4-corner touch.

## 7. Next steps

1. Once TFT/touch work: run the per-screen touch checklist (especially the 8 Relay Details rows, pulses 500 ms/1 s/2 s/5 s/10 s, safe mode ON/OFF, home/soft/hint buttons), check label colors/widths (especially `status_diag` long errors, the `relay_schedule` badge, the 10-row `settings`, Relay Details `Next action`/`Last action`).
2. P6: Web Studio + HTTP/WS + WHEN-IF-THEN rules over the landed Flash storage (Batch 2); P7: OTA, PIN security (WDT already landed in Batch 2).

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

- Touch calibration runtime (`r_touch.c/.h`): `R_TOUCH_ReadRawCoordinates()` returns the raw pair after 7-sample filtering; `R_TOUCH_CalibrationApply()` solves the 4-corner affine (tolerates axis swaps/flips, rejects degenerate samples); a 36-byte record (magic `0x4C414354`, version 2, CRC-32) is stored in Data Flash `0x08001800` (after the Program/Settings slot area `0x08000000..0x080017FF`), saved with read-back verification, loaded with magic/version/CRC checks, cleared by erasing the block; without a record or on error the legacy transform in `r_touch.h` is used.
- Service layer: added wrappers `R_DISPLAY_SVC_TouchIsPressed/ReadRaw/ReadCoordinates/CalibrationLoad/Apply/Save/Clear/Reset/IsCustom` in `r_display_service.c/.h`; `r_app_runtime.c` loads calibration before `lvgl_port_init()`; adapter/runtime no longer call `R_TOUCH_*` directly.
- UI Settings > Display/Touch (`UI_SET_DISPLAY`): 5 rows `Calibrate Touch`, `Reset Calibration`, `Touch Raw`, `Touch Pixel`, `Calibration`; opens a dedicated LVGL `TOUCH CALIBRATION` overlay with 4 targets `(16,16),(303,16),(16,223),(303,223)`, a 10 ms timer taking up to 12 raw bursts per point, latching on release, auto-saving to Flash then switching to a test mode that draws a blue dot at the calibrated coordinates and shows raw/px; Done/Cancel buttons, BACK exits, FRONT returns to Main Menu; `screens.c` untouched.
- Footer taps: `ui_footer_zone()` / `ui_bind_footer_zones()` add 2 transparent 26 px-high touch zones in the footer of all 15 EEZ screens + 3 dynamic screens: left `x=0..127` = soft/back, right `x=128..319` = hint/select (Main Menu has only the right zone). They cover the whole hint label `x=150..312` and soft label `x=8..118`, so `Select a function >` and the other bottom-right hints accept taps anywhere without a physical button.
- Storage fix: `r_storage_flash_hoco_start()` now disables CGC register protection (`R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_CGC)`) before clearing `HOCOCR.HCSTP`, then re-enables it; previously writes were ignored so `OSCSF.HOCOSF` never set and `R_STORAGE_FLASH_Open()` reported `HOCO not stable`. The boot RTT log confirms `[D2][STOR] init: ... status=Flash ready - no config`.
- Build gate 2026-12-24: `APP_DEMO_APP` EXIT=0, 0 warnings, **387,192 text / 248 data / 243,964 bss**; `APP_DEMO_LCDTEST` EXIT=0, 0 warnings, **14,756 text / 0 data / 7,296 bss**; selector restored to `APP_DEMO_LCDTEST`. The APP 387,140 build (same user features, before the service-wrapper refactor) was flashed and RTT confirmed Flash ready; the 387,192 build could not be re-flashed because J-Link dropped off USB during the last flash. Still to test on the board: 4-corner calibration + test dot + reset + reboot load + footer taps on every screen.
