# Module 02 — Relay output (8 channels)

| Field | Value |
|---|---|
| Module ID | `MOD-RELAY` |
| Source | `src/drivers/relay/r_relay.c`, `r_relay.h`; service: `src/services/relay/` |
| Hardware | 8 relay channels via ULN2803-type driver, **active-HIGH** (logic energize = pin HIGH) |
| FSP dependency | IOPORT only |
| Traceability | TEST-HW-004 (bench switching/dwell) |

## 1. Purpose

Drives the 8 relay outputs through a single **state mask** with per-channel minimum dwell time
(anti-chatter for electromechanical relays) and a defined safe state. All output changes in the system
(PLC engine, UI, Modbus) must go through this module so dwell/safe-state policy lives in exactly one place.

## 2. Pin configuration

| Channel | Symbol | MCU pin | Reset state |
|---|---|---|---|
| Y1 | `Y1_Pin` | P203 | OUTPUT LOW (relay OFF) |
| Y2 | `Y2_Pin` | P202 | OUTPUT LOW |
| Y3 | `Y3_Pin` | P313 | OUTPUT LOW |
| Y4 | `Y4_Pin` | P314 | OUTPUT LOW |
| Y5 | `Y5_Pin` | P908 | OUTPUT LOW |
| Y6 | `Y6_Pin` | P907 | OUTPUT LOW |
| Y7 | `Y7_Pin` | P906 | OUTPUT LOW |
| Y8 | `Y8_Pin` | P905 | OUTPUT LOW |

No relay pin collides with display DC/RST (P703/P704) or board LEDs — verified against `pin_data.c`.

## 3. Configuration parameters

Driver header (`R_RELAY_COUNT = 8`, `R_RELAY_Y1_PIN…Y8_PIN`, `R_RELAY_ALL_MASK`) and service config
(`src/services/relay/inc/r_relay_service_cfg.h`):

| Parameter | Value | Meaning |
|---|---|---|
| Active level | HIGH | `energize = true` → pin HIGH (through ULN2803 to coil) |
| Initial mask | `0x00` | All relays OFF after `Open` |
| Safe mask | `0x00` | Target state on open rollback / AllOff / Close |
| Min. switch interval (dwell) | 50 ms | Minimum time between two changes of the same channel |
| Max pulse (`PulseChannel`) | 3 600 000 ms | Upper bound accepted for timed pulses |

## 4. Software interface

Service layer (verified prototypes in `r_relay_service.h`):

```c
fsp_err_t R_RELAY_SVC_Init(void);
fsp_err_t R_RELAY_SVC_Close(void);
bool      R_RELAY_SVC_IsReady(void);
fsp_err_t R_RELAY_SVC_Process(uint32_t elapsed_ms, r_relay_svc_status_t * p_status);
fsp_err_t R_RELAY_SVC_SetChannel(r_relay_id_t channel_id, bool energize);
fsp_err_t R_RELAY_SVC_ToggleChannel(r_relay_id_t channel_id);
fsp_err_t R_RELAY_SVC_PulseChannel(r_relay_id_t channel_id, uint32_t duration_ms);
fsp_err_t R_RELAY_SVC_SetMask(uint32_t state_mask, uint32_t update_mask);
fsp_err_t R_RELAY_SVC_AllOn(void);
fsp_err_t R_RELAY_SVC_AllOff(void);
fsp_err_t R_RELAY_SVC_IsEnergized(r_relay_id_t channel_id, bool * p_energized);
fsp_err_t R_RELAY_SVC_GetMask(uint32_t * p_active_mask);
```

## 5. Operation

1. `R_RELAY_Open` writes the initial mask channel by channel; any failure rolls back to the safe mask.
2. `Process(elapsed_ms)` advances dwell timers with saturating adds (no overflow) and applies pending changes
   whose dwell has expired.
3. `AllOff`/`Close` deliberately **skip dwell** so the safe state is reached immediately.
4. The first change after `Open` is allowed immediately (dwell timers are pre-initialised), avoiding a spurious boot delay.

## 6. Error handling

- `PinWrite` failures abort the multi-channel write and return the FSP error; rollback target is always the safe mask.
- Invalid channel ids / NULL outputs are rejected (`FSP_ERR_INVALID_ARGUMENT`).

## 7. Safety notes for the operator

- Relays are OFF from reset until software energises them — there is no power-on glitch.
- **Verify the active-HIGH assumption against the board schematic before connecting real loads (TEST-HW-004).**
- The PLC engine `[Phase 3+]` must use `SetMask` (not per_pin writes) so force/manual channels are honoured in one place.

## 8. Design idea (for reviewers)

Two writers, one mask: the **service** owns the physical outputs (bitmask writes with an
anti-chatter dwell, per-channel pulse timers that auto-release inside `Process()`); the
**application engine** (module 11) is the only caller that decides the mask. The engine writes only
on change with a `changed_channels` diff mask, so pulse timers on other channels are never disturbed.
Safe state is just a mask (`relay_safe_mask`) applied by the same path on fault/reset — there is no
separate "safe mode hardware" path in firmware; safety is an arbitration input, not a driver feature.

## 9. Build integration

Standard e² studio makefile entry (`Debug/src/drivers/relay/subdir.mk`).
