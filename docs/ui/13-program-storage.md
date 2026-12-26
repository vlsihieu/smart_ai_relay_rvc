# UI 13 — Program/Storage (dynamic screen 18)

| Field | Value |
|---|---|
| Screen | Dynamic (adapter-built LVGL), prefix `s_st_*` |
| Refresh | `ui_refresh_storage()` |
| Entry | Settings row 5 (`Program / Storage`), `ui_open_storage()` |

## Purpose
The save/load status hub (D1-UI-003): see what is unsaved, save each record group separately,
reload from Flash, and watch the non-blocking save progress — without leaving the settings flow.

## Layout
- Title badge: `SAVED` / `UNSAVED` from the two dirty flags.
- Storage line: active slots/sequences per group (Program A/B seq + Settings A/B seq, CRC) or
  offline/no-config states, straight from the snapshot storage fields.
- 6 rows (`UI_ST_ROW_COUNT`): Program edits (`UNSAVED*`/`SAVED`), Settings edits, **Save Program**,
  **Save Settings**, **Load Config**, Storage status text (`SAVING...` while the FSM runs).

## Actions
- **Touch**: tap a row (`ui_on_st_row`); **Keys**: UP/DOWN select, SELECT/hint activates.
- Save rows post `SAVE_CONFIG` with `R_APP_SAVE_TARGET_PROGRAM`/`_SETTINGS` (one group only — the
  other record is not touched); Load posts `LOAD_CONFIG`; the runtime clears only the matching dirty
  flag on success.
- BACK/soft → Settings list (row 5 restored).

## Code map
Create `ui_st_create()`; refresh `ui_refresh_storage()`; move `ui_st_move()`, act `ui_st_activate()`,
back `ui_st_back()`; storage FSM itself: module 12.

## Verification
Code complete. Pending: save-while-pulsing + power-cut behavior on HW (D2-TEST-001I/J/K scope).
