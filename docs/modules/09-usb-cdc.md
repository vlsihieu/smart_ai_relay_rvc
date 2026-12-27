# Module 09 — USB CDC-ACM (USBFS + USBHS, single active port)

| Field | Value |
|---|---|
| Module ID | `MOD-USB` |
| Source | `src/drivers/usb/r_usb.c`, `r_usb.h`, `r_usb_desc.c/.h`; service: `src/services/communication/usb/` |
| Hardware | RA6M5 USBFS (module 0) and USBHS (module 1) device peripherals |
| FSP dependency | USB basic + PCDC instances `g_basic0` (FS) / `g_basic1` (HS) |
| Traceability | BUG-025…029; OPEN-002/003/004/012/013; TEST-HW-008 |

## 1. Purpose

Dual-port CDC-ACM device driver for bare-metal use: one unified event-drain loop services both USB IPs,
per-port 1024-byte RX/TX rings, Bulk-OUT hardware-NAK backpressure, CDC line-coding/control-line handling,
suspend/resume/detach handling and a 300 ms TX watchdog.

**Architectural constraint (BUG-025):** FSP 6.5.0 `r_usb_basic` registers descriptors in a **single global**
peripheral-driver structure shared by both IPs (and one global “connected” flag). Opening both PCDC ports makes
the last-opened port's descriptor be served on both connectors. The driver therefore **opens one port by default**:

```c
#define R_USB_PORT_FS_ENABLE  (0U)   // default: FS compiled out
#define R_USB_PORT_HS_ENABLE  (1U)   // default: HS active
// Build-time override example: -DR_USB_PORT_FS_ENABLE=1 -DR_USB_PORT_HS_ENABLE=0
```

Port indices (`R_USB_CDC_PORT_FS/HS`) are fixed enum positions, so disabling one port does not renumber the other.

## 2. FSP configuration (from `ra_gen/hal_data.c`)

| Item | USBFS `g_basic0` | USBHS `g_basic1` |
|---|---|---|
| Module / speed | 0 / `USB_SPEED_FS` | 1 / `USB_SPEED_HS` |
| Class | `USB_CLASS_PCDC` | `USB_CLASS_PCDC` |
| Interrupts | INT/RESUME/FIFO0/FIFO1 @ IPL 12 | HS INT/FIFO0/FIFO1 @ IPL 12 (FS vectors disabled) |
| Application callback | `NULL` | `NULL` |
| Descriptor set | `g_usb_fs_descriptor` | `g_usb_hs_descriptor` |

`NULL` application callback is **correct** for OS-less mode (`BSP_CFG_RTOS=0`): events are queued by FSP
and retrieved with `R_USB_EventGet`, which is exactly what the driver's single drain loop does.

## 3. Pin configuration

| Signal | Pins | Mode |
|---|---|---|
| USBFS | P407 (VBUS), P500 (VBUSEN), P501 (OVRCURA) | Peripheral USB_FS |
| USBHS | P707 (OVRCURB), P1100/P1101 (HS data) | Peripheral USB_HS |

## 4. Descriptors (`r_usb_desc.c`)

| Item | FS | HS |
|---|---|---|
| VID / PID | `0x045B` / `0x5310` | `0x045B` / `0x5311` |
| Configuration total length | 67 B | 67 B (FS-fallback config + device qualifier) |
| Endpoints | EP1 IN bulk 64 B, EP2 OUT bulk 64 B, EP3 IN interrupt 16 B | EP1/EP2 bulk 512 B, EP3 interrupt 16 B / 16 ms |
| CDC functional descriptors | Header → ACM → Union → Call Management (`bmCapabilities=0x03`) — order/caps fixed by BUG-029 | shared FS descriptor set |

> VID `0x045B` is Renesas' evaluation VID — replace with an owned VID before production (OPEN-013).

## 5. Configuration parameters (`r_usb.h`)

| Macro | Value | Meaning |
|---|---|---|
| `R_USB_PORT_FS_ENABLE` / `_HS_ENABLE` | 0 / 1 | Compile-time port enables (at least one must be 1) |
| `R_USB_FS_MPS` / `R_USB_HS_MPS` | 64 / 512 | Bulk max packet sizes |
| `R_USB_RX_RING_SIZE` / `R_USB_TX_RING_SIZE` | 1024 B | Per-port rings |
| `R_USB_EP_BUF_SIZE` | 512 B (HS MPS) | Endpoint buffer, 4-byte aligned |
| `R_USB_TX_TIMEOUT_MS` | 300 ms | TX watchdog (single-owner Poll clock required) |

## 6. Software interface (main entry points)

