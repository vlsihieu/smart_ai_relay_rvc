# UI 09 — Relay Control

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_RELAY_CONTROL` (9), EEZ, objects `relay_card0..7`, `relay_sw0..7` |
| Refresh | `ui_refresh_relay_control()` |
| Entry | Main Menu tile 3; Home shortcut v2 |

## Purpose
The operator's relay dashboard: 8 cards (R1–R8) with names and live switches. Two ways to act:
flip a switch (immediate manual toggle) or open Relay Details (#11) for the full control set.

## Data shown
- Per card: relay name (`relay_name[]` from config) + switch state synced from the real
  `relay_mask` every refresh (sync guarded by `s_sw_syncing` against event loops).
- ON cards get the pale-green tint (`UI_COLOR_RELAY_ON_BG`); the key-focused card gets the petrol border.
- Badge `x/8 ON`; hint `Schedule →`.

## Actions
- **Touch**: switch tap → `RELAY_MANUAL(ch, on)` directly; card-body tap → Relay Details for that relay.
- **Keys**: UP/DOWN change row (wrap), LEFT/RIGHT pick column; SELECT opens Relay Details;
  hint → Relay Schedule for the selected relay; BACK → Main Menu.
- All writes arbitrate in the engine (safe mode refuses with a toast; see module 11).

## Code map
Refresh `ui_refresh_relay_control()`; arrays via `ui_relay_arrays()`; handlers
`ui_on_relay_card()` / `ui_on_relay_sw()` / `ui_bind_switch()`; cursor `s_relay_sel` in `ui_do_move`.

## Verification
Code complete. Pending: switch hit accuracy + synced-switch feel on the real panel.
