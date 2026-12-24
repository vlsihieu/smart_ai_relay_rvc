# Smart AI Relay UI — Reference

As-built UI documentation (Batch 1+2, updated 2026-12-24). For feature status see
`docs/FIRMWARE_UI_CHECKLIST.md`; for the system architecture see `docs/DESIGN_OVERVIEW.md` §9;
module-level detail in `docs/modules/10-ui-lvgl-eez.md`; historical plan in
`docs/design/SMART_AI_RELAY_UI_PLAN.md` and per-screen behavior log in
`docs/design/SMART_AI_RELAY_UI_SCENARIO.md`.

---

## 1. Overview

The UI is an LVGL 8.3 interface designed at **320×240** (EEZ Studio) and scaled by the port layer to
whatever panel is fitted (ILI9341 2.8" default; see `R_LCD_PANEL_SELECT`). It has **18 screens**:
15 EEZ-generated screens plus 3 dynamic screens built by the adapter in code, a Settings sub-view set,
and a touch-calibration overlay. The operator drives it with **touch and/or 7 hardware keys**
(UP/DOWN/LEFT/RIGHT/OK/BACK/FRONT), selectable per build. Everything the UI shows comes from the
runtime snapshot; everything it changes goes back as a queued runtime command — the UI never touches
hardware directly.

## 2. Architecture & files

| Piece | File(s) | Hand-edited? |
|---|---|---|
| EEZ screens (15) | `src/ui/core/src/screens.c`, `inc/screens.h` (+ fonts/images/styles stubs) | **Generated — never edit** (EEZ re-export overwrites) |
| LVGL port | `src/ui/core/src/lvgl_port.c/.h` | Yes — flush scaling, touch indev read, 1 ms SysTick tick, async-flush scaffold |
| Adapter (all logic) | `src/applications/src/r_ui_adapter.c` (~6.7k lines), `inc/r_ui_adapter.h` | Yes — binding, refresh, navigation, cursor, calibration overlay, dynamic screens, theme |
| Icons | `src/applications/src/r_ui_icons.c`, `inc/r_ui_icons.h` | Yes — 14 pre-rendered RGB565 icons overlaid on glyph labels |
| Display service | `src/services/display/` | Yes — panel init/rotation, blit, touch sampling + calibration application |
| Snapshot/commands | `src/applications/inc/r_app_model.h`, `r_app_runtime.h` | Yes — the contract the adapter reads/posts |
| Config macros | `src/applications/inc/r_app_config.h` | `APP_INPUT_MODE_SELECT`, `R_LCD_PANEL_SELECT` |

Layering rule: `screens.c` registers **no** events. The adapter binds its own callbacks onto the
generated `objects.*` widgets at init and builds the dynamic screens itself. Generated files are
replaced wholesale on EEZ export; adapter code must therefore only ever reference widgets by their
generated object names.

## 3. Screen inventory

| # | Screen | Type | Purpose |
|---|---|---|---|
| 1 | Main Menu | EEZ | 6 tiles: Home, Programs, AI Modules, Relay Control, Status, Settings |
| 2 | Home | EEZ | System overview: program, AI, active relays, network, last event (+ 5 touch/key shortcuts) |
| 3 | Programs | EEZ | Program list (4 rows/page, paging over all 20 slots), running/total badge |
| 4 | Program Detail | EEZ | Selected program: schedule, AI dependency, rules/relays, last run / stop reason |
| 5 | Program Actions | EEZ | Start/Resume, Stop, Enable/Disable |
| 6 | AI Modules | EEZ | Configured AI modules (HuskyLens in slot 0) |
| 7 | AI Detail | EEZ | Module, function, last result, action relay |
| 8 | AI Actions | EEZ | Test Recognition, View AI-Relay Rules, Reconnect, Enable/Disable |
| 9 | Relay Control | EEZ | 8 relay cards with switches (direct toggle) |
| 10 | Relay Schedule | EEZ | Weekly schedule editor (relay, slot, days, ON/OFF times, enable) |
| 11 | Status System | EEZ | Program, AI, relays on, warnings, uptime/firmware |
| 12 | Status Network | EEZ | Wi-Fi state/RSSI/IP, Web App online, UART/USB |
| 13 | Status Diagnostics | EEZ | System Check, error history (paged, ACK), clear ACKed |
| 14 | Settings | EEZ | 10 rows + sub-views: Date&Time editor, Device Info, Display/Touch |
| 15 | QR Screen | EEZ | Rotating 4-digit PIN (5 min), IP/connectivity lines |
| 16 | Relay Details | Dynamic | Per-relay: state/mode/controlled/next action, safe state, pulse presets, last action, global safe mode |
| 17 | AI Rules | Dynamic | 8-rule list + 21-field scrolling editor (target/min/count/compare/relay/action/pulse/retentive/AND-mask) |
| 18 | Program/Storage | Dynamic | Dirty state, Save Program, Save Settings, Load Config, storage slot/seq/CRC status |
| — | Touch Calibration | Overlay | 4-corner affine capture + test-dot verification (Settings > Display/Touch) |

## 4. Navigation map

```
                         ┌──────────── HOME ◄────────────┐
                         │  (soft/hint/FRONT → MAIN_MENU)│
                         ▼                               │
                    MAIN_MENU (6 tiles) ─────────────────┘
   ┌──────────┬────────────┬────────────┬──────────────┬──────────────┐
   ▼          ▼            ▼            ▼              ▼              ▼
 HOME     PROGRAMS     AI_MODULES   RELAY_CONTROL  STATUS_SYSTEM  SETTINGS
             │            │            │  │  │        │   │          │  │
             ▼            ▼            │  │  ▼        │   ▼          │  ├─ (list)
      PROGRAM_DETAIL  AI_DETAIL        │  │ RELAY_    │ STATUS_NETWORK ├─ DATETIME
             │            │            │  │ SCHEDULE  │      │          ├─ DEVINFO
             ▼            ▼            │  │           │      ▼          ├─ DISPLAY/TOUCH
      PROGRAM_ACTIONS AI_ACTIONS       │  └───────────┘  STATUS_DIAG   └─► QR_SCREEN (row 0)
             │            │            │     ▲              │  │
             │            └─► AI_RULES (17)  │              │  └─ HISTORY (3/page)
             │                               │              └─ MAIN
             └──► RELAY_DETAILS (16) ◄───────┘
                         PROGRAM_STORAGE (18) ◄── SETTINGS row 5 ("Program / Storage")
```

General controls on every screen: footer **soft** (left) = back, footer **hint** (right) = primary
action of the screen; title-bar home icon / **FRONT** key = Main Menu from anywhere.

## 5. Input model

### 5.1 Touch
LVGL pointer indev fed by `R_DISPLAY_SVC_TouchProcess()` (debounced, calibrated coordinates mapped
back to 320×240). The adapter makes tiles, rows, cards, switches and both footer labels clickable.
Footer hit zones are transparent full-height (26 px) regions — left half = soft/back, right half =
hint/select — so taps work even with resistive jitter and cover the small EEZ labels completely.

### 5.2 Hardware keys (cursor navigation)
7 keys → semantic actions (service §01): S1↑ S2↓ S3← S4→ S5 OK S6 BACK S7 FRONT.
`R_UI_Adapter_ProcessInput()` maps them to `ui_do_move/select/back/hint`:

| Action | Behavior |
|---|---|
| FRONT | Main Menu from anywhere (exits calibration overlay too) |
| BACK | Previous screen (dynamic screens and Settings sub-views unwind one level) |
| UP/DOWN/LEFT/RIGHT | Move the cursor (sets `s_hw_focus`, shows the highlight/marker) |
| SELECT | Activate the focused item (same handlers as touch) |

Cursor coverage (final D1/D2 UI): Main Menu grid, Home shortcut rows (`>` marker), Programs list
(absolute cursor over all 20 programs, 4-row window follows, LEFT/RIGHT page), Program/AI action
lists, Relay Control grid, Relay Schedule fields, Diagnostics main+history paging, all Settings
sub-views, Relay Details rows (LEFT/RIGHT adjust values in place), AI Rules list+editor,
Program/Storage rows. Pure display pages (Program/AI Detail, Status System/Network, QR, Device
Info) intentionally have no cursor — SELECT advances, BACK returns.

### 5.3 Input-mode macro
`APP_INPUT_MODE_SELECT` in `r_app_config.h` (default `APP_INPUT_MODE_BOTH`):

| Mode | Buttons | Touch | Notes |
|---|---|---|---|
| `APP_INPUT_MODE_BOTH` | ✅ cursor | ✅ taps | Default; both paths fully active |
| `APP_INPUT_MODE_BUTTONS` | ✅ cursor | ❌ panel never polled | Calibration start refuses with a toast; UI fully key-driven |
| `APP_INPUT_MODE_TOUCH` | ❌ service never opened | ✅ taps | Key cursor never shown |

All three modes compile warning-free; switching is this one macro + rebuild.

## 6. Per-screen reference (condensed)

- **Main Menu** — 6 tiles; footer shows `<device> • <Ready|Warning|Error>`; hint opens the focused tile.
- **Home** — priority program (RUNNING>ERROR>STOPPED>READY>DISABLED), AI aggregate state, `x/8 ON`,
  Wi-Fi line, last event; 5 rows double as shortcuts (touch tap or key cursor + OK).
- **Programs** — name + state per row (colors §8), badge `running/total` (+amber `*` when
  `dirty_program`); ENTER opens detail and selects the program in the snapshot.
- **Program Detail** — schedule text, AI dependency state, rule count + relay list, last run or stop
  reason (amber) when STOPPED with a reason.
- **Program Actions** — Start/Resume, Stop, Enable/Disable; each row's right badge shows OK/ACTIVE/--.
- **AI Modules / Detail** — HuskyLens slot 0: name/module/iface, function, last result + time (or
  waiting/error text), bound action relay.
- **AI Actions** — Test Recognition (query-only, never drives relays), View AI-Relay Rules (opens
  screen 17), Reconnect (re-probe), Enable/Disable module.
- **Relay Control** — 8 cards (name + switch); switch toggles immediately via `RELAY_MANUAL`;
  card tap/OK opens Relay Details; hint jumps to the schedule editor for the selected relay.
- **Relay Details (16)** — 8 rows: State, Mode (MANUAL/AUTO/SAFETY/PULSE), Controlled source,
  Next action, Safe state (per-relay), Pulse (preset cycle + fire), Last action, global Safe mode
  toggle. Every edit posts a runtime command; safe mode gates manual/pulse/program actions.
- **Relay Schedule** — relay/slot pickers, 7 day toggles, ON/OFF time fields, enable toggle;
  badge shows the relay's next action; all edits post `SCHEDULE_SET` and apply immediately.
- **Status System** — program running, AI state, `x/8 ON • y warn`, uptime + firmware version.
- **Status Network** — Wi-Fi state + RSSI, IP, Web App online/offline, UART/USB presence.
  (Values come from the snapshot; Wi-Fi runtime wiring is Batch 3, so it reads NOT CONFIGURED today.)
- **Status Diagnostics** — Run System Check (service self-test, `last_check_pass`), View Error
  History (3/page, `E<code>` rows, tap/OK = ACK), Clear History (ACKed entries only).
- **Settings list** — rows: 0 Scan QR Code · 1 Language (English only, toast) · 2 Date & Time ·
  3 Network · 4 Display/Touch sub-view · 5 Program/Storage · 6 Load Config · 7 Device Information ·
  8 Restart Device · 9 Factory Reset (rows 8/9 need a second press within 3 s). Badge shows
  `(sel+1)/10` plus amber `*` when either dirty flag is set.
- **Date & Time editor** — Year/Month/Day/Hour/Minute steppers (day clamps per month/leap year),
  Save stages via `R_APP_Runtime_StageDateTime()` + `CMD_RTC_SET`.
- **Device Info** — firmware, board name, uptime, last reset reason, MCU UID.
- **Display/Touch sub-view** — Calibrate Touch (opens §9 overlay), Reset Calibration, live Touch Raw
  and Touch Pixel readouts, calibration status (custom vs legacy fallback).
- **QR Screen** — 4-digit PIN badge (regenerates every 5 min or on hint/OK), IP or "Not connected",
  Web App line, MM:SS countdown (amber ≤30 s). No QR bitmap yet (Batch 3).
- **AI Rules (17)** — list rows summarize target/threshold/AND-count/relay/action/MATCH state; the
  editor cycles 21 fields in a 6-row window (Enabled, Target, Min/Preset, Compare, Compare val,
  Relay, Action, Pulse/Time, Retentive, AND X1..X12). Edits post `AI_RULE_SET` per field.
- **Program/Storage (18)** — title badge SAVED/UNSAVED, storage slot/seq/CRC line, rows for program
  edits, settings edits, Save Program, Save Settings, Load Config, and a live status line
  (IDLE/SAVING.../OK/ERROR from the non-blocking save FSM).

## 7. Status, toast, hints, dirty markers

- **Status bar** (every screen): relay count `x/8`, Wi-Fi icon state, AI LED (colored by AI state),
  clock `HH:MM` (or `--:--` when the RTC is invalid). Only the visible screen's bar is refreshed.
- **System state**: Home/Main Menu titles turn red on WARNING (unacknowledged errors exist).
- **Toast**: runtime messages (`snapshot.toast`, 2 s) replace the active screen's hint label in deep
  petrol, then revert — the single transient-feedback channel for saves, faults and confirmations.
- **Hints**: each screen's footer hint names its primary action (`Details →`, `OK: Run`, ...);
  the soft label names the back target (`← Menu`, `← Back`, ...).
- **Dirty markers**: amber `*`/UNSAVED wherever unsaved edits exist — Programs list/detail, AI Rules
  list/editor, Relay Schedule, Relay Details, Settings badge, Program/Storage screen.

## 8. Visual theme

Siemens-style light theme (adapter-owned, applies over the EEZ dark styles at init):

| Token | Value | Used for |
|---|---|---|
| `UI_COLOR_SCREEN_BG` | `0xE7EEF1` | Screen roots |
| `UI_COLOR_CARD_BG` / `TILE_BG` | `0xFFFFFF` | Cards, rows, tiles |
| `UI_COLOR_FOOTER_BG` | `0xDCE7EC` | Footer bars |
| `UI_COLOR_CARD_BORDER` | `0xB9CDD6` | Idle borders |
| `UI_COLOR_SEL_BG` | `0xD8E9EE` | Focused/selected row |
| `UI_COLOR_HINT` | `0x007A87` | Petrol blue: hints, focus borders |
| `UI_COLOR_TITLE` / `FOOTER` / `TOAST` | `0x00505E` | Titles, footer text, toasts (deep petrol) |
| `UI_COLOR_WHITE` | `0x16303A` | Primary text (historical name; dark on light) |
| `UI_COLOR_SLATE` / `GRAY` / `DIM` | `0x52656F` / `0x8496A0` / `0xB7C5CC` | Secondary / disabled / inactive |
| `UI_COLOR_GREEN` / `RED` / `AMBER` | `0x1E7A46` / `0xB3261E` / `0x9A6B00` | Semantic only: OK-running / fault / pending |
| `UI_COLOR_RELAY_ON_BG` | `0xE2EFE6` | Relay card while ON |

Typography: Montserrat subsets from EEZ (10/12/14 px labels); all strings ASCII + a few UTF-8 glyphs
(`→`, `•`, `←`). Icons: 14 pre-rendered RGB565 bitmaps (16×16 status-bar, 24×24 tiles) overlaid by
the adapter; they keep their own small colors by design. `ui_apply_siemens_theme()` performs this
recoloring once at boot (walk each EEZ screen: baked dark surfaces → white, baked light labels →
dark slate; then explicit root/footer/title tints; switches get a light track + petrol checked state).

## 9. Touch calibration

Settings > Display/Touch → *Calibrate Touch* opens a full-screen overlay: tap the 4 corner targets
`(16,16) (303,16) (16,223) (303,223)` in sequence (10 ms raw polling, up to 12 bursts averaged per
point, latched on release). The capture solves a 4-corner affine map (axis-swap/flip tolerant,
degenerate samples rejected), saves a CRC-protected 36-byte record to Data Flash `0x08001800`
(read-back verified), then shows a test-dot mode with live raw/pixel readouts. *Done/Cancel*,
BACK-button and FRONT-button all exit (mode switch clears partial line state). At boot the record is
loaded before LVGL starts; absent/invalid → legacy compiled transform. In `APP_INPUT_MODE_BUTTONS`
the calibration start is refused with a toast.

## 10. Data flow (how to extend the UI)

```
snapshot (runtime-owned) ──read──► adapter refresh (per active screen, on-change only)
EEZ objects / dynamic lv_objs ──bind once──► adapter handlers
touch tap / key action ──► ui_do_* ──► R_APP_Runtime_PostCommand(cmd, packed arg)
                                     └─► ui_goto(screen) for pure navigation
runtime executes command + engine tick ──► snapshot updated ──► next refresh redraws
```

Refresh is *pull* (200 ms + after every input action); there are no per-widget data callbacks.
To add a screen: export it from EEZ (or build it dynamically in the adapter like #16–18), add a
`SCREEN_ID_*`/dynamic slot, a refresh function in the `R_UI_Adapter_Refresh` switch, a
`ui_do_move/select/back/hint` case, touch bindings in `ui_bind_inputs()`, and a status-bar binding.
Never edit `screens.c` by hand — re-export from EEZ instead, then re-run the binding code against the
new object names.

## 11. Verification status

- ✅ Code complete for Batch 1+2 (all 18 screens wired for touch + keys; input-mode macro verified in
  all 3 settings; builds 0-warning for APP+LCDTEST).
- ⏳ Hardware pending: first-frame/color order on the fitted panel (TEST-HW-002, incl. RGB/BGR bit),
  touch 4-corner accuracy + test dot + save/reboot load (TEST-HW-003 via OPEN-009), footer tap zones,
  key-cursor walkthrough of every screen, panel-specific checks per `R_LCD_PANEL_SELECT`
  (see `docs/modules/04-display-ili9341.md` §9–§10).
