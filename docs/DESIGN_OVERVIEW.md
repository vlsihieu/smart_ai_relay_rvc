# Design Overview — Smart AI Relay v2 firmware (RA6M5)

Purpose: explain the **ideas** behind the code — architecture, layering, include rules, data flow,
state handling — clearly enough that a reviewer can understand the system and re-implement it from
scratch. Per-module deep dives live in `docs/modules/`; traceability IDs in `docs/TRACEABILITY.md`;
feature status in `docs/FIRMWARE_UI_CHECKLIST.md`.

---

## 1. Product idea in one paragraph

An industrial smart relay (PLC-lite) on Renesas RA6M5: 8 relay outputs, 12 opto inputs, an AI camera
(HuskyLens), RTC schedules, editable PLC/AI rules, a touch/keypad LVGL UI, RS485 + USB communication
(including a legacy GENIE PC-LINK protocol), Wi-Fi module support, and configuration persisted in the
MCU's internal Data Flash. The firmware is **bare-metal cooperative** (no RTOS): one 5 ms main loop
polls everything, evaluates rules/schedules, drives relays through a priority arbiter, and redraws the
UI. Everything is statically allocated — **no `malloc` anywhere in product code**.

## 2. Design principles

1. **Strict layering, one direction only.** Drivers talk to FSP; services wrap drivers; the application
   (runtime/engine/adapter) talks only to services. The UI never sees a driver or an FSP instance.
2. **Snapshot = single source of truth.** The runtime owns one `r_app_snapshot_t`. Services write their
   readings into it; the engine computes control decisions into it; the UI adapter only *reads* it and
   *posts commands* back through a queue. No shared mutable globals between layers beyond the snapshot.
3. **Commands, not callbacks, for writes.** UI events never touch hardware. They post
   `R_APP_Runtime_PostCommand(cmd, arg)`; the runtime executes them next loop in main-loop context
   (relay manual/pulse/safe, program start/stop, rule/schedule edits, save/load, RTC set, restart...).
4. **Optional services.** Every service init may fail; the runtime logs a warning and keeps running
   (e.g. no RTC → clock shows `--:--`, input rules stay inactive). Only the display is mandatory —
   LVGL is useless without a panel, so display-init failure halts into the app state machine ERROR.
5. **Generated code is sacred.** EEZ screens (`src/ui/core/**` generated files) and FSP output
   (`ra_gen/`, `ra/`) are never hand-edited; all customization happens in adapter/service code around them.
6. **Bounded everything.** Fixed-size buffers, ring buffers, clamped timers, saturating counters,
   timeouts on every blocking call. Strict compiler flags (`-Wconversion`, `-Wshadow`, ...): the build
   must stay at **0 warnings** for both `APP_DEMO_APP` and `APP_DEMO_LCDTEST`.
7. **Diagnostics by design.** Errors enter a 16-entry ring with codes (E100 RTC no-response, E101 clock
   not set, E102 RTC read fail, E201 AI lost), shown on the Diagnostics screen; state transitions and
   storage/transport events are logged via `APP_PRINT` to SEGGER RTT.

## 3. Layers and blocks

```
┌──────────────────────────────────────────────────────────────────────────────────────────────┐
│ UI layer        EEZ generated screens (15)  +  lvgl_port (flush scale, touch indev, tick)      │
│                 r_ui_adapter (bind/refresh/cursor/touch dispatch, 3 dynamic screens)           │
├──────────────────────────────────────────────────────────────────────────────────────────────┤
│ Application     r_app_runtime (5 ms loop, command queue)   r_app_engine (arbiter, programs,   │
│                 r_app_storage (Flash A/B FSM)   r_app_genie (protocol dispatcher)              │
│                 r_app_state_machine   r_app_selftest   per-transport controllers (rs485/usb/…) │
├──────────────────────────────────────────────────────────────────────────────────────────────┤
│ Services        relay · button · iopin · rtc · display · husky · rs485 · usb · wifi · system  │
│                 (lifecycle Open/Process/Close, config headers, event latching, health states)  │
├──────────────────────────────────────────────────────────────────────────────────────────────┤
│ Drivers         ili9341(+touch) · relay · btn · iopin · rtc · husky · rs485(UART+DE) · usb(CDC)│
│                 cjm410(AT) · storage_flash(Data Flash) · wdt_ext · gfx                          │
├──────────────────────────────────────────────────────────────────────────────────────────────┤
│ FSP (generated) ra_gen/hal_data (SPI0/UART/I2C/USB/Flash/WDT instances, pins) + ra/fsp HAL     │
└──────────────────────────────────────────────────────────────────────────────────────────────┘
```

