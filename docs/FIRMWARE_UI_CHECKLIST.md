# Firmware & UI Checklist — Smart AI Relay v2 (RA6M5)

- Updated: 2026-12-26 · Branch: `feature/smart_relay_develop_ui` · Repo: `vlsihieu/smart_ai_relay_rvc`
- Per-item detail: `docs/IMPLEMENTATION_CHECKLIST.md` (batch/IDs) · `docs/TRACEABILITY.md`
- Build gate: `APP_DEMO_APP` + `APP_DEMO_LCDTEST` EXIT=0, **0 warnings** · Default selector `APP_DEMO_APP`
- Latest sizes: APP 427,268 / 5,088 / 254,028 · LCDTEST 15,880 / 0 / 7,452 (text/data/bss)

Legend: ✅ = code complete, clean build · ⏳ = waiting on hardware (HW) · 🔜 = later batch (D3–D6)

---

## 1. Firmware — done (Batch 1 + 2, code part)

### Core / Runtime / Engine
- ✅ 5 ms cooperative runtime: 16-entry command queue, throttled full-drop log/toast, UI command drain, service polling, toast/event, error log E100–E201
- ✅ Engine: relay arbiter SAFETY > MANUAL > RULE > SCHEDULE, pulses, per-relay safe state, global safety mode
- ✅ PLC/AI rules: AI ID/ANY, X1–X12 (ON/RISE/FALL/OFF), timers 1–60 s, rising-edge counters, X AND-mask, compares `> < = >= <=`, retentive timer/counter
- ✅ Programs (Office/Security/Night/Machine Access samples) + weekly schedule 3 slots/relay, next-action text
- ✅ App state machine BOOT/INIT/RUN/SAFE/ERROR/RESET + transition log, transition self-test

### Storage (RA6M5 internal Data Flash)
- ✅ Schema v3: split Program record (2,560 B/slot, A/B) and Settings record (512 B/slot, A/B), CRC32 + validation + readback
- ✅ Non-blocking save (one 64 B chunk per loop) — Save Program/Save Settings are independent, dirty markers throughout
- ✅ Boot load of the highest valid slot; both invalid → keep defaults + error status; factory clear
- ✅ Retentive timer/counter persisted in VBATT backup registers (magic/version/checksum)

### Protocols & hardware extensions
- ✅ **GENIE PC-LINK (D1-PROTO-004)**: STX/ETX frame parser + checksum, response/error encoders (`#`/`%`)
- ✅ **GENIE dispatcher + transport (D3-PROTO-004)**: full command set LR/LW/FR/FW/CR/CW/BR/BW/MR/ST/RU/CL/FC/MW/PA over RS485 19200 + USB (raw tap ring in `R_USB_SVC`, `R_APP_Usb_ReadRaw`); guards RUN (`2`) / secret (`3`) / range (`4`); ST/RU/CW-Q write via the runtime queue; BW R stages the RTC; on-target self-test `R_APP_Genie_SelfTest`
- ✅ **USB bridge port modes (OPEN-002 fixed)**: `R_USB_SVC_SetPortMode/GetPortMode` implemented (`EXTERNAL_RAW` leaves the RX ring to the bridge) + bridge break stub accepts registration; bridge links/initialises (runtime wiring is Batch 3, the APP uses the GENIE USB path)
- ✅ **SPI0 DTC TX (D2-DTC-001)**: `g_transfer_tx` instance in `ra_gen/hal_data` (activation `VECTOR_NUMBER_SPI0_TXI`), vector table 108 B @ `0x20000000`; async flush stays off (blocking fallback) pending HW test
- ✅ Dual watchdog: external (BD37 + 50 ms service) + internal FSP (`g_wdt0` ~210 ms, refreshed every 50 ms)
- ✅ Layering: UI/runtime only call service APIs (`R_DISPLAY_SVC_*`, `R_APP_Rs485_*`, `R_APP_Usb_*`...), never drivers directly
- ✅ On-target self-tests (CRC, GENIE parser+dispatcher, storage validation, state machine, PLC compare) via Diagnostics System Check

