# 02 — Relay output (8 channels)

Full doc: [`../../modules/02-relay.md`](../../modules/02-relay.md) · Index: [`../README.md`](../README.md)

## Short summary

Drives the 8 relay outputs through a single **state mask** with per-channel
minimum dwell time (50 ms anti-chatter) and a defined safe state (`0x00`, all
OFF). Every output change in the system (PLC engine, UI, Modbus/GENIE) must go
through this module so dwell/safe-state policy lives in one place.

- Source: `src/drivers/relay/r_relay.c/.h`; service `src/services/relay/`
- Module ID: `MOD-RELAY` · Traceability: TEST-HW-004

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None** — IOPORT only (`R_IOPORT_PinWrite`) |
| Generated config | Pins tab → `ra_gen/pin_data.c` / `bsp_pin_cfg.h` |
| Interrupts / DTC | None |

| Channel | Symbol | MCU pin | Reset state |
|---|---|---|---|
| Y1 | `Y1_Pin` | P203 | GPIO output, initial LOW (relay OFF) |
| Y2 | `Y2_Pin` | P202 | GPIO output, initial LOW |
| Y3 | `Y3_Pin` | P313 | GPIO output, initial LOW |
| Y4 | `Y4_Pin` | P314 | GPIO output, initial LOW |
| Y5 | `Y5_Pin` | P908 | GPIO output, initial LOW |
| Y6 | `Y6_Pin` | P907 | GPIO output, initial LOW |
| Y7 | `Y7_Pin` | P906 | GPIO output, initial LOW |
| Y8 | `Y8_Pin` | P905 | GPIO output, initial LOW |

## Notes

- Hardware: 8 channels via ULN2803-type driver, **active-HIGH**
  (logic energize = pin HIGH). No relay pin collides with display DC/RST
  (P703/P704) — verified against `pin_data.c`.
- Relays are OFF from reset until software energizes them (no power-on glitch).
  Verify the active-HIGH assumption against the board schematic before
  connecting real loads (TEST-HW-004).
- Max pulse (`PulseChannel`) 3,600,000 ms; `AllOff`/`Close` skip dwell so the
  safe state is reached immediately.
