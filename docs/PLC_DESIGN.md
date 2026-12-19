# PLC Design on RA6M5 — Driver + EEZ UI Integration Scenario

> Goal: turn the Smart Relay board (RA6M5) into a **mini PLC** — a program made up of multiple steps
> (step) controlling relays by time/input/AI, operated and monitored via the EEZ/LVGL UI on the ILI9341 touch display,
> reusing all drivers fixed in `DRIVER_DESIGN_RA6M5.md`. This document is a phased design for incremental implementation,
> each phase builds independently and has its own verification criteria.

---

## 1. Current Status (phase 0 complete)

- All drivers in `src/drivers/**` have been reviewed/fixed and compile cleanly; **full firmware links successfully**
  (text 307668 B / data 4998 B / bss 227934 B including LVGL) at `Debug/spi_ek_ra6m5_ep.hex`.
- The EEZ/LVGL UI has been integrated into the project's existing structure: headers in `src/ui/core/inc/`,
  sources in `src/ui/core/src/` (keeping the EEZ-generated file names: `screens.*`, `ui.*`, `images.*`, `styles.*`,
  plus `lvgl_port.*` as the hardware bridge). All **15 screens** are compiled, and boot loads
  `SCREEN_ID_MAIN_MENU` (the main menu/home screen).
- `hal_entry` is now the integrator: initializes each driver via services, a 5 ms loop servicing button/relay/RS485/USB/WiFi/Husky
  and `lvgl_port_handler(5)` (LVGL owns touch).
- The EEZ UI is currently **completely static** (fixed sample text, no actions/flow variables wired down to drivers).
  This is exactly the work of the phases below.

## 2. Target Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│ UI EEZ/LVGL  (src/ui/core, 15 screens — generated code kept)    │
│  MAIN_MENU · HOME · PROGRAMS · PROGRAM_DETAIL/ACTIONS ·         │
│  AI_MODULES/DETAIL/ACTIONS · RELAY_CONTROL/SCHEDULE ·           │
│  STATUS_SYSTEM/NETWORK/DIAG · SETTINGS · QR                     │
└──────────────▲──────────────────────────────────┬───────────────┘
               │ binding state / writes event     │ lv_task_handler, tick 5 ms
┌──────────────┴──────────────────────────────────▼───────────────┐
│ PLC UI ADAPTER (new: src/ui/core/src/plc_ui_adapter.c)           │
│  - every 200 ms: push snapshot to screen labels/switches/LEDs   │
│  - register events: tile, Start/Pause/Stop, relay switch…       │
└──────────────▲──────────────────────────────────┬───────────────┘
               │ plc_state_t (shared snapshot)    │ commands Start/Stop/SetChannel…
┌──────────────┴──────────────────────────────────▼───────────────┐
│ PLC RUNTIME (new: src/applications/src/r_plc_engine.c)           │
│  - Program store (RAM first, Data Flash in phase 6)              │
│  - Scan cycle 10 ms: read input → run step → write relays       │
│  - RunState: STOP / RUN / PAUSE / FAULT, manual-force override  │
└──────────────▲──────────────────────────────────┬───────────────┘
               │ R_*_SVC_* (existing services)    │