### Drivers & services (per-driver demos + services inside the APP)
- ✅ 7-key buttons (debounce/repeat/long-press) · 8 relay channels + pulse · inputs X1–X12
- ✅ DS1307 RTC (IIC0) · TFT display driver family (ILI9341 2.8" default, ILI9488/ST7796/ILI9486/HX8357D 3.5", ST7789 2.4") selected by `R_LCD_PANEL_SELECT` macro + XPT2046 touch (SPI0 20 MHz); 3.2" module identified at runtime via the LCDTEST 6-controller probe
- ✅ RS485 (Modbus RTU + raw) · dual-port USB CDC (+ raw tap for GENIE) · HuskyLens AI camera
- ✅ CJM410 WiFi driver/service + app controller (`r_app_wifi`) — ⚠️ **not yet wired into the runtime** (snapshot WiFi stays NOT_CONFIGURED) → Batch 3 below
- ⏳ USB bridge service is linkable (OPEN-002 fixed) but not called by the runtime yet — Batch 3

---

## 2. UI — done (Batch 1 + 2)

### 15 EEZ screens (generated `screens.c`, never hand-edited) + 3 dynamic adapter screens
| # | Screen | Status |
|---|---|---|
| 1 | Main Menu (6 tiles) | ✅ |
| 2 | Home (program/AI/relay/network/event) | ✅ + key cursor over the 5 shortcuts |
| 3 | Programs (list) | ✅ + paging (4 rows/page, all 20 slots reachable) |
| 4 | Program Detail | ✅ |
| 5 | Program Actions (Start/Stop/Enable) | ✅ |
| 6 | AI Modules | ✅ |
| 7 | AI Detail | ✅ |
| 8 | AI Actions (Test/View/Reconnect/Enable) | ✅ |
| 9 | Relay Control (8 cards + switches) | ✅ |
| 10 | Relay Schedule (week/day/time/enable editor) | ✅ |
| 11 | Status System | ✅ |
| 12 | Status Network | ✅ shows snapshot (WiFi backend in Batch 3) |
| 13 | Status Diagnostics (+ paged error history) | ✅ |
| 14 | Settings (list + Date&Time + Device Info + Display/Touch) | ✅ all 10 rows, Restart/Factory double-confirm |
| 15 | QR + rotating PIN (5 min) | ✅ display (Web backend in Batch 3) |
| 16 | Relay Details (dynamic): ON/OFF, safe state, safety, pulse | ✅ |
| 17 | AI Rules list + 21-field editor (dynamic) | ✅ |
| 18 | Program/Storage (dynamic): dirty markers, separate Save Program/Settings | ✅ |

### Interaction
- ✅ **Hardware-key cursor over the whole UI** (S1↑ S2↓ S3← S4→ S5 OK S6 Back S7 Front): cursor + highlight on every interactive surface; pure display pages use OK=advance, Back=return, Front=Main Menu
- ✅ **Touch**: LVGL indev + hit-testing, full-height footer zones, 4-corner affine calibration persisted at Data Flash `0x08001800` + test-dot overlay — ⏳ hardware verification pending (D2-TOUCH-001)
- ✅ **Input-mode macro** `APP_INPUT_MODE_SELECT` = `BOTH` (default) / `BUTTONS` / `TOUCH` — all three modes build clean; gating in runtime/adapter/lvgl_port
- ✅ **Siemens white/blue light theme** (2026-12-24): white cards, light blue-gray screen/footer, petrol-blue primary, dark-slate text; muted semantic colors; changed at adapter level only, generated screens untouched
- ✅ 2 s toasts, status bar on every screen (relay count/WiFi/AI/clock), RGB565 icon overlays, `*` dirty markers across the UI

---

## 3. Not done — waiting on hardware (Batch 2 HW)

- ⏳ Board rework: `BD37B34`→`BD37B28/29`, DS1307 3.3 V supply, 24 V input protection, relay snubber/MOV, USB ESD...
- ⏳ Test matrix D2-TEST-001A→K: LCDTEST red/SPI 20 MHz, touch 4 corners + footer taps, HOME stable >5–10 min, WDT fault reset ~0.2 s, X1–X12 at 24 V, Y1–Y8 + safe state, RTC/RS485/USB/WiFi/Husky, storage power-cut mid-save, save while pulsing/AI scanning
- ⏳ GENIE loopback with a real host tool (RS485/USB) · Enable async flush on a real board (currently blocking fallback + DTC TX)

## 4. Not started — Batch 3→6 (future roadmap)

- 🔜 **Batch 3**: wire WiFi into the runtime (D3-WIFI-001), HTTP/JSON API, WebSocket + PIN/session, Web UI, config backup/restore over Web
- 🔜 **Batch 4**: OTA bootloader + signed images, Web ladder/FBD editor + compiler, upload/download IDE, program file format + migration
- 🔜 **Batch 5**: hybrid C + Assembly (pipeline, hand-tuned asm, parity tests)
- 🔜 **Batch 6**: soak/EMC/thermal, security (PIN/credential policy/debug lock), production (fixture/test), user manual/release
