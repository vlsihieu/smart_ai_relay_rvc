# 07 — HuskyLens AI camera (SEN0305 protocol)

Full doc: [`../../modules/07-husky-camera.md`](../../modules/07-husky-camera.md) · Index: [`../README.md`](../README.md)

## Short summary

Implements the DFRobot HuskyLens host protocol (SEN0305) on the RA6M5 side:
framed request/response commands (`0x55 0xAA 0x11 LEN CMD DATA… CHECKSUM`) for
connection knock, algorithm selection (0..6), learning/forgetting,
photo/screenshot, result queries (blocks/arrows by id), custom names and model
save/load — with an interrupt-fed 256 B RX ring and per-byte timeouts
(1000 ms). The runtime probes at boot (600 ms) then queries every 200 ms;
3 failed queries → OFFLINE + E201.

- Source: `src/drivers/camera/r_husky.c/.h`; service `src/services/camera/`
- Module ID: `MOD-HUSKY` · Traceability: BUG-011/012/013; OPEN-008

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | SCI UART **`g_uart_husky`** — peripheral SCI7, `channel = 7`, accessed through the instance function-pointer table (`uart_instance_t`) |
| Format | **9600 baud** (0.009% error: `cks=1, brr=87, mddr=173, bgdm=1, brme=1`), 8N1 — the SEN0305 serial default |
| Interrupts | RXI/TXI/TEI/ERI @ IPL 12 |
| DTC / FIFO | None |
| Callback in Configurator | `NULL` — the driver registers its own callback immediately after Open (`callbackSet(r_husky_uart_callback, driver)`), by design |

| Signal | Pin | Mode |
|---|---|---|
| TXD7 | P613 (`AI_MODULE_TXD2_Pin`) | Peripheral SCI (group SCI1_3_5_7_9) |
| RXD7 | P614 (`AI_MODULE_RXD2_Pin`) | Peripheral SCI |

## Notes

- Protocol constants: device address `0x11`, max payload 128 B, knock retries 5.
  Corrected command codes per SEN0305 v0.5.1 (BUG-011): save model `0x32`,
  load model `0x33`, is-Pro `0x3B`, busy/need-Pro `0x3D/0x3E`.
- On TX timeout/error the driver aborts TX (BUG-012) so the next command is
  not rejected with `FSP_ERR_IN_USE`. All ISR-shared state is `volatile`.
- **OPEN-008:** timeouts are per-byte, so a disconnected camera can block a
  logical command far longer than the nominal 1000 ms (e.g. knock retries).
  A total-deadline redesign is documented but not yet implemented. The runtime
  service limits each transaction to 200 ms (`R_HUSKY_SVC_TIMEOUT_MS`) and control
  commands use 1000 ms (`R_HUSKY_SVC_CONTROL_TIMEOUT_MS`), so unplug detection (~1 s)
  and offline auto-probes (every 2 s) stay bounded.
- **Clock note (27/12/2026):** the board crystal is 24 MHz
  (`X322524MOB4SI-24MHz`); keep XTAL 24 MHz, PLL1 ?3 ?20 = 160 MHz, PLL2 ?3 ?30
  = 240 MHz (PCLKB 10 MHz). The earlier 20 MHz assumption made UART 20% fast
  and caused `status=3 fsp=0x14` timeout; fixed, real board logs
  `[APP] HuskyLens connected`.
- **Hot-plug note (27/12/2026):** while connected the runtime queries every
  200 ms; 3 failures ? OFFLINE + E201 and service close. While offline and
  enabled it silently re-probes every 2 s ? CONNECTED without a reset; manual
  `Reconnect Module` remains available and now works after runtime disconnects.
