# UI — Input & Navigation (touch, hardware keys, modes)

Common input behavior for all screens. Per-screen actions are in the screen docs.

## Touch path
`R_DISPLAY_SVC_TouchProcess()` (debounced, calibration applied) → `lvgl_port_touch_read()` maps
physical coords back to 320×240 design space → LVGL indev → adapter `ui_on_*` handlers (tiles, rows,
cards, switches, footer labels/zones). Footer zones (`ui_footer_zone`, full 26 px height): left half
= soft/back, right half = hint/select — taps anywhere in the footer work despite resistive jitter.

## Hardware-key path (cursor navigation)
7 keys (S1↑ S2↓ S3← S4→ S5 OK S6 BACK S7 FRONT) → `R_BTN_SVC` semantic actions → runtime
`btn_pending` → `R_UI_Adapter_ProcessInput()` → `ui_do_move/ui_do_select/ui_do_back/ui_do_hint`.

- First arrow press sets `s_hw_focus` (cursor highlight/marker appears); any touch tap clears it.
- FRONT jumps to Main Menu from anywhere (and exits the calibration overlay).
- BACK unwinds one level (dynamic screens and Settings sub-views included).
- Every interactive screen (lists, grids, editors) has a key cursor; pure display pages
  (Program/AI Detail, Status System/Network, QR, Device Info) intentionally have none —
  SELECT advances, BACK returns. Details per screen: see the screen doc's *Keys* row.

## Input-mode macro
`APP_INPUT_MODE_SELECT` in `r_app_config.h` (default `APP_INPUT_MODE_BOTH`), all modes build clean:

| Mode | Buttons | Touch | Effect |
|---|---|---|---|
| `APP_INPUT_MODE_BOTH` | ✅ | ✅ | Default; both paths live |
| `APP_INPUT_MODE_BUTTONS` | ✅ | ❌ never polled | Calibration start refuses with toast; fully key-driven UI |
| `APP_INPUT_MODE_TOUCH` | ❌ service never opened | ✅ | Key cursor never shown |

Gate points: runtime btn-service init, adapter `ProcessInput()`, `ui_cal_start()`, and the LVGL
touch read callback (`lvgl_port.c`).

## Shared chrome
- **Status bar** (all screens): relay count `x/8`, Wi-Fi icon, AI LED, clock `HH:MM`/`--:--`;
  only the visible screen's bar is refreshed.
- **Footer**: soft label (back target) left, hint label (primary action) right.
- **Toast**: runtime messages replace the hint text for 2 s (deep petrol), then revert.
- **Dirty markers**: amber `*`/UNSAVED on Programs, AI Rules, Relay Schedule/Details, Settings
  badge and Program/Storage while edits are unsaved.
