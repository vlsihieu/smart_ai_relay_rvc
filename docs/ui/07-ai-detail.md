# UI 07 - AI Detail

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_AI_DETAIL` (7), EEZ, objects `ai_detail_*` |
| Refresh | `ui_refresh_ai_detail()` |
| Entry | AI Modules (tap/SELECT) |

## Purpose
Everything known about the selected AI module: identity, AI model (algorithm), live result, cumulative
product count and bound relay. This is also where the operator **switches the HuskyLens model** and
sees the product counter.

## Data shown
- Title = uppercase module name; badge = state or `DISABLED`.
- `v0` = `<module> * <iface>` (seeded `HuskyLens * UART`).
- `k1` label is set to `Model (tap)`; `v1` = active algorithm name + cumulative product count in
  parentheses: `Face Recognition (0)`, `Object Recognition (12)`.
- `v2` = last result + time when connected (`ID 01 (11:58)`), else `Waiting for response...` (amber) /
  error text (red) / `Disabled` / `No data yet`; `v3` = action relay (`Rule 1: R1 ON`) or `--`.
- No module configured -> all `--` with `No AI module configured`.

## AI models (HuskyLens algorithms)
The **algorithm runs inside the HuskyLens firmware**; the RA6M5 only selects it and queries results.
`r_ai_info_t.algorithm` holds the active model (session state, reset at boot to
`R_APP_AI_DEFAULT_ALGORITHM` in `r_app_config.h` - default `2` = Object Recognition). Seven values match
`r_husky_algorithm_t`:

| Value | Model | Typical use |
|---|---|---|
| 0 | Face Recognition | learned face IDs 1..N, ID 0 = unknown |
| 1 | Object Tracking | track a learned object ID |
| 2 | Object Recognition | learned product IDs on a conveyor (product counting) |
| 3 | Line Tracking | line-following output |
| 4 | Color Recognition | learned colour IDs |
| 5 | Tag Recognition | AprilTag-style tags |
| 6 | Object Classification | generic classification blocks |

Switching: tap the **Model** row (`k1`/`v1`) to advance one model, or hardware **LEFT/RIGHT** to
step backward/forward (wrapping 0..6). The adapter posts `R_APP_CMD_AI_SET_ALGORITHM` packed with
`R_APP_AI_ALGO_PACK(module, algorithm)`; the runtime applies it in `runtime_cmd_ai()`:
- module connected + enabled: calls `R_HUSKY_SVC_SetAlgorithm()`; on success it clears detection and
  resets `product_count`, toasts `AI model: <name>` and logs the event; on failure it rolls the stored
  model back and toasts `Model switch failed`;
- module not connected/disabled: stores the choice in `ai.algorithm` and applies on the next connect
  (`runtime_ai_connect()` switches after `R_HUSKY_SVC_Init()` if it differs from the service default);
  toast `Model: <name> (on connect)`;
- **session only**: the model selection is not persisted in the storage blob; after a reboot the
  configured default applies again.

## Product counting
Every HuskyLens query reports BLOCK results; `runtime_ai_update_result()` maintains
`ai.product_count` as an all-time total: it adds only the growth versus the previous query's total
(`s_rt.ai_prev_total`), so items leaving the frame never decrement it and a steady scene is not
re-counted on every 200 ms poll. On overflow it saturates at `0xFFFFFFFF`. The counter resets to 0 on
reconnect/disable and whenever the model is switched. Use algorithm 2 (Object Recognition) - or 1 - with
the products learned as IDs; the counter feeds AI Rules through the `AI product count` target
([12-ai-rules.md](12-ai-rules.md)) and is shown in parentheses on `v1`.

## Actions
- **Touch**: tap the Model row (`k1`/`v1`) -> cycle to the next algorithm; tap hint -> AI Actions;
  soft -> AI Modules.
- **Keys**: LEFT/RIGHT -> cycle the model; SELECT -> AI Actions; BACK -> AI Modules.

## Code map
Refresh `ui_refresh_ai_detail()`; model step `ui_ai_model_step()`, click `ui_on_ai_model()`, key
routing `ui_do_move()` case `SCREEN_ID_AI_DETAIL`; seed/connect/command/counting in `r_app_runtime.c`
(`runtime_seed_ai()`, `runtime_ai_connect()`, `runtime_cmd_ai()`, `runtime_ai_update_result()`,
`runtime_ai_algo_name()`).

## Verification
Code complete; `APP_DEMO_APP` and `APP_DEMO_LCDTEST` build with 0 warnings. Pending on-board: live
result shapes, `SetAlgorithm` round-trip and product counting against a real HuskyLens
(TEST-HW-006 scope).
