# NOTE — QR screen and the built-in web page

Date: 2026-12-27. Status: implemented in code, builds clean; **not yet verified with a real
phone/module on the board** (test steps at the bottom).

## What the user sees

1. Join the device Wi-Fi: open **Settings → Network → Start SoftAP** (or just open the QR screen,
   which auto-starts the SoftAP on first entry). SSID `RA6M5-RELAY`, password `12345678`, TCP port 5000
   (compile-time defaults `R_APP_WIFI_AP_*` in `r_app_config.h`).
2. Open the **QR screen** on the device:
   - Wi-Fi not up yet → the QR encodes standard Wi-Fi credentials
     (`WIFI:T:WPA;S:RA6M5-RELAY;P:12345678;;`) so a phone can join by scanning.
   - Wi-Fi up → the QR encodes `http://<device-ip>:5000` (SoftAP IP `192.168.4.1`).
3. Scanning the second QR opens the **web page served by the firmware itself** — no internet,
   no external server. The page is generated per request from the runtime snapshot: device name,
   uptime, Wi-Fi state/IP, and the 8 relays with ON/OFF state and Turn ON/OFF links.
   Tapping a link (`/relay?ch=N&on=M`) posts a normal relay manual command through the runtime queue.

## How it works in code

- QR widget: LVGL `lv_qrcode` (enabled via `LV_USE_QRCODE=1`), created by the adapter in the free
  strip below the QR screen info card — the EEZ screen itself has no QR widget. Content updates
  only when the text changes (`ui_refresh_qr()`).
- Wi-Fi bring-up is **on-demand and blocking** (module boot ~5 s), executed from the runtime loop
  with the CJM410 idle hook servicing both watchdogs. While transparent, the loop polls RX lines
  (bounded) and answers `PING` → `PONG`.
- HTTP handling lives in `runtime_wifi_process()` (`r_app_runtime.c`): a `GET ` line starts a
  request, header lines are ignored until the blank line, then a minimal HTTP/1.1 response is
  sent in 256-byte chunks. `Connection: close` is always sent.

## Limits to know

- HTTP is intentionally minimal: GET only, no keep-alive tuning, no auth, no HTTPS. The page
  reflects relay state as of the request; a toggle takes effect on the next loop and shows after
  the browser reloads.
- The CJM410 transparent channel is a single TCP stream: one browser connection at a time and
  line-oriented RX (PollLine). Large/slow clients just stretch the response over several seconds
  at 115200 baud (~0.5 KB page ≈ 0.1 s on the UART, plus module turnaround).
- `webapp_online` on the UI means "Wi-Fi link up" (the module serving the transparent channel),
  not "a browser is currently connected".
- AP credentials are compile-time defaults published in source — change them per deployment
  (see `docs/TEST_EVALUATION.md` production gate).

## Board test steps

1. Flash the latest APP build; open Settings → Network → Start SoftAP (or open the QR screen).
2. With a phone: scan the first QR (WIFI credentials) → phone joins `RA6M5-RELAY`.
3. On the device, open the QR screen again → scan the URL QR → browser shows the status page.
4. Tap Turn ON/OFF for a relay → relay clicks and the page reflects it after reload.
5. From a TCP tool, send `PING` → expect `PONG`; send `GET / HTTP/1.1` + blank line → expect HTML.

Related: `23-ui-gaps-checklist.md` (Wi-Fi/QR items), `TEST_EVALUATION.md` §4.7,
`../IMPLICIT_CONTRACTS.md` (watchdog hook contract).
