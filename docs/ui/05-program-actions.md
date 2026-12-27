# UI 05 — Program Actions

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_PROGRAM_ACTIONS` (5), EEZ, objects `program_actions_item0..2` |
| Refresh | `ui_refresh_program_actions()` |
| Entry | Program Detail (hint/SELECT) |

## Purpose
Act on the selected program: Start/Resume, Stop, Enable/Disable — with each row's right badge
summarizing availability (`OK` / `ACTIVE` / `--`).

## Data shown
- Rows: `Start / Resume Program`, `Stop Program`, `Enable Program`↔`Disable Program`.
- Badge = uppercase program name. Row `b` cells reflect state (running → Start shows `ACTIVE`,
  Stop shows `OK` amber; disabled → Start shows `--`).

## Actions
- **Touch**: tap a row (`ui_on_prog_act` sets `s_sel` then acts).
- **Keys**: UP/DOWN cycle the 3 rows (wrap); SELECT/hint `OK: Run` posts the command:
  `PROGRAM_START` / `PROGRAM_STOP` / `PROGRAM_TOGGLE_ENABLE` with `prog_selected`.
- BACK → Program Detail. Guard rails live in the runtime/engine (AI offline, disabled, safe mode
  produce toasts, never illegal relay writes).

## Code map
Refresh `ui_refresh_program_actions()`; act `ui_prog_act(idx)`; keys in `ui_do_move/select/hint`.

## Verification
Code complete. Pending: none beyond general screen walks on HW.
