# RA6M5 per-driver demos (one driver per build)

Mechanism: **a single macro** `APP_DEMO_SELECT` in
`spi_ek_ra6m5_ep\e2studio\src\applications\inc\r_app_config.h` selects exactly one driver demo.
`hal_entry()` calls `R_APP_Main()`; `R_APP_Main()` calls only the matching `R_DEMO_*_Run()`.
The other demos are still compiled but never called, and the linker discards unused parts
(`-ffunction-sections`/`--gc-sections`).

## How to select a demo

### Option 1: edit one line in `r_app_config.h`

```c
/* >>> EDIT THIS ONE LINE TO PICK THE DRIVER DEMO <<< */
#define APP_DEMO_SELECT      APP_DEMO_RELAY
```

Valid values:

| Macro | # | Demo | File | Driver / service |
|---|---|---|---|---|
| `APP_DEMO_BUTTON` | 1 | 7 push buttons | `r_demo_button.c` (reuses `r_app_btn.c`) | `R_BTN` / `R_BTN_SVC` |
| `APP_DEMO_RELAY` | 2 | 8 relays Y1..Y8 | `r_demo_relay.c` | `R_RELAY` / `R_RELAY_SVC` |
| `APP_DEMO_IOPIN` | 3 | 12 opto inputs | `r_demo_iopin.c` | `R_IOPIN` / `R_IOPIN_SVC` |
| `APP_DEMO_DISPLAY` | 4 | 3.5" ILI9488 480×320 LCD + GFX + touch | `r_demo_display.c` | `R_ILI9341` (ILI9488), `R_GFX`, `R_TOUCH` / `R_DISPLAY_SVC` |
| `APP_DEMO_RTC` | 5 | DS1307 I2C + NVRAM | `r_demo_rtc.c` | `R_RTC` / `R_RTC_SVC` |
| `APP_DEMO_RS485` | 6 | Half-duplex RS485 | `r_demo_rs485.c` | `R_RS485` / `R_RS485_SVC` |
| `APP_DEMO_CAMERA` | 7 | HuskyLens AI camera | `r_demo_camera.c` | `R_HUSKY` / `R_HUSKY_SVC` |
| `APP_DEMO_WIFI` | 8 | CJM410 SoftAP + TCP | `r_demo_wifi.c` | `R_CJM410` / `R_CJM410_SVC` |
| `APP_DEMO_USB` | 9 | USB CDC-ACM | `r_demo_usb.c` | `R_USB_CDC_*` (driver direct) |
| `APP_DEMO_UI` | 10 | LVGL 8.3 + EEZ UI (480×320, boots `HOME`) | `r_demo_ui.c` | `lvgl_port` + `R_DISPLAY_SVC` |
| `APP_DEMO_LCDTEST` | 11 | ILI9341 pin-mapping diagnostic (default selector) | `r_demo_lcdtest.c` | `R_ILI9341` / `R_DISPLAY_SVC` |
| `APP_DEMO_APP` | 12 | Full Smart AI Relay app: LVGL UI + runtime + services | `r_demo_app.c` | `R_APP_Runtime_*` + all services |

After editing the macro: build with the VS Code task **Build RA6M5 (make all)**, or in `Debug`:

```powershell
make all -j8
```

### Option 2: use the script (switch macro + build + optional flash)

```powershell
cd D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio
.\scripts\demo.ps1 list
.\scripts\demo.ps1 relay                 # switch macro, build Debug\spi_ek_ra6m5_ep.hex
.\scripts\demo.ps1 relay -Flash          # build + J-Link flash + reset
.\scripts\demo.ps1 display -Clean        # make clean, then rebuild
.\scripts\demo.ps1 usb -NoBuild          # switch macro only
```

(In PowerShell, if execution policy blocks it: `powershell -ExecutionPolicy Bypass -File .\scripts\demo.ps1 relay`.)

## Viewing logs

All demos print via **SEGGER RTT channel 0** (`APP_PRINT`). Open **J-Link RTT Viewer**, select device
`R7FA6M5BH`, SWD interface 4 MHz (or attach to a running target), channel 0. If no log appears,
check the `_SEGGER_RTT` control block in `Debug\spi_ek_ra6m5_ep.map` and the address configured in RTT Viewer.

## Expected behavior per demo

