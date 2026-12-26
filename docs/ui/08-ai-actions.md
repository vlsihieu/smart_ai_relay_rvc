# UI 08 — AI Actions

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_AI_ACTIONS` (8), EEZ, objects `ai_actions_item0..3` |
| Refresh | `ui_refresh_ai_actions()` |
| Entry | AI Detail (hint/SELECT) |

## Purpose
Operate the AI module: test recognition, view/edit rules, reconnect, enable/disable.

## Data shown
- 4 rows: `Test Recognition`, `View AI-Relay Rules`, `Reconnect Module`,
  `Disable Module`↔`Enable Module` (label follows `ai[0].enabled`); badge `4/4`.

## Actions
- **Touch**: tap a row (`ui_on_ai_act`).
- **Keys**: UP/DOWN cycle rows; SELECT/hint `OK: Select` posts:
  `AI_TEST` (query + display only — **never drives relays**), open dynamic AI Rules (#17),
  `AI_RECONNECT` (re-probe), `AI_TOGGLE_ENABLE`.
- BACK → AI Detail. Runtime owns the safety semantics (offline → E201 + programs stop).

## Code map
Refresh `ui_refresh_ai_actions()`; act `ui_ai_act(idx)` → `runtime_cmd_ai()` in the runtime.

## Verification
Code complete. Note: the model picker lives on **AI Detail**, not in this menu - tap the `Model (tap)`
row or press LEFT/RIGHT there (see [07-ai-detail.md](07-ai-detail.md), "AI models").
