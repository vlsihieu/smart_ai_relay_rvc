# UI 01 — Main Menu

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_MAIN_MENU` (1), EEZ, objects prefix `m_` |
| Refresh | `ui_refresh_main_menu()` |
| Entry | Boot landing via FRONT key / home icons; BACK from Home |

## Purpose
Top-level hub: 6 tiles (Home, Programs, AI Modules, Relay Control, Status, Settings). Also the
system-state headline: footer shows `<device_name> • <Ready|Warning|Error>` (red on Warning/Error).

## Data shown
- Status bar (relay count, Wi-Fi, AI LED, clock) — common chrome, see [20-input-and-navigation.md](20-input-and-navigation.md).
- Footer soft text = device name + state word; hint = `Select a function`.
- Tile focus state only (no per-tile dynamic text; icons are static overlays).

## Actions
- **Touch**: tap a tile (`ui_on_tile`) → open its screen; tap hint label → open the *focused* tile.
- **Keys**: LEFT/RIGHT cycle columns (wrap), UP/DOWN toggle row; SELECT opens the focused tile;
  BACK → Home; FRONT stays (already the hub).

## Code map
Refresh: `ui_refresh_main_menu()` (tile bg/border from `UI_COLOR_SEL_BG`/`TILE_BG` when `s_hw_focus`).
Open: `ui_open_tile(idx)` (6-entry map). Bind: `ui_bind_inputs()` tile section.

## Verification
Code complete. Pending: tile tap accuracy on the fitted panel (TEST-HW-003 scope).
