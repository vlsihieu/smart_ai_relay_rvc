# Module 01 — Button (7 push buttons, polling)

| Field | Value |
|---|---|
| Module ID | `MOD-BTN` |
| Source | `src/drivers/button/r_btn.c`, `r_btn.h`; service: `src/services/button/` |
| Hardware | 7 momentary buttons, active-LOW with pull-up |
| FSP dependency | IOPORT only (no IRQ, no peripheral instance) |
| Traceability | CFG-005 (pull-ups), TEST-HW-005 |

## 1. Purpose

Reads the 7 board buttons (UP/DOWN/LEFT/RIGHT/OK/BACK/FRONT-HOME) by **software polling** (no external interrupts),
debounces them in software, and emits latched events (`PRESSED / RELEASED / CLICKED / LONG_PRESSED / REPEAT`)
in a bitmask that the application consumes once per cycle.

## 2. Pin configuration (FSP Pins → `ra_gen/pin_data.c`)

| Logical | Symbol (`bsp_pin_cfg.h`) | MCU pin | Mode |
|---|---|---|---|
| S1 UP | `S1_btn_Pin` | P113 | GPIO input + pull-up enable |
| S2 DOWN | `S2_btn_Pin` | P114 | GPIO input + pull-up enable |
| S3 LEFT | `S3_btn_Pin` | P115 | GPIO input + pull-up enable |
| S4 RIGHT | `S4_btn_Pin` | P609 | GPIO input + pull-up enable |
| S5 OK | `S5_btn_Pin` | P610 | GPIO input + pull-up enable |
| S6 BACK | `S6_btn_Pin` | P611 | GPIO input + pull-up enable |
| S7 FRONT/HOME | `S7_btn_Pin` | P800 | GPIO input + pull-up enable |

## 3. Configuration parameters

Defined in the driver header (`R_BTN_COUNT = 7`, pin macros `R_BTN_*_PIN`) and the service config
(`src/services/button/inc/r_btn_service_cfg.h`):

| Parameter | Value | Meaning |
|---|---|---|
| `R_BTN_SVC_POLL_MS` | 10 ms | Nominal service poll period given to `Process(elapsed)` |
| Debounce time | 20 ms | Stable-level time before an edge is accepted |
| Long-press threshold | 1000 ms | `LONG_PRESSED` event |
| Repeat delay / period | 200 ms / 70 ms | `REPEAT` events while held |
| Active level | LOW | Button shorts the pin to GND when pressed (requires pull-up — CFG-005) |

## 4. Software interface

Service layer (used by the integrator/application):

```c
fsp_err_t R_BTN_SVC_Init(void);
fsp_err_t R_BTN_SVC_Process(uint32_t elapsed_ms, r_btn_svc_output_t * p_output); // p_output != NULL, elapsed > 0
fsp_err_t R_BTN_SVC_IsPressed(r_btn_id_t button_id, bool * p_pressed);
fsp_err_t R_BTN_SVC_Close(void);
```

Driver layer (`R_BTN_Open/Close/Process`) is called only by the service. `Open` performs a trial read of all
7 pins so a misconfigured pin fails at init, not silently later.

## 5. Operation

1. `hal_entry` calls `R_BTN_SVC_Init()` once (after `R_IOPORT_Open` in WarmStart POST_C).
2. Each 5 ms main-loop tick the integrator calls `R_BTN_SVC_Process(5, &output)`.
3. The driver saturating-adds `elapsed_ms` into per-button timers, applies the 20 ms debounce,
   and latches edges into the output bitmask (`pressed/released/clicked/long_pressed/repeated` + semantic actions).

## 6. Error handling & known issues

- No IRQ vectors are allocated for buttons (polling only) — pins configured with `IRQ_ENABLE` elsewhere
  (P004/P005/P400/P706) do not generate interrupts for this module.
- **CFG-005 (Fixed):** pins previously had no pull-up despite the active-LOW design; pull-ups now enabled
  in `configuration.xml` + `pin_data.c`. If the board already has external pull-ups the internal ones are harmless.
- Field check pending: **TEST-HW-005** (each button, incl. long-press, on real hardware).

## 7. Design idea (for reviewers)

Polling + per-key debounce state machines, no interrupts: each key tracks a stable level and
saturating timers (debounce 20 ms, long-press 1 s, repeat after 200 ms every 70 ms). Edges latch
into a bitmask (`pressed/released/clicked/long_pressed/repeated`) that the service maps to semantic
UI actions (UP/DOWN/LEFT/RIGHT/SELECT/BACK/FRONT) — held arrows auto-repeat so the LVGL cursor
scrolls without extra code. Polling fits the deterministic 5 ms loop: no IRQ storms to arbitrate,
and a missed edge is impossible because levels are sampled every cycle. Flow:
pins → driver sample/debounce → service action mask → runtime `btn_pending` → adapter `ProcessInput()`.

## 8. Build integration

Compiled by the standard e² studio makefile (`Debug/src/drivers/button/subdir.mk`); no special fragment needed.