┌──────────────┴──────────────────────────────────▼───────────────┐
│ DRIVER (fixed in previous round) → FSP instances → hardware     │
│  relay · button · iopin · ili9341/touch · rtc(DS1307) ·          │
│  rs485 · husky(UART) · cjm410(WiFi UART) · usb(CDC)              │
└─────────────────────────────────────────────────────────────────┘
```

Architectural decisions:

1. **Do not modify EEZ-generated code** (`screens.c` 383KB). All wiring is done in `plc_ui_adapter` — using the global variable
   `objects` (425 widgets declared in `screens.h`) + registering additional LVGL event callbacks on those widgets.
   If EEZ regenerates the UI, only the adapter needs to be kept unchanged.
2. **PLC runtime lives in the application layer** (`src/applications/src/r_plc_engine.c`), calling drivers through the existing service layer
   (`R_RELAY_SVC_*`, `R_RTC_SVC_*`, `R_HUSKY_SVC_*`, `R_CJM410_SVC_*`, `R_RS485_SVC_*`, `R_BTN_SVC_*`).
3. **Bare-metal cooperative, no RTOS added:** reuse the existing 5 ms loop as the system tick.
   - Every cycle (5 ms): `lvgl_port_handler(5)` instead of `TouchProcess`, `R_USB_CDC_Poll`, the `*_Process(5,…)` calls.
   - Every 10 ms: `plc_engine_scan()` (reads input already debounced at the driver layer → runs step logic → writes relays).
   - Every 200 ms: Husky query (already in the integrator) + `plc_ui_refresh()` pushes data to the UI.
4. **Single data source for the UI:** the adapter only reads the `plc_state_t` snapshot updated by runtime/services —
   the UI never calls drivers directly. Conversely, UI actions only send *commands* (Start, SetChannel…) to the runtime,
   and the runtime decides whether to execute them (safety/interlocks are checked here, not in the UI).

## 3. PLC Data Model (proposed)

```c
typedef enum { PLC_STOP, PLC_RUN, PLC_PAUSE, PLC_FAULT } plc_run_state_t;

typedef enum {
    PLC_COND_TIME,        /* advance step when step duration elapsed */
    PLC_COND_BUTTON,      /* advance on button event (mask from R_BTN_SVC_Process) */
    PLC_COND_INPUT,       /* advance when input mask (IOPIN) reaches required level */
    PLC_COND_AI_DETECTED, /* advance when Husky reports object with learned id */
    PLC_COND_TIME_OR_INPUT
} plc_cond_type_t;

typedef struct {
    const char   *name;          /* step label, shown on PROGRAM_DETAIL */
    uint8_t       relay_mask;    /* state of the 8 relays in this step */
    uint32_t      duration_ms;   /* step duration (TIME condition) */
    plc_cond_type_t cond;
    uint8_t       cond_mask;     /* button/input/AI-id mask for the condition */
    bool          cond_active_high;
} plc_step_t;

typedef struct {
    const char       *name;      /* e.g. "Office Mode" (exact sample label in UI) */
    uint8_t           step_count;
    const plc_step_t *steps;
} plc_program_t;

