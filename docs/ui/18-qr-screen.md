# UI 18 — QR Screen

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_QR_SCREEN` (15), EEZ, objects `qr_screen_*` |
| Refresh | `ui_refresh_qr()` |
| Entry | Settings row 0 (`Scan QR Code →`) |

## Purpose
Pairing surface for the (Batch-3) Web App: shows the device IP, a short-lived PIN with countdown,
and whether the Web App is reachable.

## Data shown
- Badge: `PIN xxxx` (green) — 4-digit xorshift PIN seeded from the LVGL tick, regenerated every
  5 minutes or on demand (`ui_qr_new_pin()`).
- `v0`: IP when Wi-Fi is connected, else `Not connected`.
- `v1`: `Scan QR / enter IP` when `webapp_online`, else `Web App not configured` (gray).
- `v2`: countdown `MM:SS`, amber at ≤30 s.

## Actions
Hint `New PIN →` / SELECT → mint a new PIN immediately. BACK → Settings. No key cursor (display page).

## Honest limitations
- **No QR bitmap is drawn** (`LV_USE_QRCODE 0`, no HTTP server yet) — the screen is intentionally
  truthful about connectivity instead of faking a code.
- The PIN is cosmetic until Batch 3 (Wi-Fi runtime wiring + HTTP/PIN session auth, D3-WIFI/WS-001);
  nothing validates it today.

## Code map
Refresh `ui_refresh_qr()` (PIN rotation + countdown); mint `ui_qr_new_pin()`;
RNG state `s_rng_state` seeded in adapter init.

## Verification
Code complete for display behavior. Real pairing flow arrives with Batch 3.
