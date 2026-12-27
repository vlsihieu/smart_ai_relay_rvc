# 01 — Button (7 push buttons, polling)

Full doc: [`../../modules/01-button.md`](../../modules/01-button.md) · Index: [`../README.md`](../README.md)

## Short summary

Reads the 7 board buttons (UP/DOWN/LEFT/RIGHT/OK/BACK/FRONT-HOME) by **software
polling** in the 5 ms main loop (no external interrupts), debounces in software
(20 ms), and emits latched events
(`PRESSED / RELEASED / CLICKED / LONG_PRESSED / REPEAT`) as a bitmask/actions.

- Source: `src/drivers/button/r_btn.c/.h`; service `src/services/button/`
- Module ID: `MOD-BTN` · Traceability: CFG-005, TEST-HW-005

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None** — IOPORT only (`R_IOPORT_PinRead`), no peripheral, no IRQ |
| Generated config | Pins tab → `ra_gen/pin_data.c` / `bsp_pin_cfg.h` (`g_bsp_pin_cfg`) |
| Interrupts | None allocated (polling only) |
| DTC | None |

| Logical | Symbol (`bsp_pin_cfg.h`) | MCU pin | Mode |
|---|---|---|---|
| S1 UP | `S1_btn_Pin` | P113 | GPIO input + pull-up enable |
| S2 DOWN | `S2_btn_Pin` | P114 | GPIO input + pull-up enable |
| S3 LEFT | `S3_btn_Pin` | P115 | GPIO input + pull-up enable |
| S4 RIGHT | `S4_btn_Pin` | P609 | GPIO input + pull-up enable |
| S5 OK | `S5_btn_Pin` | P610 | GPIO input + pull-up enable |
| S6 BACK | `S6_btn_Pin` | P611 | GPIO input + pull-up enable |
| S7 FRONT/HOME | `S7_btn_Pin` | P800 | GPIO input + pull-up enable |

## Notes

- Buttons are active-LOW (short pin to GND when pressed) — internal pull-ups are
  required and were fixed by CFG-005; they are harmless if the board also has
  external pull-ups.
- Key parameters (`r_btn_service_cfg.h`): poll 10 ms nominal (called with 5 ms
  elapsed from the loop), debounce 20 ms, long-press 1000 ms, repeat after
  200 ms every 70 ms.
- Pins configured with `IRQ_ENABLE` elsewhere (P004/P005/P400/P706) do **not**
  generate interrupts for this module.
