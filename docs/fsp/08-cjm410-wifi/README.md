# 08 — CJM410 WiFi module (AT-command engine)

Full doc: [`../../modules/08-cjm410-wifi.md`](../../modules/08-cjm410-wifi.md) · Index: [`../README.md`](../README.md)

## Short summary

The driver (`r_cjm410`) is a **portable, blocking AT-command engine** (AT
firmware v2.6): it never calls FSP directly. The service adapter owns the SCI6
instance and injects four transport callbacks (write/read/delay/reset) plus a
1-byte RX arming callback feeding a 1024 B ring. The driver implements command
framing, terminal-response classification (`OK`/`+OK`/`+err`), transparent-mode
escape (`+++` verified by an `AT+VER=` probe), and the WiFi/socket/MQTT/HTTP
command families. Boot wait 5000 ms when no HW-reset callback exists (BUG-017).

- Source: `src/drivers/cjm410/r_cjm410.c/.h`; adapter `src/services/communication/wifi/`
- Module ID: `MOD-WIFI` · Traceability: BUG-016…024, BUG-030, CFG-002/003; OPEN-014

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | SCI UART **`g_uart_cjm410`** — peripheral SCI6, `channel = 6` (owned by the service adapter, not the driver) |
| Format | 115200 baud (0.014% error: `cks=0, brr=38, mddr=230, bgdm=1, brme=1`), 8N1 |
| Interrupts | RXI/TXI/TEI/ERI @ IPL 12 |
| RX FIFO trigger | 14 (FSP still delivers per-byte callbacks; ≤15 bit-times latency) |
| DTC | None |
| Callback | `wifi_cjm410_uart_callback` — **CFG-002 fix:** the generated config previously named a non-existent `cjm410_ra6m5_uart_callback` |
| Dynamic baud probe | Disabled (`CJM410_ENABLE_DYNAMIC_BAUD_PROBE = 0`) — MCU and module must both be 115200 |

| Signal | Pin | Mode | Notes |
|---|---|---|---|
| RXD6 | P505 (`WIFI_RX_Pin`) | Peripheral SCI, drive HIGH | **CFG-003 fix:** was not muxed at all |
| TXD6 | P506 (`WIFI_TX_Pin`) | Peripheral SCI, drive HIGH | Board header JP6.4 (RXD) / JP6.6 (TXD) |
| CHIP_PWD_L (HW reset) | — | Not configured | `R_CJM410_SVC_USE_HW_RESET = 0` default (OPEN-014) |

> Confirmed 2026-12-26 in the generated code: `ra_gen/pin_data.c` configures
> P505/P506 as `DRIVE_HIGH | PERIPHERAL_SCI0_2_4_6_8` — the CFG-003 fix is in
> effect. (The `ra_cfg.txt` pincfg snapshot that lists them "Disabled" is outdated.)
