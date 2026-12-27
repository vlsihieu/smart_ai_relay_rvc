# UI 14 — Status: System

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_STATUS_SYSTEM` (11), EEZ, objects `status_system_*` |
| Refresh | `ui_refresh_status_system()` |
| Entry | Main Menu tile 5; Home is not linked here (Network is v3 shortcut) |

## Purpose
One-glance machine state: what is running, whether the AI is connected, how many relays are on,
how many warnings are unacknowledged, uptime and firmware version.

## Data shown
- Badge `READY` (green) / `WARNING` / `ERROR` (red) from `sys_state`.
- `v0` running program name (green) or `None`; `v1` AI state; `v2` `x/8 ON • y warn`;
  `v3` `Xd XXh XXm • Vx.y.z` (uptime + firmware from snapshot).

## Actions
Display page (no cursor): hint `Network →` / SELECT → Status Network; BACK → Main Menu.

## Code map
Refresh `ui_refresh_status_system()`; navigation in `ui_do_select/hint/back`.

## Verification
Code complete. Pending: field wrap on the fitted panel (long program names).
