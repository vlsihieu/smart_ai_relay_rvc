# Module 04 — Display ILI9341 + GFX + Touch XPT2046

| Field | Value |
|---|---|
| Module ID | `MOD-DISP` |
| Source | `src/drivers/ili9341/r_ili9341.c/.h`, `r_gfx.c/.h`, `r_touch.c/.h`; service: `src/services/display/` |
| Hardware | 2.8" ILI9341 320x240 over SPI0 (board Smart Relay Display V1, default; auto-detect also supports 3.5" ILI9488/ST7796 480x320); XPT2046 resistive touch bit-banged on GPIO |
| FSP dependency | SPI master instance `g_spi_master` (SPI0) + IOPORT |
| Traceability | BUG-001…007, CFG-004; hardware checks TEST-HW-001/002/003, OPEN-009/010/011 |

## 1. Purpose and layering within the module

| Sub-module | Role |
|---|---|
| `r_ili9341` | Transport + panel: blocking SPI synchronised by callback, hardware/software reset, register init, MADCTL rotation, GRAM window, RGB565 burst/stream |
| `r_gfx` | 2D primitives on top of `r_ili9341`: pixel/line/rect/circle/text 5×5, RGB565 blocks, full-screen images |
| `r_touch` | XPT2046 readout by GPIO bit-banging (independent of SPI0), 7-sample trimmed mean, calibration transform |

The LVGL display/input port (module 10) sits **on top** of this module and reuses its streaming APIs.

## 2. FSP configuration (`g_spi_master`, from `ra_gen/hal_data.c`)

| Item | Value |
|---|---|
| Peripheral / channel | SPI0 (`channel = 0`), master |
| Bitrate | 5 MHz (`spbr = 0, brd v = 0`) |
| Mode | CPOL LOW, phase EDGE_ODD, MSB first, full-duplex, parity off, byte-swap off |
| Chip-select mode | 3-wire direct mode (`SPI_SSL_MODE_CLK_SYN`): hardware SSL is **not** driven — CS is a manual GPIO (FSP rejects 4-wire master on RA6M5) |
| Interrupts | RXI/TXI/TEI/ERI at IPL 2 |
| DMA/DTC | None (`p_transfer_tx/rx = NULL`) — transfers are interrupt-callback driven |
| Callback | `spi_master_callback`, defined in `r_ili9341.c` (registered in Configurator) |

## 3. Pin configuration

| Signal | Pin | Mode | Notes |
|---|---|---|---|
| SPI0 MISO | P700 (`MISOA_C`) | Peripheral SPI | Panel must be wired to this group — see OPEN-011 |
| SPI0 MOSI | P701 (`MOSIA_C`) | Peripheral SPI | |
| SPI0 clock | P702 (`RSPCKA_C`) | Peripheral SPI | |
| LCD CS | P406 (`SSLA3_C`) | GPIO output, idle HIGH | Manual chip-select |
| LCD DC | P703 (`DC_Pin`) | GPIO output, idle LOW | 0 = command, 1 = data |
| LCD RST | P704 (`RESET_Pin`) | GPIO output, idle HIGH | |
| LCD BL (backlight) | — | **not configured** | OPEN-010: relies on module jumper to VCC |
| Touch CLK | P111 | GPIO out | Bit-banged |
| Touch MOSI | P109 | GPIO out | |
| Touch MISO | P110 | GPIO **input** | Fixed by CFG-004 (was OUTPUT LOW → contention) |
| Touch CS | P112 | GPIO out | |
| Touch IRQ | P301 (`T_IRQ`) | GPIO input, no pull-up | PENIRQ; needs external pull-up if PENIRQ is open-drain (board check) |

> P410/P411/P412 are wired to **SPI1** (PMOD2) in the pin configuration and have **no SPI instance** —
> if the panel is plugged into PMOD2 nothing will ever reach it (OPEN-011).

## 4. Configuration parameters

