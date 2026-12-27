# 13 — GENIE PC-LINK protocol (dispatcher + transports)

Full doc: [`../../modules/13-genie-protocol.md`](../../modules/13-genie-protocol.md) ·
Protocol reference: [`../../design/GENIE_DESIGN_REFERENCE.md`](../../design/GENIE_DESIGN_REFERENCE.md) · Index: [`../README.md`](../README.md)

## Short summary

Lets legacy GENIE programming tools (and any ASCII terminal) talk to the Smart
Relay: read/write ladder pages, function blocks, coil/block status, run/stop,
mode/points/password — over the RS485 and USB links the product already owns.
Two layers with a hard seam: `r_genie_protocol` is a pure byte-stream state
machine (`STX … payload CS(H)CS(L) ETX`, additive checksum as 2 uppercase ASCII
hex digits); `r_app_genie` owns both transports as their **sole poller**,
dispatches `?`-prefixed commands onto product concepts, and replies with `#`
responses or `%`+code errors (`1` frame, `2` RUN-disabled, `3` secret-disabled,
`4` range). Writes never touch drivers directly — they post runtime commands.

- Source: `src/applications/src/r_app_genie.c/.h` (dispatcher+glue), `r_genie_protocol.c/.h` (framing)
- Module ID: `MOD-GENIE` (D1-PROTO-004, D3-PROTO-004)

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None of its own** — pure protocol + dispatcher; reuses the transport instances below |
| RS485 transport | SCI3 `g_uart_rs485` @ **19200 8N1** in GENIE mode (runtime baud change on module 06's instance; 5 ms inter-byte silence framing, Modbus CRC flag ignored for ASCII frames) |
| USB transport | USBHS `g_basic1` CDC raw tap (module 09): `R_USB_SVC_Process()` taps every RX byte into a per-port 256 B ring before CR/LF filtering; GENIE drains it via `R_APP_Usb_ReadRaw()` |
| Interrupts / DTC | Inherited from modules 06/09 (SCI3 IPL 12; USB IPL 12) |

## Notes

- Safety model: `LW/FW/CL/FC` are refused while a program is RUNNING (error
  `2`) or the device is in secret mode — module secret flag OR product SAFE
  state (error `3`). `CL` clears only the GENIE RAM images, never product
  storage. The 4-digit `PA` password and `MW` points code are session-RAM
  state by design (schema v3 intentionally unchanged; never logged).
- Ladder/FB/block/coil payloads live in session-RAM images and round-trip
  opaquely — the product's native model is programs/rules, so a literal GENIE
  ladder cannot execute here by design.
- Malformed frames (bad checksum) get an error-`1` reply at ETX so the host's
  400 ms / 2-retry logic works as documented.
- Verification: `R_APP_Genie_SelfTest()` (Diagnostics → System Check) is pure
  logic against a fake snapshot. Remaining: real-board loopback against a
  GENIE host tool (RS485 DE timing, USB enumeration).
- Bridge coexistence: with `R_USB_SVC_SetPortMode(port, EXTERNAL_RAW)`
  (module 09) the SVC leaves a port's ring untouched for the USB↔RS485 bridge;
  GENIE simply doesn't claim ports that way.