typedef struct {                       /* snapshot for the UI adapter */
    plc_run_state_t   run_state;
    uint8_t           program_index, step_index;
    uint32_t          step_elapsed_ms;
    uint8_t           relay_mask;      /* from R_RELAY_SVC_GetMask */
    uint8_t           force_mask;      /* channel under manual force (manual override) */
    uint8_t           btn_pressed_mask;
    uint8_t           input_mask;      /* IOPIN once schematic available — phase 4 */
    uint16_t          hour, minute, second;   /* from R_RTC_SVC_GetDateTime */
    bool              wifi_ready;  uint32_t wifi_rx_bytes, wifi_uart_errors; /* R_CJM410_SVC_GetDiag */
    bool              ai_ready;    uint16_t ai_result_count;                 /* R_HUSKY_SVC snapshot */
    uint32_t          rs485_tx_bytes, usb_tx_bytes;                          /* stats for STATUS_DIAG */
} plc_state_t;
```

## 4. Mapping of the 15 EEZ Screens ↔ PLC Functions

| EEZ Screen | PLC Function | Binding data (from where) | Action (sends runtime command) |
|---|---|---|---|
| MAIN_MENU | Main home screen: 6 navigation tiles | statusbar: `m_relay_cnt` = number of relays ON (mask), `m_clock` = RTC time, `m_wifi`/`m_ai` + `m_ai_led` = WiFi/AI status | Touch a tile → corresponding `loadScreen(...)` |
| HOME (`SCREEN_ID_HOME`) | System overview | `home_k0..v4`: Program/State, Relay x/8, Clock, WiFi, AI; badge = RUN/STOP | Menu button returns to MAIN_MENU |
| PROGRAMS | Program list | Program names from the program store (RAM in phase 3, Flash in phase 6) | Select a program → PROGRAM_DETAIL |
| PROGRAM_DETAIL | View steps of the selected program | Step names, relay mask per step, current step highlighted | Return to the list |
| PROGRAM_ACTIONS | Run/stop a program | Status badge + current step + remaining step time | **Start / Pause / Stop** → `plc_engine_command(...)` |
| AI_MODULES | HuskyLens status + algorithm selection | `IsReady`, currently selected algorithm | Select algorithm → `R_HUSKY_SVC_SetAlgorithm` |
| AI_DETAIL | Latest recognition results | `result_count`, info frame, each result (type, id, coordinates) from `R_HUSKY_SVC_GetResult(i)` | Refresh (re-query) |
| AI_ACTIONS | Learn/sample | Status of the last command | Learn(id) / Forget / SavePhoto / SaveModel / LoadModel → the corresponding `R_HUSKY_SVC_*` APIs (SEN0305 command codes fixed in the previous round) |
| RELAY_CONTROL | Control 8 relays | 8 switches = real mask (`R_RELAY_SVC_GetMask`), badge | Toggle a switch → `R_RELAY_SVC_SetChannel(ch, on)`; a channel being driven by the PLC shows "auto" status, manual toggling = force override (phase 2) |
| RELAY_SCHEDULE | Relay scheduling by RTC time | Current time from DS1307 | (Phase 6) add/delete schedules: hour/minute + relay mask |
| STATUS_SYSTEM | System information | Firmware/FSP 6.5.0, 200 MHz clock, per-driver status (ready/not-ready from the integrator) | — |
| STATUS_NETWORK | Network/WiFi | `R_CJM410_SVC_GetDiag` (RX/TX, UART errors), SoftAP/Station status | (Phase 6) StartSoftAp/ConnectStation via existing services |
| STATUS_DIAG | Diagnostics | Counters: RS485 stats, USB stats, RTC last FSP error, Husky last status, number of PLC FAULTs | Reset counters |
| SETTINGS | Settings list | Setting items (date/time, WiFi…) | Set RTC time via `R_RTC_SVC_SetDateTime` (phase 6) |
| QR_SCREEN | Device information as QR/text | Device name, firmware, SSID | — (static) |

The statusbar shared by all screens (`<screen>_relay_cnt`, `<screen>_clock`, `<screen>_wifi`, `<screen>_ai_led`)
is updated by the adapter once for all prefixes — no need to write it 15 times.

## 5. Main Operating Scenario (sample scenario for verifying each phase)

```
Boot
 └─ MAIN_MENU shown (statusbar: RTC clock running, WiFi/AI present or not shown correctly)
     ├─ touch Home tile ──► HOME: shows "Program: Office Mode · State: STOP · Relay 0/8"
     ├─ touch Program tile ──► PROGRAMS: select "Office Mode"
     │     └─► PROGRAM_DETAIL: shows the steps (e.g. B1: R1+R2 30 s → B2: R1 10 s → B3: all off)
     │           └─► PROGRAM_ACTIONS: press START
     │                 ├─ badge switches to RUNNING, B1 lit, relays R1/R2 actually close
     │                 ├─ after 30 s (or press OK button) → auto-advance B2… → B3 → STOP, relays back to 0
     │                 ├─ press STOP at any time → all relays immediately return to safe mask (0)
     │                 └─ go to RELAY_CONTROL and manually toggle R5 → R5 closes, marked FORCE;
     │                    while PLC is RUN it does not overwrite R5 until force is removed
     ├─ touch AI tile ──► AI_MODULES shows Husky Ready → AI_ACTIONS: Learn ID 1 → AI_DETAIL shows result
     └─ touch Status tile ──► STATUS_DIAG shows counters increasing during RS485/USB communication
