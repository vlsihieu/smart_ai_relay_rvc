# 04 — Display ILI9341 + GFX + Touch XPT2046

Full doc: [`../../modules/04-display-ili9341.md`](../../modules/04-display-ili9341.md) · Index: [`../README.md`](../README.md)

## Short summary

Panel transport + 2D primitives + touch, in three sub-modules: `r_ili9341`
(blocking SPI, hardware/software reset, register init, MADCTL rotation, GRAM
window, RGB565/RGB666 burst streaming), `r_gfx` (pixel/line/rect/circle/text),
`r_touch` (XPT2046 by GPIO bit-banging, 7-sample trimmed mean, affine
calibration persisted to Data Flash `0x08001800`). Default panel: 2.8"
ILI9341 320×240; auto-detect also supports 3.5" ILI9488/ST7796 480×320 (and
macro-selected ST7789/ILI9486/HX8357D).

- Source: `src/drivers/ili9341/r_ili9341.c/.h`, `r_gfx.c/.h`, `r_touch.c/.h`; service `src/services/display/`
- Module ID: `MOD-DISP` · Traceability: BUG-001…007, CFG-004; OPEN-009/010/011

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | SPI master **`g_spi_master`** — peripheral SPI0, `channel = 0`, master (+ IOPORT for CS/DC/RST/touch) |
| Bitrate | **20 MHz** (`spbr = 1`, `brdv = 0` — generated comment: "Actual calculated bitrate: 20000000") |
| Mode | CPOL LOW, phase EDGE_ODD, MSB first, full-duplex, parity off, byte-swap off |
| Chip-select mode | 3-wire direct (`SPI_SSL_MODE_CLK_SYN`) — hardware SSL **not** driven; CS is a manual GPIO (FSP rejects 4-wire master on RA6M5) |
| Interrupts | RXI/TXI/TEI/ERI @ IPL 2 |
| DTC | **TX/RX wired** — `p_transfer_tx = g_spi_master_P_TRANSFER_TX`, `p_transfer_rx = g_spi_master_P_TRANSFER_RX` (DTC, API `g_transfer_on_dtc`) in the generated `g_spi_master_cfg` |
| Callback | `spi_master_callback` (defined in `r_ili9341.c`, registered in Configurator) |

| Signal | Pin | Mode | Notes |
|---|---|---|---|
| SPI0 MISO | P700 (`MISOA_C`) | Peripheral SPI | Panel must be on this group — OPEN-011 |
| SPI0 MOSI | P701 (`MOSIA_C`) | Peripheral SPI | |
| SPI0 clock | P702 (`RSPCKA_C`) | Peripheral SPI | |
| LCD CS | P406 (`SSLA3_C`) | GPIO output, idle HIGH | Manual chip-select |
| LCD DC | P703 (`DC_Pin`) | GPIO output, idle LOW | 0 = command, 1 = data |
| LCD RST | P704 (`RESET_Pin`) | GPIO output, idle HIGH | |
| LCD BL | — | **not configured** | OPEN-010: module jumper to VCC |
| Touch CLK / MOSI / CS | P111 / P109 / P112 | GPIO output | Bit-banged (independent of SPI0) |
| Touch MISO | P110 | GPIO **input** | Fixed by CFG-004 (was OUTPUT LOW → contention) |
| Touch IRQ | P301 (`T_IRQ`) | GPIO input, no pull-up | PENIRQ; needs external pull-up if open-drain |

> P410/P411/P412 are wired to **SPI1** (PMOD2) and have **no SPI instance** —
> a panel plugged into PMOD2 will never receive data (OPEN-011).
