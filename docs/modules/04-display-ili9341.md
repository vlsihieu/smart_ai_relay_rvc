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
| Touch calibration | `X: ((240 − raw/273) − 13) × 1.16`, `Y: ((raw/204) − 15) × 1.16` | Legacy compiled fallback in `r_touch.h`; used when no valid runtime calibration is stored |
| Runtime touch calibration | 4-corner affine (`ax,bx,cx,ay,by,cy`, CRC-32) at Data Flash `0x08001800` | Reserved 64-byte block after app storage slots (`0x08000000..0x080017FF`); created via Settings > Display / Touch > Calibrate Touch. RAM latest transform, loaded at boot before LVGL starts |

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
uint8_t   R_TOUCH_ReadRawCoordinates(uint16_t p_raw[2]);       // 7-sample filtered raw pair, no transform
uint8_t   R_TOUCH_ReadCoordinates(uint16_t p_coordinates[2]);  // affine calibration if valid, else legacy
uint8_t   R_TOUCH_IsPressed(void);
bool      R_TOUCH_CalibrationApply(uint16_t const p_raw[4][2], uint16_t const p_target[4][2]);
bool      R_TOUCH_CalibrationSave(void);                       // erase + write + readback verify at 0x08001800
bool      R_TOUCH_CalibrationLoad(void);                       // boot restore, CRC/version/magic validated
bool      R_TOUCH_CalibrationClear(void);                      // erase stored block, fall back to legacy
void      R_TOUCH_CalibrationReset(void);
bool      R_TOUCH_CalibrationIsCustom(void);
```

Service layer (`R_DISPLAY_SVC_Init/SetRotation/Clear/DrawRect/DrawText/DrawImage/BlitRgb565/TouchProcess`) wraps the above
and is what the integrator calls at boot (rotation = horizontal, black fill). `BlitRgb565` streams an already
byte-swapped RGB565 block without per-pixel conversion; it is the fast path used by the LVGL flush callback.

## 6. Operation

1. **Init sequence:** open SPI → CS idle HIGH → hardware reset (200 ms LOW + 200 ms HIGH) → SWRESET + 1000 ms →
   power/gamma register writes → pixel format `0x3A = 0x55` (RGB565) → SLPOUT + 150 ms → DISPON → MADCTL for rotation.
2. **Command/data phase:** DC is driven before CS; since the BUG-002 fix, a whole command + parameter sequence
   and the RAMWR + pixel stream each run under **one CS assertion** (DC switched inside).
3. **Blocking transfers:** `R_SPI_Write` is asynchronous; the driver clears done/error flags, starts the transfer,
   then spins with a bounded, length-scaled timeout. On timeout it now **closes the SPI instance** so the
   peripheral, flags and the caller's (possibly stack) buffer all end up consistent (BUG-001).
4. **Touch readout:** check IRQ → CS LOW → per sample write command (`0x90` Y / `0xD0` X), shift in 16 clocks,
   re-check IRQ; trimmed mean of 7 samples, then affine calibration (if stored/loaded) or the legacy transform.
   `R_TOUCH_CalibrationApply()` solves a 4-corner affine map that handles axis swap/inversion and rejects collapsed
   samples; the test mode reuses `R_TOUCH_ReadCoordinates()` to draw a tracking dot. All loops are bounded.
5. **Boot restore:** `R_APP_Runtime_Init()` calls `R_TOUCH_CalibrationLoad()` after storage init and display service
   init, before `lvgl_port_init()`, so the first LVGL touch read already uses the stored transform.

## 7. Error handling

- Every public path deselects CS before returning an error.
- `SetAddress`/draw entry points validate coordinates against the **current rotation's** width/height.
- The driver never reads the panel ID, so a missing panel still “succeeds” silently — bring-up must use a scope
  (TEST-HW-001/002), not return codes.

## 8. Known issues / bench checks

- OPEN-010: backlight pin absent — confirm the module's BL jumper to VCC.
- OPEN-011: confirm panel is on the SPI0 pin group P700–P702.
- OPEN-009: touch calibration constants are for one mounting/rotation. Runtime 4-corner calibration is now
  available from Settings > Display / Touch (`Calibrate Touch`, targets at `(16,16),(303,16),(16,223),(303,223)`),
  can be cleared/reset, and persists to Data Flash `0x08001800` (magic `0x4C414354`, version 2, CRC-32). Boot falls
  back to the compiled legacy transform when the record is absent/invalid. Real-board 4-corner accuracy and
  save/reboot load still require TEST-HW-003 confirmation.
- TEST-HW-002: verify RGB vs BGR bit (`0x08` in MADCTL) with pure red/green fills.

## 9. Multi-panel support (2026-12-24)

The driver (`src/drivers/ili9341/r_ili9341.c`, family driver despite the name) supports six controllers:
ILI9341 (2.8" 320x240), ST7789 (2.4" 240x320 portrait-native), ILI9488 (3.5" 480x320 RGB666),
ST7796/ILI9486/HX8357D (3.5" 480x320 RGB565). Selection is build-time via `R_LCD_PANEL_SELECT` in
`r_app_config.h` (mapped 1:1 to `R_LCD_CTRL_*`); `R_LCD_AUTO_DETECT=1` additionally refines
ILI9341/ILI9488/ST7796 from ID reads, while ST7789/ILI9486/HX8357D are macro-selected only (their ID
registers are unreliable/shared). Compile-time `R_ILI9341_SCREEN_WIDTH/HEIGHT` follow the preset
(ST7789 uses the same 320x240 landscape logical frame via MADCTL rotation), so the display service and
LVGL port scale correctly per panel. To identify an unknown 3.2" module, flash `APP_DEMO_LCDTEST`: the
probe cycles all six controllers as solid colors (RED/GREEN/BLUE/YELLOW/MAGENTA/CYAN). The APP boot log
prints the detected controller, size and preset. New-controller init sequences are best-effort from public
references (TFT_eSPI-class) and need per-panel HW confirmation (TEST-HW-002 also covers RGB/BGR).

## 10. Design idea (for reviewers)

A windowed GRAM model: every draw sets CASET/RASET (the address window) then streams pixels with
RAMWR; MADCTL (0x36) selects rotation/flips/BGR, and the driver's logical WIDTH/HEIGHT swap with the
rotation enum (compile-time macros always describe the landscape frame). Pixel packing is per
controller (RGB565 2 B/px; ILI9488 RGB666 3 B/px expanded in the driver). SPI writes are blocking byte
streams through the FSP master (now with a DTC TX instance wired, §9) with CS guaranteed deselected
on error; an async variant exists but stays off. Above the driver, `R_DISPLAY_SVC` owns rotation
defaults, RGB565 blitting (with the big-endian wire-order trick for `LV_COLOR_16_SWAP=1`) and touch
debounce/calibration application, so LVGL never knows which controller is fitted.
