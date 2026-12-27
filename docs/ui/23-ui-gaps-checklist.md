# UI Gaps Checklist

Status snapshot from the full-source review (code + build clean; board verification mostly pending).
Tick items as they are completed and note the evidence (build log, board session, photo) next to them.
Hardware-wide items also live in `../hardware/HARDWARE_BRINGUP_TEST_PLAN.md` (0/58 ticked at time of writing).

## 1. Wi-Fi / Web integration (largest UI gap)

- [ ] Integrate the CJM410 service into the APP runtime (init in `runtime_service_inits()`, `Process()` in the loop)
- [ ] Feed `snapshot.wifi_state` and `snapshot.ip` from the real Wi-Fi service (currently static `NOT_CONFIGURED`)
- [ ] Feed `snapshot.webapp_online` from the real Web App state (currently never set)
- [ ] Status → Network screen shows live SSID/IP/state instead of static values
- [ ] Home network row reflects the real connection state
- [ ] Settings gains Wi-Fi configuration (scan/select SSID, enter PIN/password, connect/disconnect)
- [ ] QR screen encodes the real URL/IP when Wi-Fi is up (currently always "Web App not configured")

## 2. AI screens

- [ ] Add a **Learn** action (AI Actions/Detail) that teaches the HuskyLens a new object ID
      (driver/service API `R_HUSKY_SVC_Learn` exists; needs a runtime command + UI entry)
- [ ] Add **Forget** for learned objects if Learn lands
- [ ] Decide scope for a second AI module (snapshot supports up to 4, runtime seeds only 1 HuskyLens):
      either probe/configure additional modules or document single-module as the product limit
- [ ] Board test with a real camera: 200 ms query loop, product counting, model switching,
      disconnect → offline state + AI programs stopped

## 3. Internationalization (EN / 繁體中文）

- [ ] Audit remaining dynamic `snprintf()` strings outside the pattern list on-device in TW mode
- [ ] Check for text overflow/clipping in narrow labels (Settings value column, Relay Details rows,
      AI Rules editor) and shorten translations where needed
- [ ] Audit EEZ static labels in `screens.c` that the adapter never overwrites, per screen, in TW mode
- [ ] Board test: switch EN ↔ TW on the glass, then reboot after Save Settings and confirm the choice persists

## 4. Missing Settings functions

- [ ] Edit device name in Settings (persisted via the Settings record)
- [ ] Edit relay names in the UI (persisted via the Settings record)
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