```c
fsp_err_t R_USB_CDC_Init(void);
fsp_err_t R_USB_CDC_Close(void);
void      R_USB_CDC_Poll(uint32_t now_ms);              // sole owner of the absolute clock (see SAD §6.3)
bool      R_USB_CDC_IsReady(r_usb_cdc_port_t port);
fsp_err_t R_USB_CDC_WriteAsync(r_usb_cdc_port_t port, uint8_t const * p_data, uint32_t length);
uint32_t  R_USB_CDC_Read(r_usb_cdc_port_t port, uint8_t * p_buf, uint32_t max_len);
fsp_err_t R_USB_CDC_GetStats(r_usb_cdc_port_t port, r_usb_cdc_stats_t * p_stats);
// + line-coding / line-state callback registration used by the service layer
```

Statistics (`r_usb_cdc_stats_t`): `tx_bytes`, `rx_bytes`, `rx_overflow_count`, `rx_error_count` (added by BUG-027),
`rx_backpressure_count`, `tx_timeout_count`, `tx_error_count`.

## 7. Operation

1. **Init:** open each enabled port in order; any failure rolls back previously opened ports.
2. **Poll (single clock owner):** drain the unified `R_USB_EventGet` queue, dispatch by module number:
   `CONFIGURED` (flush RX ring — BUG-026, update negotiated MPS, arm read, try TX),
   `READ_COMPLETE` (status-checked push to RX ring, re-arm), `WRITE_COMPLETE` (status-checked tail advance),
   `REQUEST` (SET/GET_LINE_CODING — pending flag now only set after a successful data get, BUG-028 —
   SET_CONTROL_LINE_STATE with DTR/RTS tracking and TX abort on DTR drop, SEND_BREAK ack, others stall),
   `REQUEST_COMPLETE` (fire line-coding callback), `SUSPEND/RESUME`, `DETACH/DEFAULT` (flush both rings).
3. **Backpressure:** a Bulk-OUT read is armed only when configured, not suspended, and ring free ≥ MPS;
   otherwise the endpoint NAKs — correct CDC flow control.
4. **TX watchdog:** first Poll observing `tx_busy` latches the start time; >300 ms without completion aborts via `R_USB_Stop`.

## 8. Error handling (post-fix behaviour)

- Failed/short/oversized completions never deliver buffer contents as data and never count bytes as sent (BUG-027);
  a failed TX chunk stays queued for the next Poll to retry.
- `SET_LINE_CODING` with wrong length or a failed `PeriControlDataGet` is stalled, not decoded from a stale buffer.

## 9. Known issues

- **OPEN-002 FIXED (2026-12-24):** `R_USB_SVC_SetPortMode/GetPortMode` are now implemented in
  `r_usb_service.c` (per-port mode in the runtime state; `EXTERNAL_RAW` makes `R_USB_SVC_Process` leave the
  port RX ring untouched for the bridge, mode switches drop partial line/tap state, mode survives
  disconnect), the enum/declarations are mirrored in both `r_usb_service.h` copies (bridge/inc wins include
  order), and the bridge break-callback stub now returns `FSP_SUCCESS` (no HW break source; RS485 break
  forwarding silently absent). The bridge service links and can initialise; the product APP still drives USB
  via the GENIE path and does not call the bridge yet. Remaining debt: the two `r_usb_service.h` copies are
  still duplicates (mode API is now identical in both; port-event struct differs only in the line array type).
- **OPEN-012:** FSP event queue depth is 10 — if the main loop is blocked long (e.g. a Husky query timeout),
  events can be overwritten. Keep Poll cadence ≤5 ms as the integrator does.
- Bench check: **TEST-HW-008** (enumerate as PID 0x5311, open COM, change baud from the host terminal).

## 10. GENIE raw tap (2026-12-24, D1-PROTO-004)

`R_USB_SVC` now taps every RX byte into a per-port 256-byte raw ring inside `r_usb_svc_poll_line()` (before
CR/LF filtering, oldest-byte overwrite when full); `R_USB_SVC_ReadRaw()` drains that ring instead of the CDC
driver ring, so callers must run `R_USB_SVC_Process()` first. The GENIE dispatcher uses this via
`R_APP_Usb_ReadRaw()` to receive binary STX/ETX frames that line assembly would otherwise swallow. The tap
is cleared on disconnect and on `R_USB_SVC_Flush()`.

## 11. Design idea (for reviewers)

One service, two personalities per port, selected by `R_USB_SVC_SetPortMode()`: in
`CLI_LINE` mode the service owns the RX ring (CR/LF assembly + the GENIE raw tap fed from the same
drain loop); in `EXTERNAL_RAW` mode it leaves the ring completely untouched for the bridge service.
Keeping both behind one `Process()` with a monotonic software clock (pumped into the CDC driver)
guarantees the USB stack is serviced exactly once per loop iteration regardless of which personality
owns a port — the same "sole poller" rule the GENIE module follows for RS485.
