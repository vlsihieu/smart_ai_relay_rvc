# UI 07 — AI Detail

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_AI_DETAIL` (7), EEZ, objects `ai_detail_*` |
| Refresh | `ui_refresh_ai_detail()` |
| Entry | AI Modules (tap/SELECT) |

## Purpose
Everything known about the selected AI module: identity, function, live result, bound relay.
This is where the UI *names* the AI model — see the note below.

## Data shown
- Title = uppercase module name; badge = state or `DISABLED`.
- `v0` = `<module> • <iface>` (seeded `HuskyLens • UART`); `v1` = function (seeded
  `Face Recognition`); `v2` = last result + time when connected (`ID 01 (11:58)`), else
  `Waiting for response...` (amber) / error text (red) / `Disabled`; `v3` = action relay
  (`R1 ON`) or `--`. No module configured → all `--` with `No AI module configured`.

## "Which model?" — honest answer
The **model/algorithm runs inside the HuskyLens firmware**; the RA6M5 only queries results.
The default algorithm is Face Recognition (`R_HUSKY_SVC_DEFAULT_ALGORITHM`); the strings above are
seeded display labels in `runtime_seed_ai()`, not read back from the camera. The driver supports 7
HuskyLens algorithms and `R_APP_Camera_SetMode()` can switch them, but **the UI exposes no model
picker** (AI Actions has none) and the runtime never calls it. Adding one = an AI Actions row +
`SetMode` call + updating `ai.function` from the chosen algorithm.

## Actions
- Hint `Actions →` / SELECT → AI Actions; soft/BACK → AI Modules. No key cursor (display page).

## Code map
Refresh `ui_refresh_ai_detail()`; seed in `r_app_runtime.c: runtime_seed_ai()`.

## Verification
Code complete. Pending: live result text shapes vs real HuskyLens replies (TEST-HW-006 scope).
