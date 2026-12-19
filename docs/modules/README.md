# Module configuration documents

One configuration document per software module of the Smart Relay PLC system (RA6M5).
Each file follows the same template: purpose, source files, hardware/FSP configuration,
pin assignment, configuration parameters, software interface, operation, error handling,
known issues, and bench checks — cross-referenced to the IDs in `../TRACEABILITY.md`.

| # | Module | Document | Hardware / FSP instance |
|---|---|---|---|
| 01 | Button | [01-button.md](01-button.md) | 7× GPIO polling (no instance) |
| 02 | Relay | [02-relay.md](02-relay.md) | 8× GPIO output (no instance) |
| 03 | IO-Pin input | [03-iopin.md](03-iopin.md) | 12× GPIO input — **blocked, OPEN-001** |
| 04 | Display + touch | [04-display-ili9341.md](04-display-ili9341.md) | SPI0 `g_spi_master` + bit-bang touch |
| 05 | RTC DS1307 | [05-rtc-ds1307.md](05-rtc-ds1307.md) | IIC1 `g_i2c_master`, slave 0x68 |
| 06 | RS485 | [06-rs485.md](06-rs485.md) | SCI3 `g_uart_rs485`, 115200 8N1 |
| 07 | HuskyLens camera | [07-husky-camera.md](07-husky-camera.md) | SCI7 `g_uart_husky`, 9600 8N1 |
| 08 | CJM410 WiFi | [08-cjm410-wifi.md](08-cjm410-wifi.md) | SCI6 `g_uart_cjm410`, 115200 8N1 (portable AT driver) |
| 09 | USB CDC | [09-usb-cdc.md](09-usb-cdc.md) | USBHS `g_basic1` active (FS compiled out by default) |
| 10 | UI (LVGL + EEZ) | [10-ui-lvgl-eez.md](10-ui-lvgl-eez.md) | LVGL 8.3.11 port on MOD-DISP |

System-level documents live one folder up: `../SAD.md` (architecture), `../SUD.md` (user guide),
`../PLC_DESIGN.md` (PLC phases), `../DRIVER_DESIGN_RA6M5.md` (driver review/fixes),
`../TRACEABILITY.md` (ID registry: BUG/CFG/UI/TASK/OPEN/TEST).