| Macro | Value | Meaning |
|---|---|---|
| `R_ILI9341_SCREEN_WIDTH/HEIGHT` | 480 / 320 | Physical panel size (horizontal); 320/240 when `R_LCD_CONTROLLER=R_LCD_CTRL_ILI9341` |
| `R_ILI9341_BYTES_PER_PIXEL` | 3 (ILI9488) / 2 (ILI9341) | ILI9488 4-wire SPI needs 18-bit RGB666; RGB565 input is expanded per pixel |
| `R_ILI9341_BURST_MAX_SIZE` | 512 B | Max stack burst buffer (256 pixels/chunk) |
| `R_ILI9341_SPI_TIMEOUT_LOOPS` | 5 000 000 | Base spin-wait budget (now scaled by transfer length — BUG-001) |
| `R_TOUCH_SAMPLE_COUNT` | 7 | Samples per coordinate (trimmed mean: drop 2 low + 2 high) |
| Touch calibration | `X: ((240 − raw/273) − 13) × 1.16`, `Y: ((raw/204) − 15) × 1.16` | Factory constants in `r_touch.h`; valid for one rotation/mounting only (OPEN-009) |

## 5. Software interface (main entry points)

```c
/* r_ili9341 */
fsp_err_t R_ILI9341_SpiInit(void);            // idempotent since BUG-003
fsp_err_t R_ILI9341_Init(void);               // full panel register sequence
fsp_err_t R_ILI9341_Close(void);
fsp_err_t R_ILI9341_SetRotation(uint8_t rotation);
fsp_err_t R_ILI9341_SetAddress(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
fsp_err_t R_ILI9341_SetAddressKeepCs(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2); // CS stays asserted after RAMWR
fsp_err_t R_ILI9341_WriteRawStream(uint8_t const * p_raw_bytes, uint32_t byte_count);
fsp_err_t R_ILI9341_WritePixelStream(uint16_t const * p_pixels, uint32_t pixel_count);
fsp_err_t R_ILI9341_FillScreen(uint16_t color);
uint16_t  R_ILI9341_GetWidth(void);  uint16_t R_ILI9341_GetHeight(void);

/* r_touch */
uint16_t  R_TOUCH_ReadRaw(void);
void      R_TOUCH_WriteCmd(uint8_t command);
uint8_t   R_TOUCH_ReadCoordinates(uint16_t p_coordinates[2]);
uint8_t   R_TOUCH_IsPressed(void);
```

Service layer (`R_DISPLAY_SVC_Init/SetRotation/Clear/DrawRect/DrawText/DrawImage/TouchProcess`) wraps the above
and is what the integrator calls at boot (rotation = horizontal, black fill).

## 6. Operation

1. **Init sequence:** open SPI → CS idle HIGH → hardware reset (200 ms LOW + 200 ms HIGH) → SWRESET + 1000 ms →
   power/gamma register writes → pixel format `0x3A = 0x55` (RGB565) → SLPOUT + 150 ms → DISPON → MADCTL for rotation.
2. **Command/data phase:** DC is driven before CS; since the BUG-002 fix, a whole command + parameter sequence
   and the RAMWR + pixel stream each run under **one CS assertion** (DC switched inside).
3. **Blocking transfers:** `R_SPI_Write` is asynchronous; the driver clears done/error flags, starts the transfer,
   then spins with a bounded, length-scaled timeout. On timeout it now **closes the SPI instance** so the
   peripheral, flags and the caller's (possibly stack) buffer all end up consistent (BUG-001).
4. **Touch readout:** check IRQ → CS LOW → per sample write command (`0x90` Y / `0xD0` X), shift in 16 clocks,
   re-check IRQ; trimmed mean of 7 samples, then calibration transform. All loops are bounded.

## 7. Error handling

- Every public path deselects CS before returning an error.
- `SetAddress`/draw entry points validate coordinates against the **current rotation's** width/height.
- The driver never reads the panel ID, so a missing panel still “succeeds” silently — bring-up must use a scope
  (TEST-HW-001/002), not return codes.

## 8. Known issues / bench checks

- OPEN-010: backlight pin absent — confirm the module's BL jumper to VCC.
- OPEN-011: confirm panel is on the SPI0 pin group P700–P702.
- OPEN-009: touch calibration constants are for one mounting/rotation; recalibrate on the bench (4 corners).
- TEST-HW-002: verify RGB vs BGR bit (`0x08` in MADCTL) with pure red/green fills.
