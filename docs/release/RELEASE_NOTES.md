# Release Notes — Smart AI Relay v2 (RA6M5)

| Item | Value |
|---|---|
| Release | Batch 1 + Batch 2 (firmware + UI code) |
| Date | 2026-12-24 |
| Branch | `feature/smart_relay_develop_ui` (commit `311d667`) |
| Build gate | `APP_DEMO_APP` + `APP_DEMO_LCDTEST`: EXIT=0, **0 warnings** |
| Sizes (text/data/bss) | APP 423,432 / 5,088 / 253,892 · LCDTEST 15,880 / 0 / 7,452 |
| Default selector | `APP_DEMO_LCDTEST` |

> Status: **code complete, clean build**. Hardware rework + real-board tests (D2-TEST-001A→K) are **not done yet**, so Batch 2 is not considered closed.

Sources: `docs/FIRMWARE_UI_CHECKLIST.md`, `docs/IMPLEMENTATION_CHECKLIST.md`, `docs/DEMO_DRIVERS.md`, `docs/ui/README.md`, `docs/modules/README.md`.

---

## 1. What this release delivers

### 1.1 Core / Runtime / Engine
- 5 ms cooperative runtime: command queue, UI command drain, service polling, toast/event, error log E100–E201.
- Relay arbiter with priority **SAFETY > MANUAL > RULE > SCHEDULE**, pulses, per-relay safe state, global safety mode.
- PLC/AI rule engine: AI ID/ANY, X1–X12 (ON/RISE/FALL/OFF), timers 1–60 s, rising-edge counters, X AND-mask, compares `> < = >= <=`, retentive timer/counter.
- Sample programs (Office / Security / Night / Machine Access) + weekly schedule with 3 slots/relay and "next action" text.
- App state machine BOOT/INIT/RUN/SAFE/ERROR/RESET + transition log + self-test.

### 1.2 Storage (RA6M5 internal Data Flash)
- Schema v3: separate Program record (2,560 B/slot) and Settings record (512 B/slot), A/B slots, CRC32 + validation + readback.
- Non-blocking save (64 B per loop); Save Program and Save Settings are independent; `*` dirty markers across the UI.
- Boot loads the newest valid slot; both slots invalid → keep defaults + report error; factory clear.
- Retentive timer/counter persisted in VBATT backup registers.
- Fixed `HOCO not stable` when opening Flash HP (disable `PRCR.PRC0` before clearing `HOCOCR.HCSTP`).

### 1.3 Protocols & hardware extensions
- **GENIE PC-LINK**: STX/ETX parser + checksum, response/error encoders.
- **GENIE dispatcher** with the full command set LR/LW/FR/FW/CR/CW/BR/BW/MR/ST/RU/CL/FC/MW/PA over **RS485 19200** and **USB** (raw tap); RUN/secret/range guards; on-target self-test.
- USB bridge port modes (`R_USB_SVC_SetPortMode/GetPortMode`), OPEN-002 fixed.
- SPI0 **DTC TX** (`g_transfer_tx`); async flush still disabled (blocking fallback) pending hardware test.
- Dual watchdog: external (BD37, 50 ms kick) + internal FSP `g_wdt0` (~210 ms).
- Strict layering: UI/runtime only call service APIs, never drivers directly.
- On-target self-tests (CRC, GENIE, storage, state machine, PLC compare) in Diagnostics → System Check.

