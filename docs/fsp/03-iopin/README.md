# 03 — IO-Pin input (12 opto-isolated inputs) — NOT YET COMMISSIONED

Full doc: [`../../modules/03-iopin.md`](../../modules/03-iopin.md) · Index: [`../README.md`](../README.md)

## Short summary

Intended to read 12 isolated digital inputs (PC847-type front end) with the
same polling/debounce pattern as the button module, latching `RISING`/`FALLING`
edges and per-channel pulse counters for the PLC engine. **The integrator does
not call this module yet** — the pins are not configured in FSP (**OPEN-001**).

- Source: `src/drivers/iopin/r_iopin.c/.h`; service `src/services/iopin/`
- Module ID: `MOD-IOPIN` · Traceability: OPEN-001 (blocked), TASK-P4-002

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None** — IOPORT only (polling), *once commissioned* |
| Symbols `X1_Pin…X12_Pin` | **Do not exist** in the FSP pin configuration |
| Interrupts / DTC | None |

Current (invalid) fallback state in `r_iopin.h` — do not connect field signals:

| Channel | Fallback pin (header) | Actual function in current `pin_data.c` | Problem |
|---|---|---|---|
| X1 | P513 | *no entry* | Floating/unconfigured |
| X2 | P512 | IIC1 SCL (RTC bus, module 05) | **Bus conflict** |
| X3 | P511 | IIC1 SDA (RTC bus, module 05) | **Bus conflict** |
| X4 | P805 | *no entry* | Floating/unconfigured |
| X5 | P003 | Analog input AN003 | Input buffer off → reads ~always active |
| X6 | P004 | EK SW2 (INPUT + IRQ_ENABLE, no vector) | Wrong device |
| X7 | P005 | EK SW1 (INPUT + IRQ_ENABLE, no vector) | Wrong device |
| X8 | P006 | EK LED1 **OUTPUT LOW** | Always reads "active" |
| X9–X12 | P102–P105 | OSPI0 peripheral (HS drive) | Reads memory-bus levels |

FSP `R_IOPORT_PinRead` does not validate direction/function, so `R_IOPIN_Open`
succeeds while reading garbage.

## To commission (unblocks OPEN-001)

1. Take the 12 real input pins from the Smart Relay v2 schematic.
2. FSP Configurator Pins tab: each pin as GPIO input (pull-up enable if the
   board has no external pull-up), symbolic names `X1_Pin…X12_Pin`.
3. Resolve conflicts: X2/X3 off IIC1 if the RTC stays on P511/P512; X9–X12 off
   OSPI0 if the QSPI/OSPI bus is used.
4. Regenerate; verify `ra_gen/pin_data.c` / `bsp_pin_cfg.h` gained the entries.
5. Retire the fallback constants in `r_iopin.h` (prefer `#error` on missing symbol).
6. Enable `R_IOPIN_SVC_Init()` in `hal_entry`, then bench-test per channel.

Service params to re-confirm at commissioning (`r_iopin_service_cfg.h`):
debounce 20 ms, `invert_mask = 0x000`.
