# 09 — USB CDC-ACM (USBFS + USBHS, single active port)

Full doc: [`../../modules/09-usb-cdc.md`](../../modules/09-usb-cdc.md) · Index: [`../README.md`](../README.md)

## Short summary

Dual-port CDC-ACM device driver for bare-metal use: one unified event-drain
loop services both USB IPs, per-port 1024 B RX/TX rings, Bulk-OUT
hardware-NAK backpressure, CDC line-coding/control-line handling,
suspend/resume/detach, and a 300 ms TX watchdog. **One port is open at a
time by default** (HS active, FS compiled out): FSP 6.5.0 `r_usb_basic`
registers descriptors in a single global structure shared by both IPs, so
opening both PCDC ports would serve the last-opened descriptor on both
connectors (BUG-025).

- Source: `src/drivers/usb/r_usb.c/.h`, `r_usb_desc.c/.h`; service `src/services/communication/usb/`
- Module ID: `MOD-USB` · Traceability: BUG-025…029; OPEN-002/003/004/012/013

## FSP MCU configuration

| Item | USBFS `g_basic0` | USBHS `g_basic1` |
|---|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 | same |
| Module / speed | 0 / `USB_SPEED_FS` | 1 / `USB_SPEED_HS` |
| Class | `USB_CLASS_PCDC` | `USB_CLASS_PCDC` |
| Interrupts | INT/RESUME/FIFO0/FIFO1 @ IPL 12 | HS INT/FIFO0/FIFO1 @ IPL 12 (FS vectors disabled) |
| Application callback | `NULL` | `NULL` |
| Descriptor set | `g_usb_fs_descriptor` | `g_usb_hs_descriptor` |
| USB clock | USBCLK = PLL2 ÷5 = 48 MHz (common clock tree, see [`../README.md`](../README.md)) | same |

`NULL` application callback is **correct** for OS-less mode (`BSP_CFG_RTOS=0`):
events are queued by FSP and retrieved with `R_USB_EventGet`, which is exactly
what the driver's single drain loop does. Keep the Poll cadence ≤5 ms — the
FSP event queue depth is 10 (OPEN-012).

| Signal | Pins | Mode |
|---|---|---|
| USBFS | P407 (VBUS), P500 (VBUSEN), P501 (OVRCURA); USBDP/USBDM dedicated pins | Peripheral USB_FS |
| USBHS | P707 (OVRCURA), PB00 (VBUSEN), PB01 (VBUS); USBHSDP/USBHSDM dedicated pins | Peripheral USB_HS (all three GPIO pins verified in generated `pin_data.c`) |

## Descriptors & build selection

| Item | FS | HS |
|---|---|---|
| VID / PID | `0x045B` / `0x5310` | `0x045B` / `0x5311` |
| Endpoints | EP1 IN bulk 64 B, EP2 OUT bulk 64 B, EP3 IN interrupt 16 B | EP1/EP2 bulk 512 B, EP3 interrupt 16 B / 16 ms |

- VID `0x045B` is Renesas' evaluation VID — replace with an owned VID before
  production (OPEN-013).
- Port selection is compile-time in `r_usb.h`:
  `R_USB_PORT_FS_ENABLE` (default 0) / `R_USB_PORT_HS_ENABLE` (default 1);
  port indices are fixed enum positions, so disabling a port does not
  renumber the other.
- The action service also taps every RX byte into a per-port 256 B raw ring
  (before CR/LF filtering) for the GENIE module (module 13).