| Demo | Required hardware | Phenomenon / RTT log |
|---|---|---|
| `button` | RA6M5 board | Press/release S1..S7: logs `ON`, `OFF`, `CLICKED`; hold > 1 s `LONG_PRESSED`; long hold `REPEAT` |
| `relay` | Board + load/lamp at Y1..Y8 (optional) | Relays Y1..Y8 turn ON 400 ms / OFF 150 ms in sequence; ALL ON; ALL OFF; Y1 pulse 300 ms; log `active=0x..` |
| `iopin` | X1..X12 pin config in FSP (OPEN-001) | By default **stops with a warning** because FSP has no `X1_Pin..X12_Pin` yet; after assigning pins in FSP: logs `changed/rising/falling/active`, `pulse_count` every 1 s. Set `R_DEMO_IOPIN_FORCE_FALLBACK` = 1 to read fallback pins (bench only, conflicts with IIC1/OSPI0/LED1) |
| `display` | 3.5" ILI9488 480×320 module on SPI0 (P700..P702, CS P406, DC P703, RST P704) + XPT2046 | Screen shows title, 3 RGB boxes, circle/square shapes, `TOUCH ME` button over the full 480×320 frame. Touch: log `PRESSED x=.. y=..`, touching the button changes color + `Button hit #n`, release: `RELEASED`. Touch needs bench recalibration (OPEN-009, see `r_touch.h`) |
| `rtc` | DS1307 on IIC1 (P511 SDA, P512 SCL) + CR2032 battery | Logs `Init OK`, ISO-8601 time every second + `unix`, boot counter in NVRAM increments per reset. If the battery is dead/chip halted: writes the default time from `r_app_config.h` automatically |
| `rs485` | USB-RS485 adapter A-A, B-B, GND-GND (DE P311) | Every 3 s logs `TX ... PING RA6M5 RS485`; send a `PING` line (with or without CR/LF) from the PC → logs `RX len=...` + `TX ... PONG RA6M5 RS485` |
| `camera` | HuskyLens on SCI7 (TXD7 P613, RXD7 P614, 9600 8N1) | Logs `Probing...` then `HuskyLens ready`; present an object/face → logs `count`, each `BLOCK`/`ARROW`; without a camera it reports an error and retries every 5 s |
| `wifi` | CJM410 on SCI6 (TXD6 P506, RXD6 P505, 115200) | Waits for boot + probes `AT+VER=`, creates SoftAP `RA6M5-DEMO` / `1234567890`, TCP server `192.168.4.1:5000`, enters `ATO=`; logs heartbeat every 3 s and every received line; sending `PING` → `PONG` |
| `usb` | USB HS port (default PID `0x5311`; change the macro in `r_usb.h` if using FS) | Plug USB, open COM (115200 8N1) → receives banner; send `PING` → `PONG`; send other lines → `ECHO: ...`; logs line-coding changes and tx/rx statistics |
| `ui` | Same as `display` | LVGL + EEZ UI boots straight into the **`HOME`** screen (ui_init() fixed), then auto-advances screens every 4 s; the 320×240 EEZ layout is scaled to full 480×320 by `lvgl_port_flush()`; logs screen names; touch handled by LVGL (no widget actions wired yet in this demo) |

## Technical notes

- The old all-driver bring-up `hal_entry.c` is kept at
  `D:\workspace\spi_ek_ra6m5\backup\hal_entry_bringup_all.c.bak`.
- The 12 demo files live in `src\applications\src\r_demo_*.c` (10 per-driver demos + LCDTEST diagnostic + APP), declared in `src\applications\inc\r_demo.h`.
- If e2studio regenerates the makefiles: rerun `python scripts\patch_e2studio_mk.py`; the script patches
  include/warning settings for LVGL/EEZ and adds the `r_demo_*.c` files to `Debug\src\applications\src\subdir.mk` itself.
- Demo option macros live in `r_app_config.h`: `R_DEMO_IOPIN_FORCE_FALLBACK`,
  `R_DEMO_RTC_DEFAULT_*`, `R_DEMO_WIFI_AP_SSID`, `R_DEMO_WIFI_AP_PASSWORD`, `R_DEMO_WIFI_TCP_PORT`.
- **LCD panel (default 2.8" ILI9341 320×240 per schematic `Smart_Relay_Display_v1.pdf`):** `r_ili9341.h` supports 6 controllers, selected by the `R_LCD_PANEL_SELECT` preset in `r_app_config.h` (`ILI9341_28` default, `ST7789_24`, `ILI9488_35`, `ST7796_35`, `ILI9486_35`, `HX8357D_35`):
  `R_LCD_CTRL_ILI9488` (480×320, RGB666 3 bytes/pixel), `R_LCD_CTRL_ST7796` (480×320, RGB565 2 bytes/pixel),
  `R_LCD_CTRL_ILI9341` (320×240, RGB565, default), plus `R_LCD_CTRL_ST7789` (240×320 RGB565), `R_LCD_CTRL_ILI9486` and `R_LCD_CTRL_HX8357D` (480×320 RGB565, macro-selected only). Unknown 3.2" module? Run `APP_DEMO_LCDTEST`: its probe cycles all 6 controllers (RED=ILI9341, GREEN=ST7789, BLUE=ST7796, YELLOW=ILI9488, MAGENTA=ILI9486, CYAN=HX8357) — the solid color identifies the panel, then set the matching preset. With `R_LCD_AUTO_DETECT=1`: after reset the driver reads the ID over SPI
  (`0xD3` + `0x04`) and picks the controller itself; if the ID cannot be read it uses `R_LCD_CONTROLLER` (default
  `R_LCD_CTRL_ILI9341` for the Smart Relay Display V1 board). The `display`/`ui` demo RTT logs print `LCD ID4` and `Auto-detected controller`.
  3.5" touch uses the temporary scale in `r_touch.h` (`R_TOUCH_X_OUTPUT_SCALE`, `R_TOUCH_Y_OUTPUT_SCALE`); needs
  4-corner bench recalibration (OPEN-009).
- **480×320 UI:** EEZ Studio still designs at 320×240 (`screens.c` unchanged); `lvgl_port_flush()` scales drawn areas
  up to 480×320 (x ×1.5, y ×4/3) and streams to the ILI9488, touch is mapped back to 320×240. `ui_init()` now loads
  `loadScreen(SCREEN_ID_HOME)` to boot straight into HOME.
- `display`/`ui`/`usb`/`rs485` log only via RTT; if you want logs without J-Link,
  an extra USB CDC could be added, but these demos deliberately isolate exactly 1 driver to avoid bring-up noise.
