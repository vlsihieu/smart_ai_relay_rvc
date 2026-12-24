# UI 12 — AI Rules (dynamic screen 17: list + 21-field editor)

| Field | Value |
|---|---|
| Screen | Dynamic (adapter-built LVGL), prefix `s_ar_*` |
| Refresh | `ui_refresh_ai_rules()` |
| Entry | AI Actions → `View AI-Relay Rules` (`ui_open_ai_rules()`) |

## Purpose
Configure the 8 editable PLC/AI rules (module 11, §5): WHEN (target) → IF (threshold/compare/AND) →
THEN (relay follow/pulse), with live MATCH feedback from the camera.

## Layout — one screen, two modes (6 shared rows)
- **List mode**: rows `#<n> <target> <cmp><threshold> &<and_count>` + `R<relay> <Pulse dur|Follow>`;
  green while the rule condition is currently true, primary text when enabled, gray when disabled.
  An info line shows `Targets/Unknown` counts from real HuskyLens results (or the AI state).
  8 rules scroll via `s_ar_top`.
- **Editor mode**: 21 fields in a 6-row scroll window (`UI_AR_FIELD_COUNT`): Enabled; Target;
  Min/Preset; Compare (`None > < = >= <=`); Compare val (0–255); Relay (R1–R8); Action
  (Follow/Pulse); Pulse/Time preset; Retentive; AND X1..X12 (12 toggle fields).
  Target selector list: `Any`, AI IDs 0–255, X1–X12 × (ON/RISE/FALL/OFF), Timer presets
  (1/2/5/10/30/60 s), Counter X1–X12 — encoded in `match_id` with the `R_APP_RULE_TARGET_*` bases.

## Actions
- **Touch**: tap a list row → editor; in the editor tap left/right half of a row to decrease/increase
  (Enabled toggles directly).
- **Keys**: list — UP/DOWN select rule, RIGHT/SELECT open editor; editor — UP/DOWN select field,
  LEFT/RIGHT step the value, SELECT = step +1 (or toggle).
- Every change posts `AI_RULE_SET` (`R_APP_AI_RULE_PACK`) immediately and sets `dirty_program`;
  BACK: editor → list → AI Actions.

## Code map
Create `ui_ar_create()`; refresh `ui_refresh_ai_rules()`; move `ui_ar_move()`, step
`ui_ar_step_field()`, activate `ui_ar_activate()`, back `ui_ar_back()`; target encode/decode
`ui_ar_target_value/text/short()`; post `ui_ar_post()`.

## Verification
Code complete; rule semantics self-tested on target (`R_APP_Engine_SelfTest`). Pending: live MATCH
feedback against the real camera (TEST-HW-006/001F scope).