### 1.4 Drivers & services
- 7 push buttons (debounce/repeat/long-press), 8 relays + pulse, 12 inputs X1–X12.
- DS1307 RTC (IIC0); TFT driver family (ILI9341 2.8" default; ILI9488/ST7796/ILI9486/HX8357D 3.5"; ST7789 2.4") selected via `R_LCD_PANEL_SELECT` + ID auto-detect + XPT2046 touch.
- RS485 (Modbus RTU + raw), dual-port USB CDC, HuskyLens AI camera.
- CJM410 WiFi driver/service + `r_app_wifi` (**not yet wired into the runtime**, see Known issues).

### 1.5 UI (LVGL 8.3 + EEZ)
18 screens: 15 EEZ screens + 3 dynamic (adapter) screens.

| # | Screen | Notes |
|---|---|---|
| 1 | Main Menu | 6 tiles |
| 2 | Home | program/AI/relay/network/event, cursor over 5 shortcuts |
| 3 | Programs | paging 4 rows/page, all 20 slots reachable |
| 4–5 | Program Detail / Actions | Start/Stop/Enable |
| 6–8 | AI Modules / Detail / Actions | Test/View/Reconnect/Enable |
| 9 | Relay Control | 8 cards + switches |
| 10 | Relay Schedule | week/day/time/enable editor |
| 11 | Status System | |
| 12 | Status Network | shows snapshot (WiFi backend in Batch 3) |
| 13 | Status Diagnostics | paged error history |
| 14 | Settings | 10 rows + Date&Time, Device Info, Display/Touch; Restart/Factory double-confirm |
| 15 | QR + rotating PIN (5 min) | display only (Web backend in Batch 3) |
| 16 | Relay Details (dynamic) | ON/OFF, safe state, safety, pulse |
| 17 | AI Rules (dynamic) | list + 21-field editor |
| 18 | Program/Storage (dynamic) | dirty markers, separate Save Program/Settings |

Interaction:
- **Hardware-key navigation across the whole UI**: S1↑ S2↓ S3← S4→ S5 OK, S6 Back, S7 Front (to Main Menu).
- **Touch**: LVGL indev, full-height footer hit zones, 4-corner affine calibration stored at Data Flash `0x08001800` + test dot.
- `APP_INPUT_MODE_SELECT` macro = `BOTH` (default) / `BUTTONS` / `TOUCH`.
- **Siemens white/blue** light theme (adapter-level only, `screens.c` untouched).
- 2 s toasts, status bar on every screen (relay count/WiFi/AI/clock), RGB565 icons.

### 1.6 Documentation
- UI docs split into `docs/ui/` (one file per screen + input/navigation + theme).
- Module docs `docs/modules/01..13`, `DESIGN_OVERVIEW.md`, `TRACEABILITY.md`, hardware test plan.

---

## 2. What can be demoed

Each build runs exactly **one** demo, selected by the `APP_DEMO_SELECT` macro in `src/applications/inc/r_app_config.h` or via the script:

```powershell
cd <repo>\e2studio
.\scripts\demo.ps1 list
.\scripts\demo.ps1 relay -Flash    # build + J-Link flash + reset
```

> `demo.ps1` has no `app` key. To run the full app: set `#define APP_DEMO_SELECT APP_DEMO_APP` in `r_app_config.h`, then run `make all -j8` (in `Debug`) or the VS Code task **Build RA6M5 (make all)**. Restore `APP_DEMO_LCDTEST` after the demo.

Logs are shown via **SEGGER J-Link RTT Viewer** (device `R7FA6M5BH`, SWD 4 MHz, channel 0).

### 2.1 Main demo — Full app (`APP_DEMO_APP`)
Suggested script (~10 minutes):
1. **Boot**: lands on Home; RTT logs `[D2][WDT] enabled`, `Flash ready`; state machine goes BOOT→INIT→RUN.
2. **Key navigation**: S1–S4 move the cursor, S5 OK, S6 Back, S7 to Main Menu; walk through all 18 screens.
3. **Relay Control**: toggle Y1–Y8 from the UI; open Relay Details to configure pulse and safe state.
4. **Relay Schedule**: create a weekly slot, see "next action" on Home.
5. **Programs**: page through 20 slots, Start/Stop/Enable a sample program (Office/Security…).
6. **AI Rules**: create a rule (e.g. X1 RISE → Y2 on for a 5 s timer, or AI ID → relay) in the 21-field editor and watch the relay react.
7. **Storage**: change config → `*` dirty marker appears → Save Program / Save Settings → reset the board → config is restored.
8. **Diagnostics → System Check**: run self-tests (CRC, GENIE, storage, state machine, PLC compare) and view error history.
9. **Settings**: Date&Time, Device Info, Display/Touch (4-corner calibration + test dot), Restart/Factory (double-confirm).
10. **QR screen**: QR + PIN rotating every 5 minutes.
11. **GENIE PC-LINK** (if a host tool is available): send MR/ST/RU over RS485 19200 or USB CDC.

### 2.2 Per-driver demos

| Macro | Demo | Required hardware | Behavior / RTT log |
|---|---|---|---|
| `APP_DEMO_BUTTON` | 7 buttons S1..S7 | RA6M5 board | `ON`/`OFF`/`CLICKED`, hold >1 s `LONG_PRESSED`, long hold `REPEAT` |
| `APP_DEMO_RELAY` | 8 relays Y1..Y8 | Board (+ optional load/lamp) | Sequence ON 400 ms/OFF 150 ms, ALL ON, ALL OFF, Y1 pulse 300 ms |
| `APP_DEMO_IOPIN` | 12 opto inputs | X1..X12 pin config | `changed/rising/falling/active`, `pulse_count` every 1 s |
| `APP_DEMO_DISPLAY` | LCD + GFX + touch | LCD module on SPI0 + XPT2046 | Title, 3 RGB boxes, shapes, `TOUCH ME` button; logs `PRESSED x,y`, `Button hit #n` |
| `APP_DEMO_RTC` | DS1307 + NVRAM | DS1307 + CR2032 battery | ISO-8601 time every second, boot counter increments per reset |
| `APP_DEMO_RS485` | Half-duplex RS485 | USB-RS485 adapter | TX `PING` every 3 s; PC sends `PING` → `PONG` |
| `APP_DEMO_CAMERA` | HuskyLens | HuskyLens on SCI7 | `HuskyLens ready`, logs `count`, `BLOCK`/`ARROW` when an object/face is shown |
| `APP_DEMO_WIFI` | CJM410 SoftAP + TCP | CJM410 on SCI6 | AP `RA6M5-DEMO` / `1234567890`, TCP `192.168.4.1:5000`, `PING` → `PONG` |
| `APP_DEMO_USB` | USB CDC-ACM | USB HS port | Banner on COM open, `PING` → `PONG`, other lines → `ECHO: ...` |
| `APP_DEMO_UI` | LVGL + EEZ | Same as `display` | Boots into HOME, auto-advances screens every 4 s, logs screen names |
| `APP_DEMO_LCDTEST` | LCD diagnostic | LCD module | Probes 6 controllers by color (RED=ILI9341, GREEN=ST7789, BLUE=ST7796, YELLOW=ILI9488, MAGENTA=ILI9486, CYAN=HX8357) |

---

## 3. Known issues / limitations

- **WiFi not wired into the runtime**: Status Network always shows `NOT_CONFIGURED` in the full app (the standalone WiFi demo still works). → Batch 3.
- **QR/PIN is display only**, no Web backend yet. → Batch 3.
- USB bridge service links but is not called by the runtime yet. → Batch 3.
- SPI async flush (DTC) is disabled; blocking fallback is used until board testing.
- Touch not yet verified on a real board (D2-TOUCH-001); hardware keys are the primary input path.
- `APP_DEMO_IOPIN` stops with a warning by default if FSP has no X1..X12 pins assigned (OPEN-001).
- `configuration.xml` (pin tab) still contains the legacy EK definition: open/refresh the project in e2studio before Generate to avoid overwriting the config.
- GENIE not yet loopback-tested with a real host tool (RS485/USB).

## 4. Pending — waiting on hardware (Batch 2 HW)

- Board rework: `BD37B34` → `BD37B28/29`, 3.3 V supply for DS1307, 24 V input protection, relay snubber/MOV, USB ESD.
- Test matrix D2-TEST-001A→K: LCDTEST/SPI 20 MHz, touch 4 corners + footer, HOME stable >5–10 min, WDT reset ~0.2 s, X1–X12 at 24 V, Y1–Y8 + safe state, RTC/RS485/USB/WiFi/Husky, power cut during save, save while pulsing/AI scanning.

## 5. Roadmap

| Batch | Scope |
|---|---|
| 3 | Wire WiFi into the runtime, HTTP/JSON API, WebSocket + PIN/session, Web UI, config backup/restore over Web |
| 4 | OTA bootloader + signed images, Web ladder/FBD editor + compiler, IDE upload/download, program file format |
| 5 | Hybrid C + Assembly (pipeline, hand-tuned asm, parity tests) |
| 6 | Soak/EMC/thermal, security (PIN/credentials/debug lock), production (fixture/test), user manual/release |
