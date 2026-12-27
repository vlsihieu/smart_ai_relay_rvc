# 10 — UI: LVGL 8.3 + EEZ Studio screens + hardware port

Full doc: [`../../modules/10-ui-lvgl-eez.md`](../../modules/10-ui-lvgl-eez.md) ·
Operator reference: [`../../ui/README.md`](../../ui/README.md) · Index: [`../README.md`](../README.md)

## Short summary

Renders the EEZ Studio-designed operator interface (15 screens, 425 widget
objects) with LVGL 8.3.11 on the ILI9341 panel, using the project's existing
display/touch drivers (module 04). This module is the **presentation layer
only** — it knows nothing about PLC logic; data binding and commands arrive
through `plc_ui_adapter` / `r_ui_adapter.c`. Hardware keys (module 01) and
touch funnel into the same `ui_do_move/select/back` actions.

- Source: `src/ui/core/inc/**`, `src/ui/core/src/**` (EEZ export + `lvgl_port.*`); library `src/third_party/lvgl/`
- Module ID: `MOD-UI` · Traceability: UI-001…005; TEST-HW-001/002/003

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None of its own** — LVGL flush/input run on module 04: SPI0 `g_spi_master` (20 MHz, DTC TX/RX) + GPIO bit-bang touch |
| Panels | 2.8" ILI9341 320×240 (board default, native zero-copy flush); auto-detected 480×320 panels are scaled in the flush callback (x ×1.5, y ×4/3) |
| Interrupts / DTC | Inherited from module 04 (SPI RXI/TXI/TEI/ERI @ IPL 2, DTC TX/RX; see [`../04-display-ili9341/README.md`](../04-display-ili9341/README.md)) |

LVGL configuration (`src/third_party/lvgl/lv_conf.h` — note the template's
`#if 0` guard must be flipped to `#if 1` or all settings are silently ignored):

| Setting | Value | Reason |
|---|---|---|
| `LV_COLOR_DEPTH` | 16 | Panel is RGB565 |
| `LV_COLOR_16_SWAP` | 1 | Framebuffer bytes become big-endian RGB565, streamed unchanged |
| `LV_MEM_CUSTOM` / `LV_MEM_SIZE` | 0 / **192 KB** | 425 widgets + styles (template default 48 KB is far too small) |
| `LV_TICK_CUSTOM` | 0 | Integrator calls `lv_tick_inc(elapsed_ms)` from the 5 ms loop |
| `LV_DPI_DEF` | 130 | EEZ designs at LVGL default DPI |
| `LV_FONT_MONTSERRAT_8…48` | all enabled | EEZ uses 10/12/14 heavily, plus single uses of every even size |

## Notes

- Boot labelling: `lvgl_port_init()` + one handler run immediately after
  display init in `hal_entry`, before the slow Husky/WiFi inits (UI-004), so
  the home screen appears within ~1–2 s of reset.
- The display driver is registered **before** `ui_init()`, because EEZ
  `create_screens()` calls `lv_disp_get_default()`.
- Generated `screens.c` must never be hand-edited (any change is lost on
  re-export); everything interactive is owned by `r_ui_adapter.c`.
- Build integration lives in `Debug/lvgl_eez.mk` (192 LVGL sources); if e²
  studio regenerates the makefile, re-add `-include lvgl_eez.mk`.
- Size after integration: text 307,676 B / data 4,998 B / bss 227,934 B —
  ample headroom in the 2 MB Flash / 512 KB RAM of this MCU.
