# UI 02 — Home (System Overview)

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_HOME` (2), EEZ, objects `home_*` |
| Refresh | `ui_refresh_home()` |
| Entry | Boot screen; BACK from Main Menu; tiles/shortcuts elsewhere |

## Purpose
At-a-glance system health: priority program, AI state, active relays, network, last event.
Loaded instantly at boot (boot fade cancelled by the adapter).

## Data shown (snapshot → widgets)
- `home_ptitle/pbadge`: `SYSTEM READY`/`WARNING`/`ERROR` (title turns red unless READY).
- `home_v0` Program: priority RUNNING > ERROR > STOPPED > READY > DISABLED, `Name • STATE`, state color; or "No program configured".
- `home_v1` AI: aggregate AI state text + color.
- `home_v2` Relays: `x/8 ON`.
- `home_v3` Network: Wi-Fi state text/color (NOT_CONFIGURED until Batch 3 wiring).
- `home_v4` Last event: `<event> <HH:MM>` or `No events yet`.

## Actions
- **Touch**: tap any of the 5 rows = shortcut (v0 Programs, v1 AI Modules, v2 Relay Control,
  v3 Status Network, v4 Status Diag) via `ui_on_home_shortcut` → `ui_home_shortcut(idx)`.
- **Keys**: UP/DOWN move the `>` cursor over the 5 rows (marker prefixed in refresh);
  SELECT opens the highlighted shortcut; with no cursor active SELECT/hint goes to Main Menu;
  BACK → Main Menu. Hint text switches `Menu →`/`Open →` with cursor state.

## Code map
Refresh `ui_refresh_home()` (incl. cursor prefix + hint switch); open `ui_home_shortcut()`;
keys in `ui_do_move/select/hint` HOME cases.

## Verification
Code complete. Pending: shortcut tap accuracy + cursor visibility on the real panel.