### Include rules (who may include whom)
- `src/ui/core/**` (EEZ + lvgl_port) includes LVGL, `hal_data.h` (through the port), EEZ headers.
  It must **not** include application or driver headers. (`lvgl_port.c` includes `r_app_config.h` only
  for the input-mode/panel macros — configuration, not logic.)
- `r_ui_adapter.c` includes the runtime snapshot/command API, engine field enums, storage enums, the
  display service (calibration/touch wrappers) and `r_btn_service.h` (action codes). It must **never**
  include a driver header (`r_ili9341.h`, `r_relay.h`, ...) — the one historical exception class is the
  demo files (`r_demo_*.c`), which are bring-up tools, not product code.
- `r_app_runtime.c` includes **services only** (+ engine/storage/state-machine/adapter/genie app headers).
- Service `.c` files include their driver header + FSP `hal_data.h`; service headers expose only
  service types (no FSP types leak upward except `fsp_err_t`).
- The GENIE module includes the *application* transport controllers (`r_app_rs485.h`, `r_app_usb.h`),
  never the services or drivers directly — it is the sole poller of both transports.
- `ra_gen/hal_data.h` is generated; the two hand-wired exceptions (FSP pin rewrite, SPI0 DTC instance)
  carry "re-apply after regenerate" comments in place.

### File map (own code; generated/third-party excluded)
| Area | Files | Role |
|---|---|---|
| `src/applications/src` | `r_app_main.c` | Demo dispatch (`APP_DEMO_SELECT`) — the single entry after `hal_entry()` |
| | `r_app_runtime.c` (1.7k lines) | Boot order, 5 ms loop, command queue, service polling, error log |
| | `r_app_engine.c` (1.5k) | Relay arbiter, programs, schedules, AI/PLC rule evaluation |
| | `r_app_storage.c` | Schema-v3 A/B records, non-blocking save FSM, boot load |
| | `r_app_genie.c` + `r_genie_protocol.c/.h` | GENIE framing/checksum + command dispatcher + transport glue |
| | `r_app_state_machine.c` | BOOT/INIT/RUN/SAFE/ERROR/RESET transition table |
| | `r_ui_adapter.c` (6.6k) | All widget binding/refresh/navigation for EEZ + dynamic screens |
| | `r_app_rs485.c`, `r_app_usb.c`, `r_app_wifi.c`, `r_app_bridge.c`, `r_app_btn.c`, `r_app_relay.c`, `r_app_rtc.c`, `r_app_iopin.c`, `r_app_camera.c`, `r_app_display.c`, `r_app_controller.c` (empty TU) | Per-device application controllers (lifecycle, timeout/error escalation, stats) |
| | `r_ui_icons.c`, `r_app_selftest.c`, `r_demo_*.c` (12) | Icon bitmaps, on-target tests, per-driver demos |
| `src/services/<dev>` | `r_<dev>_service.c/.h` + `*_cfg.h` | Uniform service pattern (see §11) |
| `src/drivers/<dev>` | `r_<dev>.c/.h` | Hardware-facing drivers over FSP instances |
| `src/ui/core` | `lvgl_port.c/.h` (own), `screens.c/.h` + stubs (EEZ-generated) | LVGL port vs generated screens |
| `src/platform` | `r_wdt_ext`, app error/log helpers | Board platform glue |

## 4. The 5 ms runtime loop (the heartbeat)

`R_DEMO_App_Run()` → `R_APP_Runtime_Init()` once, then forever:
`R_APP_Runtime_Loop5ms()` + `lvgl_port_delay_ms(5)` (WFI wait).

**Init order** (first frame early): snapshot defaults → state machine INIT → engine defaults →
storage init + boot load → **display service** (fail = ERROR halt) → touch calibration load →
LVGL port + first frame → UI adapter init → services (sys/relay/btn/iopin/RTC, each optional) →
GENIE transports (non-fatal) → external WDT enable → state RUN.

**Each loop iteration**, in order:
1. Measure real elapsed ms from the SysTick LVGL tick (clamped 1..100 ms); kick external WDT;
   refresh internal FSP WDT every 50 ms.
2. Drain the runtime command queue (UI/GENIE requests take effect here, main-loop context).
3. Advance the non-blocking storage save job (one 64 B chunk).
4. Poll GENIE transports — frames dispatch synchronously and *post* commands (executed next loop).
5. Poll buttons (actions latched), relay service (read back real output mask/pulse mask),
   system (uptime), AI cadence (boot probe at 600 ms, query every 200 ms), RTC (1 s), inputs.
