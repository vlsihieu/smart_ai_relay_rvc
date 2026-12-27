# Configuration sync audit — configuration.xml vs ra_gen/pin_data.c

Date: 2026-12-27. Method: scripted comparison of the `<pincfg>` section of
`e2studio/configuration.xml` against the entries in `e2studio/ra_gen/pin_data.c`
(pin sets normalized to `p<port><pin2>` ids; peripheral functions compared per pin).

## Result

- Pin sets: **78 pins on both sides**.
- Symbolic names in XML are the custom-board ones (WDT_CLK_Pin/WDT_EN_Pin, RS485_1_*,
  WIFI_*, AI_MODULE_*, USBFS_*), i.e. the pin tab was already largely synced to the
  Smart Relay v2 board in earlier work. The old "legacy EK" warning was outdated.
- Peripheral functions match on every shared peripheral pin (SPI0/SPI1, SCI3/SCI6/SCI7,
  IIC1, USBFS, OSPI0, USBHS overcurrent/VBUS).

## Remaining deltas (2, both understood)

| Pin | pin_data.c | configuration.xml | Assessment |
|---|---|---|---|
| P1100, P1101 | `IOPORT_PERIPHERAL_USB_HS`, drive high | absent | USB-HS data pins. No USB-HS stack exists in `ra_gen/hal_data.c` and the firmware uses USBFS CDC only, so regenerating today would simply drop these two inert entries. To fully sync: in FSP Configurator Pins tab set P1100/P1101 to the USBHS DM/DP functions, regenerate, and confirm `pin_data.c` is unchanged except these pins. Do not hand-guess the XML altIds. |
| P212, P213 | absent | `cgc0.extal` / `cgc0.xtal` | Expected. Main-crystal pins are owned by the CGC/BSP clock setup, not by the IOPORT pin table. Leave as is. |

## Cleanup done together with this audit

- Renamed the `<pincfg>` label from `RA6M5 EK` to `Smart Relay v2 custom`
  (display name only; `symbol="g_bsp_pin_cfg"` and selection unchanged).
- Replaced the WARNING comment at the top of `configuration.xml` with the accurate state above.
- Consolidated the duplicated `common_utils.h`: removed the legacy Renesas-template copy at
  `src/common_utils.h`; the Smart Relay copy at `src/platform/inc/common_utils.h` is now the single
  header (macro usages in-tree are compatible; builds clean). See `docs/COMMENT_STYLE.md`.
- Removed uncalled app-layer wrappers (`r_app_bridge/camera/display/wifi/rtc/relay/iopin`, .c+.h):
  verified zero callers in `src/` (demos and runtime use the `*_SVC`/driver layers directly).
  Their underlying services/drivers remain. Revertible via git history if ever needed.
