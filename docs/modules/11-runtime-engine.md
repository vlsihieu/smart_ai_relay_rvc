# Module 11 — Runtime, Engine & Application State Machine

| Field | Value |
|---|---|
| Module ID | `MOD-RUNTIME` (D1-RT, D1-SM traceability) |
| Source | `src/applications/src/r_app_runtime.c/.h`, `r_app_engine.c/.h`, `r_app_state_machine.c/.h`, `r_app_model.h`, `r_app_selftest.c` |
| Depends on | All services (polling), storage (boot/save), UI adapter (input/refresh) |
| Design overview | `docs/DESIGN_OVERVIEW.md` §4–§7 |

## 1. Purpose

The application core: owns the 5 ms cooperative loop, the single `r_app_snapshot_t` every other layer
reads, the command queue between UI/GENIE and control logic, and the engine that decides relay
outputs from manual/rule/schedule/safety requests.

## 2. Design idea

- **Snapshot pattern.** The runtime owns one static snapshot. Services publish readings into it
  (relay mask read-back, input masks, RTC fields, AI results); the engine writes decisions into it
  (effective relay requests, next actions); the adapter only reads it. There is no other shared state.
- **Commands, not callbacks.** Anything the UI or GENIE wants to *change* becomes a queued
  `r_app_cmd_t` executed in loop context, so control writes are serialized with polling and engine
  evaluation. Args are bit-packed (`R_APP_CMD_ARG_RELAY`, `R_APP_SCHED_PACK`, `R_APP_AI_RULE_PACK`).
- **Command queue.** Fixed ring of 16 `r_app_cmd_item_t { cmd, arg }` entries
  (`R_APP_CMD_QUEUE_SIZE`, must be a power of two; modulo indexing). `R_APP_Runtime_PostCommand()`
  is main-loop context only. It returns `false` before runtime init; when full it drops the command,
  logs `[APP] CMD queue full - dropped cmd=.. arg=..`, and raises toast `"System busy - try again"`
  once per overflow (`cmd_drop_reported`, cleared when a command is popped). Commands posted by
  GENIE after the loop's drain step execute on the next iteration.
- **Optional services, mandatory display.** Boot order brings the display/LVGL up first (a panel
  failure is the only fatal one → state machine ERROR, halt); every other service may fail with a
  warning + error-log entry and the loop continues degraded.

## 3. The loop (per iteration)

Measured elapsed (clamped 1..100 ms) → WDT kicks → drain commands → storage job step → GENIE poll →
buttons/relay/sys/AI(600 ms boot, 200 ms poll)/RTC(1 s)/inputs poll → engine tick → state sync →
toast countdown → adapter key input → LVGL handler → adapter refresh (200 ms). See
`DESIGN_OVERVIEW.md` §4 for the full timeline and `R_APP_Runtime_Loop5ms()` for the code.

## 4. Engine arbitration (the control core)

Priority `SAFETY > MANUAL > RULE > SCHEDULE` per relay channel. Manual ON latches; manual OFF during
an automatic request is an override that self-releases when the automatic request ends. The effective
mask is written only on change (`R_RELAY_SVC_SetMask(mask, changed)`), with dwell-busy retry next tick.
SAFETY forces the per-relay `relay_safe_mask` everywhere, cancels pulses/latches and stops programs.
Programs: one RUNNING at a time; AI-dependent programs refuse/auto-stop when the AI is offline.
Schedules: 3 slots/relay evaluated against the RTC minute (overnight windows handled), also computing
"next action" text. AI/PLC rules: WHEN (AI id/ANY, X level/edge, timer preset, X counter) + IF
(threshold, optional compare op, AND-mask, retentive timers/counters) + THEN (FOLLOW/PULSE) — full
field list in `r_app_model.h` (`r_ai_rule_t`), evaluation in `engine_evaluate_ai_rules()`.

## 5. AI subsystem (how many, which states)

Slots: 4 (`ai[4]`), exactly **one wired module** — `ai[0]` HuskyLens. States
NOT_CONFIGURED → CONNECTING → CONNECTED/OFFLINE; 3 failed queries → OFFLINE + E201 + AI programs
auto-stop. **Algorithm/model**: `ai.algorithm` (0..6, `r_husky_algorithm_t`) defaults to
`R_APP_AI_DEFAULT_ALGORITHM` and is switched at runtime by `R_APP_CMD_AI_SET_ALGORITHM`
(`R_APP_AI_ALGO_PACK(module, algorithm)` → `R_HUSKY_SVC_SetAlgorithm()`, rollback on failure, applied
on next connect if offline; session only). **Detection** folds into `detect_count`,
`detect_id_count[256]` and cumulative `product_count` (adds only growth vs previous query total;
resets on connect/disable/model switch); the `AI product count` rule target (`0x4000`) watches
`product_count`, while AI ID/ANY targets watch the per-query counts. "Test Recognition" never drives
relays. Details: `DESIGN_OVERVIEW.md` §6, module 07 for the camera protocol.

## 6. Status handling

System status is *derived*: WARNING iff the 16-entry error ring holds unacknowledged entries
(E100/E101/E102/E201), else READY. The application state machine
(BOOT/INIT/RUN⇄SAFE/ERROR/RESET, explicit transition table in `r_app_state_machine.c`) is synced from
`safety_active` every loop. Self-tests (`r_app_selftest.c`, Diagnostics → System Check) cover CRC,
GENIE framing/dispatch, storage validation, the state machine and PLC compare/AND helpers — pure logic,
no Flash writes, no relay drives.

## 7. Build integration

`Debug/src/applications/src/subdir.mk` (tracked). Runtime is only linked into `APP_DEMO_APP`;
in LCDTEST builds it is compiled but GC'd out.
