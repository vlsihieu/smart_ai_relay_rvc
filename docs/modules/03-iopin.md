# Module 03 — IO-Pin input (12 opto-isolated inputs) — NOT YET COMMISSIONED

| Field | Value |
|---|---|
| Module ID | `MOD-IOPIN` |
| Source | `src/drivers/iopin/r_iopin.c`, `r_iopin.h`; service: `src/services/iopin/` |
| Hardware | 12 opto-isolated digital inputs (PC847-type front end per project comments) |
| FSP dependency | IOPORT only (polling) |
| Traceability | **OPEN-001 (Blocked)** — pins not yet configured in FSP; integrator does not call this module |

## 1. Purpose

Reads 12 isolated digital inputs with the same polling/debounce pattern as the button module,
latches `RISING`/`FALLING` edges, and maintains a per-channel pulse counter.
Intended as PLC digital inputs (`COND_INPUT` steps in `PLC_DESIGN.md`, TASK-P4-002).

## 2. Pin configuration — CURRENT STATE: INVALID FALLBACKS

`r_iopin.h` resolves each channel as `#ifdef X*_Pin … #else <schematic constant>`. The symbols `X1_Pin…X12_Pin`
**do not exist** in the FSP pin configuration, so the fallback constants are used — and they collide with
peripherals already in use:

| Channel | Fallback pin (header) | Actual function in current `pin_data.c` | Problem |
|---|---|---|---|
| X1 | P513 | *no entry* | Floating/unconfigured |
| X2 | P512 | IIC1 SCL (RTC bus) | **Bus conflict** |
| X3 | P511 | IIC1 SDA (RTC bus) | **Bus conflict** |
| X4 | P805 | *no entry* | Floating/unconfigured |
| X5 | P003 | Analog input AN003 | Input buffer off → reads ~always active |
| X6 | P004 | EK SW2 (INPUT + IRQ_ENABLE, no vector) | Wrong device |
| X7 | P005 | EK SW1 (INPUT + IRQ_ENABLE, no vector) | Wrong device |
| X8 | P006 | EK LED1 **OUTPUT LOW** | Always reads “active” |
| X9–X12 | P102–P105 | OSPI0 peripheral (HS drive) | Reads memory-bus levels |

Because FSP `R_IOPORT_PinRead` does not validate direction/function, `R_IOPIN_Open` succeeds while reading garbage.
**Do not connect field signals to this module in the current configuration.**

## 3. Commissioning procedure (required to unblock)

1. Take the 12 real input pins from the Smart Relay v2 schematic.
2. In the FSP Configurator Pins tab: assign each pin as GPIO input (add pull-up enable if the board has no
   external pull-up for the PC847 outputs) and give each a symbolic name `X1_Pin…X12_Pin`.
3. Resolve conflicts: X2/X3 must move off IIC1 if the RTC stays on P511/P512; X9–X12 must move off OSPI0
   if the QSPI/OSPI bus is used.
4. Regenerate; verify `ra_gen/pin_data.c` and `bsp_pin_cfg.h` gained the 12 entries/symbols.
5. Remove/retire the fallback constants in `r_iopin.h` (prefer `#error` if a symbol is missing).
6. Enable `R_IOPIN_SVC_Init()` in `hal_entry` (currently intentionally skipped), then run TEST-HW checks per channel.

## 4. Configuration parameters (service layer)

From `src/services/iopin/inc/r_iopin_service_cfg.h` (values to re-confirm at commissioning):

| Parameter | Current value | Meaning |
|---|---|---|
| Debounce time | 20 ms | Stable-level time for edge acceptance |
| `invert_mask` (service) | `0x000` | Per-channel polarity inversion applied above the driver |

Known subtlety: the driver's `pulse_count` increments on the **physical** rising edge; the service inverts
edge classification with `invert_mask` but passes the pulse count through unchanged — document/pin down the
intended semantics when commissioning (see `OPEN-001` notes in `TRACEABILITY.md`).

## 5. Software interface (service layer)

```c
fsp_err_t R_IOPIN_SVC_Init(void);
fsp_err_t R_IOPIN_SVC_Process(uint32_t elapsed_ms, r_iopin_svc_output_t * p_output);
uint32_t  R_IOPIN_SVC_GetPulseCount(r_iopin_id_t channel_id);
fsp_err_t R_IOPIN_SVC_Close(void);
```

## 6. Operation (once commissioned)

1. Skeletal `Open` trial-reads all 12 channels.
2. `Process(elapsed)` debounces each channel with saturating timers, latches rising/falling edges
   for the application to consume, and increments pulse counters.
3. The PLC engine `[Phase 4]` reads the debounced input mask each scan cycle.

## 7. Design idea (for reviewers)

The service turns raw GPIO levels into three masks per cycle — `active` (debounced level),
`rising`, `falling` (edges latched since the previous cycle). Edge latching in the service is the
key idea: the PLC rule engine (module 11) runs once per loop and would otherwise miss sub-cycle
edges. Consumers read the snapshot masks (`input_mask/input_rising/input_falling`); rules for
counters/edges key off the latched masks, level rules off `active`.

## 8. Traceability

- OPEN-001 — pin configuration blocked on schematic (this module's only blocker).
- TASK-P4-002 — PLC `COND_INPUT` steps depend on this module being commissioned.
- No BUG items were found in the driver logic itself during review; all risk is in the pin configuration above.
