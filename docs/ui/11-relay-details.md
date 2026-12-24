# UI 11 — Relay Details (dynamic screen 16)

| Field | Value |
|---|---|
| Screen | Dynamic (adapter-built LVGL, no EEZ objects), prefix `s_rd_*` |
| Refresh | `ui_refresh_relay_details()` |
| Entry | Relay Control card tap / SELECT (`ui_open_relay_details(ch)`) |

## Purpose
Full control + provenance for ONE relay: what it is doing, who asked for it, what happens next,
and the safety controls (per-relay safe state, global safe mode, pulse).

## Layout (8 rows, y = 46 + 20·i, focus = SEL_BG + petrol border)
| Row | Field | Values / source |
|---|---|---|
| 0 | State | `ON`/`OFF` from real `relay_mask`; amber while pulsing |
| 1 | Mode | `MANUAL` / `AUTO` (program/schedule) / `SAFETY` / `PULSE` (from `relay_src`) |
| 2 | Controlled | `Manual`, `Program: <name>`, `Weekly Schedule`, `Pulse timer`, `Safe state` |
| 3 | Next action | `relay_next_action[ch]`, or pulse countdown / `Safe mode active` texts |
| 4 | Safe state | `ON`/`OFF` — this relay's `relay_safe_mask` bit (default OFF) |
| 5 | Pulse | Preset `500 ms/1 s/2 s/5 s/10 s` or live `Pulsing <dur>` |
| 6 | Last action | `<action>  <HH:MM>` or `None` |
| 7 | Safe mode | `ACTIVE` (amber) / `OFF` — global SAFETY |

Header: `R<n>  <NAME>` + state badge (`ON` green / `OFF` gray / `PULSE` amber / `SAFE ON|OFF` amber);
footer soft `← Control`, hint `Pulse →` (or toast).

## Actions
- **Touch**: tap a row = that row's action.
- **Keys**: UP/DOWN select row; LEFT/RIGHT adjust the focused row (State, Safe state, Pulse preset,
  Safe mode on/off); SELECT = row action (rows 1/2/3/6 display-only).
- Commands: `RELAY_MANUAL`, `RELAY_SAFE_SET`, `RELAY_PULSE`/`RELAY_PULSE_DUR`, `SAFETY_SET` —
  all arbitrated by the engine; safe mode refuses manual/pulse/program with `Exit safe mode first`.
- BACK/soft → Relay Control (keeps the viewed relay); FRONT → Main Menu.
- Edits set the dirty flags and persist through Save Settings (safe mask/pulse presets are in the
  Settings record) — module 12.

## Code map
Create `ui_rd_create()` (once, at adapter init); refresh `ui_refresh_relay_details()`;
move `ui_rd_move()`, select `ui_rd_select()`, setters `ui_rd_set_relay/safe/safety`, `ui_rd_pulse[_step]()`;
command packing via `R_APP_CMD_ARG_*` in `r_app_runtime.h`.

## Verification
Code complete. Pending: pulse timing feel + safe-mode walkthrough on HW (D2-TEST-001G scope).
