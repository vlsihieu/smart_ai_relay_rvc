# FSP MCU configuration per driver — Smart Relay PLC (RA6M5)

Short per-driver notes focused on the **FSP / MCU side**: which FSP instance each
driver uses, its peripheral/channel, pins, interrupts, DTC and callback — plus a
one-paragraph summary of what the driver does. The full design/operation docs stay
in [`../modules/`](../modules/README.md); each page here links back to its module doc.

> Verified 2026-12-26 against the **generated code currently in the tree**
> (`e2studio/ra_gen/hal_data.c`, `pin_data.c`, `bsp_clock_cfg.h`). Where the older
> `e2studio/ra_cfg.txt` export disagrees with `ra_gen`, `ra_gen` wins — `ra_cfg.txt`
> is an outdated snapshot (it still shows the HOCO/×20 clock and un-muxed WiFi pins).

## Common MCU / FSP settings (all drivers)

Source of truth in the tree: `e2studio/configuration.xml` (FSP Configurator),
generated code in `e2studio/ra_gen/` (`hal_data.c`, `pin_data.c`, `bsp_clock_cfg.h`,
`bsp_pin_cfg.h` → `g_bsp_pin_cfg`).

| Item | Value |
|---|---|
| MCU part number | `R7FA6M5BH3CFC` (RA6M5 series 6) |
| Package | LQFP, 176 pins, single core (Cortex-M33) |
| Code Flash | 2,097,152 B (2 MB) |
| RAM | 524,288 B (512 KB) |
| Data Flash | 8,192 B (8 KB) @ `0x08000000` (module 12) |
| Board in FSP | "Custom User Board (Any Device)" |
| FSP version | 6.5.0 (`ra/fsp/inc/fsp_version.h`: `FSP_VERSION_STRING "6.5.0"`) |
| VCC (FSP setting) | 3300 mV |
| XTAL | 20 MHz, populated (crystal/resonator) |
| HOCO | 20 MHz (auto-trimmed; FLL function disabled) |
| PLL1 | XTAL ÷2 ×16.0 = 160 MHz (`BSP_CFG_PLL_MUL = BSP_CLOCKS_PLL_MUL(16,0)`) |
| PLL2 | XTAL ÷2 ×24.0 = 240 MHz |
| Clock source (system) | **PLL** (`BSP_CFG_CLOCK_SOURCE = BSP_CLOCKS_SOURCE_CLOCK_PLL`, ICLK ÷1 → 160 MHz) |
| USBCLK | PLL2 ÷5 = 48 MHz (for USBFS/USBHS, module 09) |
| Clock dividers | ICLK ÷1 (160 MHz), PCLKA ÷2 (80 MHz), PCLKB ÷16 (10 MHz), PCLKC ÷32 (5 MHz), PCLKD ÷8 (20 MHz), BCLK ÷16, FCLK ÷32 (5 MHz) |
| Main osc. wait | 8163 cycles; subclock populated, 1000 ms stabilization |
| WDT (OFS0) | Register-start, 16384 cycles ÷128, reset on timeout (`g_wdt0_cfg`: `WDT_TIMEOUT_16384`, `WDT_CLOCK_DIVISION_128`, callback `NULL`) |
| IWDT (OFS0) | Stopped after reset, 2048 cycles ÷128 |

## Drivers

| # | Driver folder | FSP instance(s) on this MCU | Full doc |
|---|---|---|---|
| 01 | [01-button](01-button/README.md) | IOPORT only (GPIO polling, no instance) | [../modules/01-button.md](../modules/01-button.md) |
| 02 | [02-relay](02-relay/README.md) | IOPORT only (8× GPIO output) | [../modules/02-relay.md](../modules/02-relay.md) |
| 03 | [03-iopin](03-iopin/README.md) | IOPORT only — **blocked, OPEN-001** (pins not in FSP) | [../modules/03-iopin.md](../modules/03-iopin.md) |
| 04 | [04-display-ili9341](04-display-ili9341/README.md) | SPI0 `g_spi_master`, 20 MHz + DTC TX/RX (+ IOPORT bit-bang touch) | [../modules/04-display-ili9341.md](../modules/04-display-ili9341.md) |
| 05 | [05-rtc-ds1307](05-rtc-ds1307/README.md) | IIC1 `g_i2c_master`, slave 0x68, ≈99.6 kHz | [../modules/05-rtc-ds1307.md](../modules/05-rtc-ds1307.md) |
| 06 | [06-rs485](06-rs485/README.md) | SCI3 `g_uart_rs485`, 115200 8N1 (19200 in GENIE mode) | [../modules/06-rs485.md](../modules/06-rs485.md) |
| 07 | [07-husky-camera](07-husky-camera/README.md) | SCI7 `g_uart_husky`, 9600 8N1 | [../modules/07-husky-camera.md](../modules/07-husky-camera.md) |
| 08 | [08-cjm410-wifi](08-cjm410-wifi/README.md) | SCI6 `g_uart_cjm410`, 115200 8N1 (via service adapter) | [../modules/08-cjm410-wifi.md](../modules/08-cjm410-wifi.md) |
| 09 | [09-usb-cdc](09-usb-cdc/README.md) | USBFS `g_basic0` / USBHS `g_basic1` (HS active by default) | [../modules/09-usb-cdc.md](../modules/09-usb-cdc.md) |
| 10 | [10-ui-lvgl-eez](10-ui-lvgl-eez/README.md) | None of its own — LVGL port on module 04 (SPI0) | [../modules/10-ui-lvgl-eez.md](../modules/10-ui-lvgl-eez.md) |
| 11 | [11-runtime-engine](11-runtime-engine/README.md) | Application layer — polls all services, kicks WDT `g_wdt0` | [../modules/11-runtime-engine.md](../modules/11-runtime-engine.md) |
| 12 | [12-storage](12-storage/README.md) | Data Flash `g_flash0` (`r_flash_hp`) @ `0x08000000` | [../modules/12-storage.md](../modules/12-storage.md) |
| 13 | [13-genie-protocol](13-genie-protocol/README.md) | None of its own — RS485 (SCI3) + USB CDC transports | [../modules/13-genie-protocol.md](../modules/13-genie-protocol.md) |

System-wide FSP instances in the same generated config (verified in
`ra_gen/hal_data.c`): `g_wdt0` (watchdog), and the DTC transfer instances wired
to SPI0 — `g_spi_master_P_TRANSFER_TX/RX` (API `g_transfer_on_dtc`, instance
`g_transfer_tx`) used by module 04.