```

## 6. Implementation Phases

### Phase 0 — Foundation (COMPLETE)
Drivers fixed + LVGL boots to the Main Menu screen, integrator runs all background services.
*Phase exit criteria:* flash `Debug/spi_ek_ra6m5_ep.hex` to the board, display reaches Main Menu, a touched tile responds
(at least tiles switch screens via `loadScreen` attached in phase 2 — navigation not yet wired to events).

### Phase 1 — Live UI: one-way data binding (do right after phase 0)
- Write `plc_ui_adapter.c`: every 200 ms take a snapshot (relay mask, RTC, WiFi diag, Husky ready/result count,
  run-state) and write it to the labels/LEDs of the **shared statusbar** and the **HOME** screen with `lv_label_set_text`
  on `objects.*` (without modifying `screens.c`).
- The clock on every screen follows the real DS1307 instead of the sample text "12:00".
*Extension:* also update `STATUS_DIAG` (counters) and `STATUS_NETWORK` (WiFi diag).
**Verification:** toggle a relay with a button/external communication → the "R x/8" count on Home changes accordingly;
unplug WiFi/camera → the AI/WiFi labels change state; the clock matches real time.
*Dependencies:* none. Do this phase first because it is cheap and the effect is visible immediately.

### Phase 2 — Touch control (two-way events)
- The adapter registers `lv_obj_add_event_cb`:
  - Tiles on MAIN_MENU + home button on the statusbar → `loadScreen()` to the correct screen.
  - 8 switches on RELAY_CONTROL → `R_RELAY_SVC_SetChannel()`; switches re-display the real mask on every refresh
    (avoiding state mismatch while the PLC is driving).
  - Start/Pause/Stop buttons on PROGRAM_ACTIONS → send commands into the runtime (runtime in phase 3; this phase temporarily
    wires Start/Stop to a static sample program to prove the control path).
- Safety rule: relays only change via services (with a 50 ms anti-chatter dwell already present); all commands go through the runtime
  so phase 3 can attach centralized interlocks.
**Verification:** touch navigation is smooth, toggling relays closes/opens the correct channels on the board, and when touch
is unusable, physical buttons (button service) still provide control in later phases.

### Phase 3 — Minimal PLC engine (the brain)
- `r_plc_engine.c`: program store in RAM with **1 sample program** using the exact existing UI label ("Office Mode"):
  a few steps (relay mask + duration). 10 ms scan:
  `STOP`: output = safe mask 0 · `RUN`: apply the current step mask via `R_RELAY_SVC_SetMask`
  (skip manually forced channels) → when step duration elapsed advance to next step → after last step go to STOP.
  `PAUSE`: freeze the step timer, hold outputs unchanged.
- Wire Start/Pause/Stop on PROGRAM_ACTIONS and the badge/current step on PROGRAM_DETAIL/HOME into the engine.
**Verification:** run the 3-step sample program with real lamps/relay loads, measure step-transition times with a clock;
press Stop midway → relays return to 0 immediately; Pause → the step freezes correctly.

### Phase 4 — Real inputs as step-transition conditions
- Extended step conditions: `COND_BUTTON` (events from `R_BTN_SVC_Process` — NEXT/OK/BACK/HOME),
  `COND_TIME_OR_INPUT` (timeout *or* button press both advance the step).
- **Mandatory gate:** opto IO inputs only activate once the 12 pins X1–X12 are confirmed against the schematic
  and the PIC pins are reconfigured in FSP (blocker noted in `DRIVER_DESIGN_RA6M5.md` section 7.1) — the engine already has the
  `COND_INPUT` branch ready; once real pins exist it can be used immediately, without rewriting logic.
**Verification:** the sample program advances steps with physical buttons; button noise (20 ms debounce in the driver) does not cause false transitions.

### Phase 5 — AI camera in PLC scenarios
- Periodic Husky queries into the snapshot (the integrator already calls `R_HUSKY_SVC_Update` every 200 ms): AI_DETAIL shows
  real results; AI_ACTIONS fully wired for Learn/Forget/SavePhoto/SaveModel/LoadModel (SEN0305 command codes fixed).
- Step condition `COND_AI_DETECTED`: the step only advances when Husky reports an object with the specified learned id
  (e.g. face detected → close bell/gate relay). Safety timeout: exceeding the step's maximum `duration` auto-advances
  and logs a soft fault in STATUS_DIAG (avoids hanging forever when the camera is lost).
**Verification:** present a learned object/photocard to the camera → relays close per scenario; unplug the camera cable → the PLC does not hang,
advances by timeout and reports it in Diag.

### Phase 6 — Communications & program storage
- **RS485:** use the existing `R_RS485_SVC_SendModbusFrame/Process`. Proposed Modbus register map (PLC as slave):
  `0–7` relay states (write = manual set with force), `100` run-state, `101` program-index, `102` step-index.
  Silence-based frame separation must account for baud rate (noted in the service, `DRIVER_DESIGN_RA6M5.md` 7.3).
- **WiFi:** provisioning using the existing services (`StartSoftApTcpServer`/`ConnectStation` +
  legacy WiFi app) — STATUS_NETWORK shows progress, no rewrite from scratch.
- **Program storage:** add a flash instance in the FSP Configurator (RA6M5 data flash 8 KB or a code flash sector),
  storage format: header (magic + version + CRC16) + program list; write **only when stopped** or when Save is pressed
  in SETTINGS (avoids flash writes while running). This phase needs a new driver (FSP flash) — kept separate, old drivers untouched.
- **RELAY_SCHEDULE:** RTC-time schedules (hour:minute + mask) stored with the program; at the scheduled time → the runtime applies the mask
  as a special step. Enable only after program save/load is stable.
**Verification:** power loss → reboot, program and schedules intact; send a Modbus relay-write frame from an external device
→ relays close and the UI updates accordingly.

### Phase 7 — Safety, diagnostics, finishing touches
- **Watchdog:** add a WDT instance in the FSP Configurator and connect `R_SYS_SVC_*` (the service currently references
  `g_wdt0_*` which does not exist in the configuration — cannot be called). The watchdog is only refreshed when the scan cycle completes
  on time; a hang → reset to the safe state (relays initialized OUTPUT_LOW in the pin config).
- **Fault log:** a RAM ring buffer records events (AI loss, step timeout, I2C/UART errors) → shown on STATUS_DIAG.
- **Force/interlock:** per-channel manual force (foundation laid in phase 2) is strictly respected by the runtime;
  RELAY_CONTROL clearly indicates which channels are PLC-driven (auto) / manually forced (force).
- **Finishing touches:** fix the bridge service (define `R_USB_SVC_SetPortMode`, drop the stub break-callback, remove the duplicate USB header)
  if 2 USB ports are needed; replace VID `0x045B` with a private VID; calibrate touch for the real rotation;
  trim LVGL fonts (keep only commonly used sizes after fixing EEZ) to reduce flash.
**Verification:** deliberately cause a hang (unplug the camera mid-run, block the loop) → watchdog resets, relays return to 0,
Diag records the event; run real loads stably with a long program.

## 7. Proposed Roadmap & Dependencies

| Phase | Content | Size | Blocked by |
|---|---|---|---|
| 0 | Driver foundation + LVGL boot (complete) | — | — |
| 1 | Live data binding onto the UI | Small | — |
| 2 | Navigation + relay toggling by touch | Small-Medium | — |
| 3 | PLC engine + RAM sample program | Medium | — |
| 4 | Step conditions from real buttons/IO | Small | 12-pin IOPIN schematic |
| 5 | Husky AI in scenarios | Medium | Camera wired to SCI7 |
| 6 | RS485 Modbus + WiFi + program storage | Large | Add flash instance (configurator) |
| 7 | Watchdog, faults, finishing touches | Medium | Add WDT instance; fix bridge service |

Recommended order: **1 → 2 → 3** done in one continuous stretch (see the PLC actually running on screen),
open 4–5 when the corresponding hardware is available, 6–7 when a complete product is needed.

## 8. Decisions Needed Before Starting Phase 1

1. **Which screen to boot into:** Main Menu (current `ui_init` default) or Home Overview (`SCREEN_ID_HOME`)?
2. **Phase 3 sample program:** use exactly "Office Mode" as in the existing UI label, or do you have a real step scenario you want to use?
3. **IOPIN:** send the Smart Relay v2 schematic to confirm the 12 input pins (gate for opening phase 4).
