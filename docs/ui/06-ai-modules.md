# UI 06 — AI Modules

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_AI_MODULES` (6), EEZ, objects `ai_modules_item0` |
| Refresh | `ui_refresh_ai_modules()` |
| Entry | Main Menu tile 2; Home shortcut v1 |

## Purpose
Shows the configured AI module(s). The data model reserves 4 slots, but the EEZ screen renders
slot 0 only and the runtime wires exactly one physical module (HuskyLens) — by design today.

## Data shown
- Row 0: `<name> (<module>)` e.g. `Entrance Camera (HuskyLens)` + state badge
  (`CONNECTED` green / `CONNECTING...` amber / `DISCONNECTED` red / `NOT CONFIGURED` gray).
- Badge `connected/total`; `ai_count==0` → `No AI module configured`.

## Actions
- **Touch/keys**: tap row, hint `Details →` or SELECT → `SelectAi(0)` → AI Detail.
- BACK → Main Menu. No key cursor (single row by design).

## Code map
Refresh `ui_refresh_ai_modules()`; open `ui_ai_open()` (hardcodes slot 0 — see Purpose).

## Verification
Code complete for the single-module product. Multi-module support would need EEZ rows for slots 1–3
plus a runtime cadence per module.
