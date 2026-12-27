# 06 — RS485 half-duplex serial link

Full doc: [`../../modules/06-rs485.md`](../../modules/06-rs485.md) · Index: [`../README.md`](../README.md)

## Short summary

Non-blocking, ring-buffered half-duplex RS485 transport: 512 B TX/RX rings,
chunked `R_SCI_UART_Write` with the next chunk kicked from the TX-complete
callback, DE/RE direction released inside `UART_EVENT_TX_COMPLETE` (TEI fires
only after the final stop bit) when the queue empties, plus a baud-aware TX
watchdog (single-owner `Poll(now_ms)`; runtime baud changes deferred until TX
idle). The service layer adds Modbus CRC-16 framing.

- Source: `src/drivers/rs485/r_rs485.c/.h`; service `src/services/communication/rs485/`
- Module ID: `MOD-RS485` · Traceability: BUG-014/015; OPEN-007

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | SCI UART **`g_uart_rs485`** — peripheral SCI3, `channel = 3` |
| Format | 115200 baud (0.014% error: `cks=0, brr=38, mddr=230, bgdm=1, brme=1`), 8 data bits, parity off, 1 stop bit (8N1) |
| Interrupts | RXI/TXI/TEI/ERI @ IPL 12 |
| DTC / FIFO | None; RX FIFO trigger = max |
| SCI RS485 hardware mode | **Disabled** — DE is driven manually by GPIO (exactly one driver of the DE pin) |
| Flow control setting | `SCI_UART_FLOW_CONTROL_RTS` with no RTS pin; in FSP this yields CTSE=0 so TX is never gated — enabling real RTS/CTS or SCI RS485 mode would fight the manual DE control |
| Callback | `rs485_uart_callback` (defined in `r_rs485.c`, registered in Configurator) |

| Signal | Pin | Mode |
|---|---|---|
| RXD3 | P309 (`RS485_1_RXD3`) | Peripheral SCI (group SCI1_3_5_7_9) |
| TXD3 | P310 (`RS485_1_TXD3`) | Peripheral SCI, drive HIGH |
| DE/RE | P311 (`RS485_DE_Pin`) | GPIO output, idle LOW (receive) |

## Notes

- Driver params (`r_rs485.h`): `R_RS485_USE_MANUAL_DE_PIN = 1`, DE pre-TX
  settling 5 µs, post-TX hold 0 µs (must stay 0 — direction-off runs in callback
  context), self-echo suppression while transmitting, runtime baud range
  1200…2,000,000.
- In the product app the port runs the **GENIE dispatcher at 19200 baud**
  (module 13) — a runtime baud change on the same SCI3 instance, not a second
  FSP instance.
- **OPEN-007 (service):** frame-gap detection uses a fixed 5 ms silence —
  correct at 115200/19200, but at ≤4800 baud the Modbus t3.5 gap exceeds it
  and frames get cut. Compute silence from current baud.
