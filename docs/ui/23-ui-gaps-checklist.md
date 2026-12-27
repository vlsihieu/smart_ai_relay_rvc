# UI Gaps Checklist

Status snapshot from the full-source review (code + build clean; board verification mostly pending).
Tick items as they are completed and note the evidence (build log, board session, photo) next to them.
Hardware-wide items also live in `../hardware/HARDWARE_BRINGUP_TEST_PLAN.md` (0/58 ticked at time of writing).

## 1. Wi-Fi / Web integration (largest UI gap)

- [x] Integrate the CJM410 service into the APP runtime (on-demand from the loop; bring-up is blocking
      but the idle hook services both watchdogs — see `docs/IMPLICIT_CONTRACTS.md`)
- [x] Feed `snapshot.wifi_state` and `snapshot.ip` from the real Wi-Fi service (RSSI stays 0/unknown)
- [x] Feed `snapshot.webapp_online` from the real Web App state (defined as: Wi-Fi link up)
- [x] Status → Network screen shows live SSID/IP/state instead of static values
- [x] Home network row reflects the real connection state
- [x] Settings gains Wi-Fi configuration: Start SoftAP / Connect (WPS) / Disconnect actions
      (SSID/password entry uses compile-time defaults `R_APP_WIFI_AP_*`; station join via WPS — no keyboard UI)
- [x] QR screen shows the real IP when Wi-Fi is up (auto-starts SoftAP on first entry) and renders a
      scannable QR widget (LVGL `lv_qrcode`): Wi-Fi credentials QR before link-up, device URL afterwards.
      The URL is served by the firmware itself: a minimal HTTP page over the transparent TCP channel
      (`GET /` → status + relay toggles, `GET /relay?ch=N&on=M` posts a relay command)

## 2. AI screens

- [x] Add a **Learn** action (AI Actions/Detail) that teaches the HuskyLens a new object ID
      (driver/service API `R_HUSKY_SVC_Learn` exists; needs a runtime command + UI entry)
- [x] Add **Forget** for learned objects if Learn lands (double-tap confirm on AI Actions)
- [x] Decide scope for a second AI module (snapshot supports up to 4, runtime seeds only 1 HuskyLens):
      decided — single HuskyLens module for now; multi-module probing is future work
- [ ] Board test with a real camera: 200 ms query loop, product counting, model switching,
      disconnect → offline state + AI programs stopped

## 3. Internationalization (EN / 繁體中文）

- [x] Audit remaining dynamic `snprintf()` strings outside the pattern list on-device in TW mode
      (pattern rules cover the fixed fragments of today's formats; user-data values stay as-is)
- [ ] Check for text overflow/clipping in narrow labels (Settings value column, Relay Details rows,
      AI Rules editor) and shorten translations where needed
- [x] Audit EEZ static labels in `screens.c` that the adapter never overwrites, per screen, in TW mode
      (`ui_apply_static_labels()` now overwrites titles/keys/soft labels/tiles once in Init;
      remaining English texts are intentional: brand, "AI"/"OK", user-data default names)
- [ ] Board test: switch EN ↔ TW on the glass, then reboot after Save Settings and confirm the choice persists

## 4. Missing Settings functions

- [x] Edit device name in Settings (persisted via the Settings record)
- [x] Edit relay names in the UI (persisted via the Settings record)
- [ ] Screen brightness control — only if hardware changes (backlight is tied to 3.3 V, no PWM today)

## 5. On-device verification (per screen)

- [ ] Home: system state, last event, toast, status bar icons on real hardware
- [ ] Relay Control: manual on/off + pulse on real relays
- [ ] Relay Schedule: weekly windows fire at the right RTC minute
- [ ] Relay Details: safe-state toggle, pulse preset cycling
- [ ] AI Rules editor: scroll all 21 fields, AND-mask editing, rule save/reload
- [ ] Program/Storage: Save Program/Settings, Load Config, dirty markers, power-cut mid-save
- [ ] Diagnostics: System Check passes, error history acknowledge/clear
- [ ] Date & Time editor: values persist in the RTC (after RTC hardware is fixed)
- [ ] Touch calibration: full 4-corner flow + mapping test on the glass
- [ ] LCD recovery: induce a bus fault (or use a debug build flag) and confirm the panel recovers
      without reboot via `R_ILI9341_Recover()` backoff
