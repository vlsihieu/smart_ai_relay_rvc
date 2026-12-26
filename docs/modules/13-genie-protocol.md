# Module 13 — GENIE PC-LINK protocol (dispatcher + transports)

| Field | Value |
|---|---|
| Module ID | `MOD-GENIE` (D1-PROTO-004, D3-PROTO-004) |
| Source | `src/applications/src/r_app_genie.c/.h` (dispatcher+glue), `r_genie_protocol.c/.h` (framing) |
| Transports | RS485 @ 19200 8N1 (`r_app_rs485`), USB CDC raw tap (`r_app_usb` + tap ring in `r_usb_service`) |
| Reference | `docs/design/GENIE_DESIGN_REFERENCE.md` (protocol source + §4 mapping table) |

## 1. Purpose

Lets legacy GENIE programming tools (and any ASCII terminal) talk to the Smart Relay: read/write
ladder pages, function blocks, coil/block status, run/stop, mode/points/password — over the same
serial links the product already owns.

## 2. Design idea — pure parser, product-shaped dispatcher

Two layers with a hard seam:
- **`r_genie_protocol`** is a pure byte-stream state machine (`STX … payload CS(H)CS(L) ETX`,
  additive checksum rendered as 2 uppercase ASCII hex digits). It knows framing only — no I/O, no
  product types — and is unit-testable on target via `R_APP_Genie_SelfTest`.
- **`r_app_genie`** owns both transports as their *sole poller*, feeds bytes into per-port parsers,
  dispatches `?`-prefixed commands onto product concepts, and replies with `#` responses or `%`+code
  errors (`1` frame, `2` RUN-disabled, `3` secret-disabled, `4` range). Writes never touch drivers:
  CW Q/ST/RU post runtime commands; BW R stages the RTC; ladder/FB/block/coil payloads live in
  session-RAM images and round-trip opaquely (the product's native model is programs/rules, so a
  literal GENIE ladder cannot execute here by design).

## 3. Transport notes (why the code looks the way it does)

- **RS485**: the service frames by 5 ms inter-byte silence, so a complete GENIE frame arrives as one
  `frame_received` event; bytes are fed through the parser and the reply uses
  `R_APP_Rs485_SendRaw(expect_reply=false)` (Modbus CRC flags are ignored for ASCII frames).
- **USB**: `R_USB_SVC_Process()` normally drains the CDC ring into CR/LF line assembly, which would
  swallow binary STX/ETX frames. The service therefore taps every RX byte into a per-port ring before
  line filtering; the GENIE module drains the tap via `R_APP_Usb_ReadRaw()`(call Process first).
- **Bridge coexistence**: with `R_USB_SVC_SetPortMode(port, EXTERNAL_RAW)` (module 09) the SVC leaves a
  port's ring untouched for the USB↔RS485 bridge service; GENIE simply doesn't claim ports that way.

## 4. Safety model

LW/FW/CL/FC are refused while a program is RUNNING (error `2`) or the device is in secret mode —
module secret flag OR product SAFE state (error `3`). CL clears only the GENIE RAM images, never
product storage. The 4-digit PA password and MW points code are session-RAM state by design (schema
v3 intentionally unchanged; never logged). Malformed frames (bad checksum) get an error-`1` reply at
ETX so the host's 400 ms/2-retry logic works as documented.

## 5. Verification

`R_APP_Genie_SelfTest()` (Diagnostics → System Check) exercises encoders, CR mapping, PA/MW, FC,
LR/LW and FW/FR/BW/BR round-trips, CL, and both guards against a fake snapshot — pure logic, no
transport, no relay drive. Remaining: real-board loopback against a GENIE host tool (RS485 DE timing,
USB enumeration), and host-side rendering of the opaque FB/BW payloads.