6. `R_APP_Engine_Tick()` — schedules + programs + AI rules → effective relay mask → service write
   (only on change, diff-masked).
7. State-machine sync (RUN↔SAFE from `safety_active`), toast countdown.
8. `R_UI_Adapter_ProcessInput()` (hardware keys), `lvgl_port_handler(elapsed)`, adapter refresh
   every 200 ms (only the active screen's widgets are rewritten, and only on change).

**Command queue**: fixed ring of 16 `(cmd, arg)` pairs (`R_APP_Runtime_PostCommand`). Args are bit-packed
macros (`R_APP_CMD_ARG_RELAY`, `R_APP_SCHED_PACK`, `R_APP_AI_RULE_PACK`, ...) so one `uint32_t` carries
channel+value. Queue full → post returns false (runtime logs/toasts once until drained; GENIE still ACKs the frame).

## 5. Engine design (control intelligence)

**Relay arbiter** — four sources request each channel; effective mask =
`SAFETY ? safe_mask : MANUAL_latch | (RULE_auto & ~manual_off) | SCHEDULE`. Manual ON latches;
manual OFF during an automatic request becomes a timed override that self-releases when the automatic
request ends. Writes go through `R_RELAY_SVC_SetMask(mask, changed_channels)` only on change;
a dwell-busy failure keeps a pending flag and retries next tick. Pulses bypass the mask
(`R_RELAY_SVC_PulseChannel` auto-releases in the relay service).

**Programs** — up to 20 slots in the snapshot (4 seeded samples); lifecycle
UNCONFIGURED→READY→RUNNING→STOPPED/DISABLED/ERROR, exactly one RUNNING at a time (starting one stops
the previous). AI-dependent programs refuse to start (or auto-stop) when the AI module is offline.

**Weekly schedules** — 3 slots × 8 relays: days-mask + ON/OFF times + enable. Evaluated against the
RTC minute (with overnight-window handling); also computes per-relay "next action" text.

**AI/PLC rules (WHEN–IF–THEN)** — 8 editable rules (`r_ai_rule_t`). WHEN = target selector:
AI ID/ANY, input X1–X12 level/rising/falling/off, timer presets (1/2/5/10/30/60 s windows), or
X-edge counter. IF = `min_count` threshold, optionally refined by `compare_op/value`
(NONE/GT/LT/EQ/GE/LE) and an AND-mask of extra inputs; timers/counters can be *retentive*
(state held across evaluations, reset on disable/load). THEN = FOLLOW (hold relay while true) or
PULSE (fire once on the rising edge for `pulse_ms`). Rule runtime state (timer phases, counter
values, edge memories) lives in the engine and resets via `R_APP_Engine_RuleRuntimeReset()` after a
config load; the *configuration* persists in storage schema v3.

## 6. AI subsystem — how many models, which states

- **Model slots**: the snapshot reserves **4 AI module slots** (`ai[4]`, `ai_count`). In practice the
  runtime wires exactly **one physical module: ai[0] = HuskyLens** (SCI7 UART, 9600 8N1). Modules
  1–3 exist in the data model/UI types but are never probed — adding a second camera means extending
  the runtime cadence, not the model.
- **States** per module: NOT_CONFIGURED → CONNECTING → CONNECTED / OFFLINE (+ `enabled` gate).
  Boot probe once after 600 ms; while connected, one `QUERY_ALL` every 200 ms; 3 consecutive failures
  → OFFLINE + error E201 + auto-stop AI-dependent programs; manual reconnect from AI Actions.
- **Model/algorithm selection**: `ai.algorithm` (`r_husky_algorithm_t` 0..6: Face Recognition,
  Object Tracking, Object Recognition, Line Tracking, Color Recognition, Tag Recognition, Object
  Classification) starts at `R_APP_AI_DEFAULT_ALGORITHM` (`r_app_config.h`, default 2 = Object
  Recognition) and is **session state** (not persisted). AI Detail shows the model name; tapping the
  Model row or pressing LEFT/RIGHT posts `R_APP_CMD_AI_SET_ALGORITHM`
  (`R_APP_AI_ALGO_PACK(module, algorithm)`) -> `R_HUSKY_SVC_SetAlgorithm()`; a failed switch rolls
  back, a switch while offline is stored and applied on the next connect. Switching clears detection
  and restarts the product counter.
- **Detection model**: each query's BLOCK results fold into `detect_count` (total),
  `detect_id_count[256]` (0 = unknown/unlabelled, 1..255 = learned IDs), plus a human-readable
  `last_result` (`ID 01 x3`, `Unknown x2`, `No target`). Rules match against these counts/IDs.
- **Product counting**: `ai.product_count` is the cumulative number of BLOCKs seen since connect/model
  switch - each query adds only the growth versus the previous total (`s_rt.ai_prev_total`), saturates
  at `0xFFFFFFFF`, and resets on reconnect/disable/model switch. Displayed on AI Detail
  (`<Model> (<count>)`) and exposed to rules as the `AI product count` target (`0x4000`).
- **Safety rule**: "Test Recognition" only queries and displays — it never posts relay commands.

## 7. Status handling (three independent axes)

1. **System status** (`sys_state`): derived, not stored from hardware — READY when no unacknowledged
   error-log entries exist, else WARNING. ERROR exists in the enum for completeness; runtime paths set
   WARNING via the log. The error ring (16 entries, E-codes above) supports ACK per entry and
   clear-ACKed; re-adding an already-logged code is a no-op so ACKed faults don't reopen.
2. **Application state machine**: BOOT → INIT → RUN ⇄ SAFE, plus ERROR (fatal init) and RESET
   (restart/factory). Transitions go through an explicit table in `r_app_state_machine.c` (invalid
   transitions rejected + logged); the runtime syncs RUN↔SAFE from `safety_active` every loop and
   publishes `app_state/app_prev_state/app_transition_count` in the snapshot.
3. **Subsystem health**: each application controller has its own small state enum —
   storage (`save_state` IDLE/OK/ERROR/PENDING + slot/seq/CRC per group), RS485 transport
   (READY/DEGRADED/FAULT by consecutive-error threshold, with `Recover()` reopening at the saved baud),
   USB (READY/FAULT), GENIE (transport-up flags + frame/error counters). The Diagnostics screen and the
   Settings > Program/Storage screen surface these verbatim from the snapshot.

## 8. Storage design (schema v3)

Two independent A/B record groups in internal Data Flash (8 KB total): **Program** group
(schedules, programs, AI rules — 2,560 B slots at `0x08000000`/`0x08000A00`) and **Settings** group
(device/relay names, safe mask, pulse presets — 512 B at `0x08001400`/`0x08001600`), each record
 carrying magic, schema version, sequence, payload CRC32 and length. Save is a non-blocking FSM
(erase → write 64 B chunks → read-back verify → flip active slot), one chunk per runtime loop with
external-WDT kicks between chunks; boot loads the highest valid sequence per group and falls back to
defaults (with an error toast) if both are invalid. Touch calibration lives in its own record at
`0x08001800`. Factory clear erases all four slots (invoked by the reset command path).

## 9. UI design (full reference: `docs/ui/README.md`)

- **Two kinds of screens**: 15 EEZ-generated screens (hand-edits are lost on regeneration — never touch
  `screens.c`) and 3 dynamic screens built by the adapter directly with LVGL calls (Relay Details #16,
  AI Rules #17, Program/Storage #18), plus a 4-corner touch-calibration overlay. The adapter binds
  callbacks onto the generated `objects.*` widgets once at init; EEZ registers no events itself.
- **Refresh model**: every 200 ms the adapter refreshes only the *active* screen (status bars always),
  writing text/color/style only when changed — this keeps LVGL redraws partial and cheap. All widget
  text/colors come from the snapshot; all writes go back as runtime commands.
- **Input model**: touch (LVGL indev fed by the display service, mapped design→panel coords in
  `lvgl_port`) and hardware keys (7 buttons → semantic actions → adapter cursor/select/back/front)
  run in parallel; the build-time `APP_INPUT_MODE_SELECT` macro (BOTH default) can disable either path
  (button service never opened / touch panel never polled). The key cursor (`s_hw_focus`) highlights
  the focused row/tile/field; every interactive screen is reachable without touch.
- **Theme**: a restrained Siemens-style light palette (`UI_COLOR_*` in the adapter). Because EEZ bakes
  its own dark styles, a one-time walk at init recolors baked dark surfaces to white and baked light
  labels to dark slate, then tints roots/footers/titles explicitly. Icons are pre-rendered RGB565
  bitmaps overlaid by the adapter (generated glyph labels hidden).

## 10. GENIE protocol design

Legacy ASCII PC-LINK protocol (19200 8N1, STX/ETX framing, additive checksum as 2 ASCII hex digits,
400 ms host timeout + 2 retries). `r_genie_protocol` is a pure byte-stream parser (no I/O);
`r_app_genie` owns the transports as sole poller (RS485 silence-framed frames at 19200 baud; USB via a
raw tap ring inside `R_USB_SVC` so binary STX/ETX frames survive line assembly), decodes
`?`-prefixed requests, and maps commands onto product concepts: MR/ST/RU ↔ program run state
(starts/stops via the command queue), CR/CW ↔ relay/input masks (+ module coil overlay), LR/LW and
FR/FW ↔ session RAM images (the product's native model is programs/rules, so ladder/FB payloads are
stored opaquely and round-tripped), BR/BW ↔ block-value images (BW R also stages the RTC), CL clears
only the GENIE images (never product storage), FC reports internal-flash presence, MW/PA (points
code, 4-digit password) are session-RAM only. Write guards: RUN-disabled commands (LW/FW/CL/FC) are
refused with error `2` while a program runs and `3` in secret mode (module flag OR product SAFE).
Malformed frames get an error-`1` reply at ETX. Full mapping: `docs/design/GENIE_DESIGN_REFERENCE.md` §4.

## 11. Driver/service pattern (the template every hardware block follows)

Each hardware block is split in two:
- **Driver** (`src/drivers/<dev>/`): thin wrapper over one FSP instance (or raw GPIO). Blocking calls
  are bounded (semaphore spin with timeout loops); protocol details (register sequences, packet
  formats) live here and nowhere else.
- **Service** (`src/services/<dev>/`, with a `*_cfg.h` for board constants): lifecycle
  `Init/Process(elapsed_ms)/Close`, accumulates elapsed time itself, latches events into an output
  struct, tracks a health state, and exposes stats. The application polls `Process` once per loop —
  services never block the loop beyond their bounded internal waits.

To add a new peripheral: clone this pattern (driver → service → optional app controller → snapshot
fields → runtime poll → UI), add the FSP instance in the Configurator, and register the object in the
managed build. Demo files (`r_demo_<dev>.c`) exercise drivers directly for bring-up.

## 12. Build system & selectors (all in `r_app_config.h` unless noted)

- `APP_DEMO_SELECT` - exactly one demo runs per build (12 = APP, the product default;
  11 = LCDTEST diagnostic, selectable for panel bring-up). Other demos still compile; unused code is GC'd.
- `APP_INPUT_MODE_SELECT` — BOTH / BUTTONS / TOUCH UI input paths.
- `R_LCD_PANEL_SELECT` — TFT controller preset (6 panels; see `docs/modules/04-display-ili9341.md` §9).
- Build: e2studio managed build. `Debug/**/subdir.mk` files are tracked in this repo and list every
  source; when adding a `.c` file, add its C_SRCS/C_DEPS/OBJS lines (the GENIE module is the worked
  example). Command line: prepend the GCC 10.2 + chocolatey bin dirs to PATH, then
  `make -C smart_ai_relay_rvc_freertos/Debug -j8 all`. Gate: APP + LCDTEST at 0 warnings.

## 13. Reading guide for reviewers (re-implementation path)

1. `docs/FIRMWARE_UI_CHECKLIST.md` — what exists, what doesn't (10 min).
2. `src/applications/inc/r_app_model.h` — the snapshot: every datum the system knows (the contract).
3. `src/applications/inc/r_app_runtime.h` + the loop in `r_app_runtime.c` (`R_APP_Runtime_Loop5ms`) —
   boot order, command queue, polling cadence (§4 above).
4. `src/applications/src/r_app_engine.c` — arbiter, programs, schedules, rule evaluation (§5–6).
5. `src/applications/src/r_app_storage.c` + `r_app_storage.h` — record layout and save FSM (§8).
6. `src/applications/src/r_ui_adapter.c` — how screens bind/refresh/navigate (§9); skim the refresh
   functions per screen rather than reading linearly.
7. `src/applications/src/r_app_genie.c` — dispatcher mapping table (§10) against
   `docs/design/GENIE_DESIGN_REFERENCE.md`.
8. One driver+service pair end-to-end (e.g. `r_btn` → `r_btn_service` → runtime poll → adapter
   `ProcessInput`) — the pattern repeats everywhere (§11).
9. `src/applications/src/r_app_selftest.c` — executable specification of the pure logic.

Conventions: every own-source file starts with a `@file/@brief/@details` header (generated EEZ/FSP
files are the exception and are marked as such in §3); logs via `APP_PRINT` (SEGGER RTT ch. 0);
traceability IDs (`D1-…`, `RDISP-CR-…`, `OPEN-…`) in comments match `docs/TRACEABILITY.md`.
