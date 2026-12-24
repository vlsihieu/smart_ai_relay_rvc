# Smart AI Relay (RA6M5) - Product Development Plan

- Date: 2026-12-22
- Repo: `D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio`
- Hardware: Renesas RA6M5 Smart Relay V2 board, 8 relay outputs, 12 opto inputs X1-X12, 7 buttons, DS1307 RTC, HuskyLens UART, CJM410 Wi-Fi UART, RS485, USB CDC, 2.8" ILI9341 320x240 + XPT2046 touch.
- Related docs:
  - `docs/design/SMART_AI_RELAY_UI_SCENARIO.md` - UI behavior / current as-built state.
  - `docs/design/SMART_AI_RELAY_UI_PLAN.md` - UI/PL interface implementation history.
  - `docs/DEVELOPMENT_GUIDE.md` - coding/build/review workflow.
  - `docs/modules/*.md` - per-module design.
  - Context note: `D:\workspace\context\smart_relay_rvc\2026-12-22.md`.

## 0. Current baseline (start of product plan)

Already implemented and build-verified (0 warnings, APP 361.964 text / 240 data / 229.244 bss; LCDTEST 14.684 / 0 / 7.280):

- Drivers/services: button, relay, iopin, ILI9341/touch, DS1307 RTC, RS485, HuskyLens, CJM410 Wi-Fi transport, USB CDC; strict layer split driver -> service -> application.
- Bare-metal runtime: measured elapsed loop, command queue, service polling, AI poll 200 ms, RTC 1 s, schedule engine, diagnostics, error log.
- Engine: 8-relay arbiter SAFETY > MANUAL > RULE (program OR AI rule) > SCHEDULE, per-relay safe state, global safe mode, pulses, 4 sample programs, 3 weekly schedules/relay.
- AI/PLC rules: 8 editable rules covering AI ID/ANY, inputs X1-X12 ON/RISE/FALL/OFF, timers 1-60 s, edge counters, Follow/Pulse actions.
- UI: 15 EEZ screens + 3 dynamic screens (Relay Details, AI Rules, Program/Storage), state machine, pre-rendered icon overlays, partial redraw, SysTick/WFI, zero-copy flush for native 320x240, SPI0 20 MHz on PLL 160 MHz CPU.
- SPI0 DTC TX instance wired in `ra_gen/hal_data.c` (2026-12-24, D2-DTC-001: `g_transfer_tx`, activation `VECTOR_NUMBER_SPI0_TXI`); async flush still disabled (`R_ILI9341_ASYNC_ENABLE=0`, `LVGL_PORT_ASYNC_FLUSH=0`) as the blocking fallback pending hardware validation.

Known gaps at baseline (updated 2026-12-24 — Flash persistence and WDT have since landed in Batch 2):
- Web App/HTTP/WebSocket, OTA/bootloader, PIN/security. (Flash persistence via storage schema v3 and both watchdogs were completed in Batch 2.)
- General PLC instruction set is partial (multi-input AND mask, compare operators and retentive timer/counter landed in D1-PLC-002; OR/NOT block forms, math and PID remain open).
- Touch calibration (OPEN-009) and new 2.8" ILI9341 color/rotation still need real-board verification.
- DTC TX is wired (2026-12-24); async LVGL flush on top of it is not yet enabled/validated on hardware.
- **Program storage (implemented 2026-12-22, schema v3)**: programs, rules, schedules, safe state, relay names and settings persist in internal Data Flash A/B records (see section below and Phases 1/3/5/8). Project file exchange for the Web IDE remains Batch 4.

## 0.1 Program storage requirement (persistent programs - mandatory)

Goal: user-created PLC programs and configuration survive power-off/reset and can be saved/restored from TFT, Web UI and Web IDE.

What must be stored:
- Program slots (up to 20 programs x 20 WHEN-IF-THEN blocks each): name, enabled flag, blocks/instructions, schedule text, AI dependency flags, relay masks, version/CRC.
- AI/PLC rules (8 slots): source/target, min count, relay, action, pulse/period, enabled; input inversion config.
- Weekly schedules (8 relays x 3 slots), relay names, safe-state mask, pulse presets.
- Device settings: device name, Wi-Fi credentials/AP-STS mode, Web PIN/session policy, display/touch calibration constants, language.
- Optional retentive runtime state: timer/counter current values, last run/cycle counts, last event/error log (policy selectable; default persist config + program, retain only explicitly retentive counters).
- Default/factory program set stored separately as read-only image.

Storage design:
- Target medium: RA6M5 data flash for compact config, or external OSPI/QSPI flash for programs + Web assets + OTA staging/backup (preferred when external flash present). Phase 1 must verify the actual memory available on the schematic.
- Two-slot A/B record store with magic, schema version, payload length, sequence number, CRC32; atomic commit: write inactive slot -> readback + verify CRC -> mark active; power loss during write keeps old slot valid; fallback to factory defaults if both invalid.
- Wear/erase strategy: only write on explicit Save or debounced config change; avoid writes on every scan; optional journal/ring for event log.
- Save behaviour: non-blocking/chunked write from runtime state machine (do not block UI/relay scan); UI/Web shows Saving / Saved / Failed + error code; status survives 3 s toast.
- API/service: `r_storage_service` (init/load/save default/validate/erase), model serialization/deserialization in application layer, storage version/migration table; boot loads config/programs before engine start and applies them.
- TFT: add Save Programme/Save Settings action + dirty indicator; Web UI: upload/download/restore/backup buttons; Web IDE: project download/upload/validate; all share same JSON/binary schema.
- Parse/validate before committing: reject invalid program (duplicate/empty blocks, bad relay/timer/counter ranges) with error list; keep active config unchanged.
- OTA separation: user programs/config in dedicated partition, firmware A/B in separate partition; OTA failure must not erase valid programs; factory reset restores default programs/config and clears credentials.

Acceptance:
- Create/edit program + rules + schedule -> Save -> power-cycle -> exact restore; corrupt/partial image falls back to previous/factory slot; invalid upload rejected; storage write does not break relay pulse/scan timing; TFT + Web + IDE see same stored project.

## 1. Product goals / non-functional targets

- Deterministic scan: 5 ms base loop for I/O + rules; RTC 1 s; UI refresh 100-200 ms; event response < 100 ms.
- UI: boot to HOME < 1.5 s; input latency < 100 ms; smooth partial updates; no blocking > 10 ms in main loop except explicitly bounded init/program commands.
- PLC behavior: complete WHEN-IF-THEN with AND/OR/NOT, compare, timers, counters, input events, AI events; retentive state; safe state; online monitor/force only in maintenance mode.
- Reliability: config in Flash with CRC/version/backup; watchdog; brownout/reset recovery; relay safe outputs before reset; error log.
- Connectivity: local Wi-Fi Web App (SoftAP/STA) + HTTP/WebSocket; project upload/download; OTA with validation/rollback.
- Maintainability: driver/service/app layers, strict warnings clean, both APP_DEMO_APP and APP_DEMO_LCDTEST builds, docs updated per phase, hardware test traceability.

## 2. Phase roadmap

| Phase | Name | Outcome | Exit gate |
|---|---|---|---|
| 1 | Drivers (all drivers, code later) | Complete, tested driver + service layer for all peripherals, including Flash/OSPI/DMA-ready display and WDT hooks | Driver test matrix passes on real board; no app logic in drivers |
| 2 | UI | Complete TFT HMI, smooth, calibrated, all pages and dynamic screens usable | UI scenario checklist passes on new 2.8" ILI9341 + touch |
| 3 | Lower-layer product logic | Complete PLC engine, storage, comm/API backend, safety/WDT, diagnostics | Lower logic feature complete + automated/bench tests |
| 4 | Web UI | Internal Web App for monitoring/config/basic control | Web App works over CJM410 SoftAP/STA without cloud |
| 5 | IDE + OTA/debug/Ladder (hybrid target) | Web IDE with ladder/FBD programming, upload/download, OTA, debug/monitor; supports C and hybrid C+Assembly build artifacts | Program created in IDE runs on MCU; OTA update/rollback verified |
| 6 | Hybrid C + Assembly | Reproducible mixed C + Assembly build: C for FSP/BSP, LVGL, Web/network, OTA, complex logic; assembly for critical modules (startup/ISR/scan/SPI/relay/ladder inner loop); optional full-asm gate | Hybrid image passes C-reference test suite; ABI and timing verified |
| 7 | Web IDE + Hybrid/Assembly | IDE/OTA/debug integrated with hybrid (and optional full-asm) firmware image + program storage | End-to-end ladder upload, monitor, OTA, rollback on hybrid target |
| 8 | Product finalization | Validation, reliability, security, production package, docs | Release checklist signed; production image + manual |

## Phase 1 - Drivers (all drivers, code later)

Goal: lock hardware abstraction and make every peripheral production-ready before UI/feature freeze.

Scope:
- Core drivers: button, relay, iopin, display ILI9341 + XPT2046 touch, RTC DS1307, RS485, HuskyLens UART, CJM410 Wi-Fi UART, USB CDC.
- Add missing drivers/services required by PLC/Web/OTA/Program Storage: internal Data Flash or external OSPI/QSPI storage (read/write/erase/CRC, A/B slots), hardware WDT (r_wdt), optional ADC/PWM only if schematic uses them, backlight control if wired.
- **Program storage driver foundation**: storage read/write/erase API, partition map (config/program/factory defaults/OTA staging), CRC/hash verification, power-loss safety test; expose to `r_storage_service` in Phase 3.
- Display path: enable FSP DTC TX for SPI0, integrate with `R_ILI9341_WriteRawStreamAsync` + `R_DISPLAY_SVC_BlitRgb565Async`; keep blocking fallback. Verify 20 MHz SPI; provide config fallback to 13.3/8 MHz.
- Touch: calibrate 4 corners, store calibration constants, verify IRQ edge and bit-bang timing at 160 MHz.
- Driver standards: no blocking waits without timeout, idempotent close/reopen, error codes, ISR safety, pin/config documented, no app/UI calls inside drivers/services.
- Tests: standalone demo (`APP_DEMO_*`) + hardware test checklist for each driver; record pass/fail and scope traces for SPI/I2C/UART.

Deliverables:
- `src/drivers/**`, `src/services/**`, FSP config and pin map review.
- Driver test report in `docs/` and updated module docs.
- `R_ILI9341_ASYNC_ENABLE`/DTC result (enabled or documented fallback).

Acceptance:
- Every driver builds clean in APP and LCDTEST (or is GC-excluded in LCDTEST as expected).
- Relay Y1-Y8, inputs X1-X12, LCD 2.8" ILI9341, touch 4 corners, RTC set/read, RS485 loopback, HuskyLens probe/query, CJM410 AT probe, USB CDC enumerate all pass.
- No direct driver calls from `src/ui/core/**` or `src/applications/**` runtime/adapter (demo files excepted and documented).

## Phase 2 - UI

Goal: finish TFT HMI as a product-quality PLC operator panel.

Scope:
- All 15 EEZ screens + dynamic Relay Details / AI Rules polished with icon set; no fade on navigation; partial redraw.
- Complete PLC rule editor: multi-input AND/OR/NOT logic, compare, timer/counter params, program select/edit, online status.
- Touch calibration UI/saved calibration; verify rotation/INVON/BGR on 2.8" panel.
- Screen state machine audit: every screen has back/soft/hint behavior, no unreachable screen, toast/overlay rules, watchdog-safe refresh.
- Diagnostics: live input X1-X12, relay state/cycle count, AI detections, Wi-Fi/socket status, error log/ACK/clear; firmware update screen wired to OTA status.
- Performance: UI refresh budget, no unbounded label allocations, verify frame/response targets with SysTick/LVGL.

Deliverables:
- `r_ui_adapter.c`, UI scenario doc, screen checklist, calibration constants in `r_touch.h`, icon assets.
- Bench test log/screenshots (when display/touch available).

Acceptance:
- UI checklist in `SMART_AI_RELAY_UI_SCENARIO.md` passes on hardware; touch 4 corners and all screen navigation pass; UI stays responsive under relay/AI traffic.

## Phase 3 - Integrate full product logic (lower layer)

Goal: complete lower-layer PLC/product behavior independent of Web UI.

Scope:
- PLC instruction set: complete multi-input AND/OR/NOT, comparison (>, <, =, >=, <=), timer/counter modes (on-delay, off-delay, pulse, retentive), edge triggers, math/scale if required, program stop/start/latch, reset counter/timer.
- Program model: create/delete/rename/validate up to 20 programs, 20 blocks/program; rule execution deterministic, scan diagnostics, simulate/force mode for commissioning only.
- **Program storage implementation** (section 0.1): `r_storage_service` + `r_app_storage` serializer/deserializer, A/B slots, CRC32, schema version/migration, factory defaults, load on boot before engine start, chunked non-blocking save from runtime, save status/error events, TFT Save Programme/Save Settings commands, Web/IDE upload/download/backup/restore shared schema. Store programs, AI/PLC rules, schedules, relay names, safe state, pulse presets, device/Wi-Fi/touch calibration settings; optional retentive counters/timers.
- Storage: Flash config schema/version/CRC/backup/defaults as above; wear-safe strategy; factory reset clears config/programs/credentials and restores defaults; invalid upload rejected without overwriting active slot.
- Communications backend: CJM410 Wi-Fi state machine (SoftAP/STA), TCP/HTTP/WebSocket server, JSON/binary API, upload/download config/program, session PIN auth; USB CDC maintenance channel.
- Safety/reliability: WDT, fault handling, brownout/reset reason, safe outputs on fault/reset, error codes; keep AI offline behavior.
- AI module: algorithm selection/learn/forget/save/load model integration if required; map result confidence/ID/count into rule triggers.

Deliverables:
- Engine/model/storage/network services, API spec, Flash map, test scripts.
- Traceability matrix (requirements -> code -> test).

Acceptance:
- All PLC instructions pass unit/bench tests; power-cycle restores configuration; upload invalid config rolls back; Web/API endpoints pass contract tests; watchdog test resets safely.

## Phase 4 - Web UI

Goal: local Web App (no cloud) for laptop/phone.

Scope:
- Responsive HTML/CSS/JS app served from MCU/Flash or external flash: Dashboard, relay control/status, input monitor, AI module status, schedules, AI/PLC rules, diagnostics/history, settings/backup/restore.
- **Program storage UI/API**: list/load/save/delete/upload/download programs; Save to Device (Flash), Backup project file, Restore; show active slot/version/CRC status and save progress; confirm before factory reset.
- Login with temporary PIN/QR (2-5 min lifetime), session timeout, permission guard.
- Live monitor via WebSocket or efficient polling; status updates < 500 ms; remote manual relay/safe-state commands with confirm.
- Project/config upload/download; JSON schema validation; progress/error reporting; validation errors returned before device commit.
- Build asset pipeline: minified/gzip/binary embedded assets, cache headers, browser compatibility.

Acceptance:
- Phone + laptop connect via SoftAP/STA, login, view live state, control relay, edit schedule/rules, upload config, view diagnostics; offline/online reconnect robust; no external cloud dependencies.

## Phase 5 - IDE + MCU OTA/debug/Ladder

Goal: browser IDE for programming and maintaining the PLC/MCU.

Scope:
- Ladder/FBD/ST-like editor: block library (WHEN, IF, AND, OR, NOT, compare, timer, counter, AI event, relay), drag/drop canvas, properties panel, validate, simulate, compile to MCU bytecode/config.
- Online monitor/debug: live rung/coil state, forced values only in maintenance mode, trace/event log, download/upload program, versioning.
- Firmware OTA service: image packaging with header/version/hash/signature, staging in external flash/data flash, bootloader dual-bank or recovery path, rollback on failed boot; progress/resume; never brick.
- Firmware target abstraction: the IDE/OTA tools consume the same ELF/HEX/BIN + `.map`/symbols for pure-C, hybrid C+Assembly and optional full-Assembly images; build manifest records `C`, `C+ASM`, `ASM` mode.
- Program storage integration: Save to Device (atomic A/B slot commit), backup/restore project, read active config/program version, validate before write; firmware OTA partition kept separate from user program/config partition.
- Hybrid C+Assembly image support: assembly modules export C-callable AAPCS wrappers/headers; linker script and map file include `asm` symbols for Web debug monitor; OTA package builder handles mixed object list from Phase 6.
- Debug channel: RTT/log export, diagnostics snapshot, fault dump, optional SWD-safe service mode; symbol map parser maps ladder tags/variables to MCU memory or rule slots.
- Security: signed firmware, PIN/session, anti-rollback policy.

Acceptance:
- Create/edit/validate/simulate/download ladder program from browser; it runs on MCU with live monitor; OTA through Wi-Fi updates firmware and rolls back intentionally broken image; field recovery via USB/programmer documented.

## Phase 6 - Hybrid C + Assembly (revised plan; no full hand rewrite by default)

Goal: MCU firmware uses assembly where it adds real value while keeping C for maintainability; deliver a reproducible **C + Assembly mixed build** and optionally a full-assembly variant behind a build switch.

Decision:
- **Keep in C**: FSP/BSP startup glue, all drivers/services, LVGL 8.3 + EEZ screens + UI adapter, CJM410/HTTP/WebSocket/JSON/OTA, ladder compiler/VM high-level logic, complex PLC instruction decoding.
- **Write/tune in Assembly** (hand-written `.S` or compiler `-S` audited): SysTick/timer ISR, critical UART/SPI/DMA ISR paths, display flush hot loop, relay pulse/scan inner loop, input edge/debounce hot path, CRC32/checksum, optional ladder VM dispatch inner loop, boot/startup handoff if required.
- **Optional full-assembly gate**: compiler-generated assembly (`-S`) for entire C codebase as reproducible build artifact; hand-optimizing LVGL/FSP/Web stack is NOT the default (high cost/risk). Only pursue full hand-assembly if an explicit product requirement/phase gate is signed.

Architecture / ABI rules:
- Mixed image linked by same GCC toolchain/linker script; C headers declare `extern` functions/variables; assembly follows AAPCS (args r0-r3, return r0, callee-saved r4-r11, stack 8-byte alignment), preserves FPU/IT state, documents clobbers.
- Build switch per module, e.g. `R_APP_USE_ASM_SYSTICK=1`, `R_APP_USE_ASM_SPI_FLUSH=1`, `R_APP_USE_ASM_RELAY=1`; C reference fallback always buildable.
- Assembly modules live in `src/asm/` with `.S` files + C headers; exported symbols in `.map` and ELF for Web IDE debug/monitor; unit/bench tests compile both C and asm variants.
- Build pipeline: C reference build -> mixed C+asm build -> full compiler-generated asm build (optional); compare functional tests, flash text/rodata/bss, stack high-water, cycle timing.

Stages:
- 6A: toolchain/pipeline + linker/map/symbol export + parity harness.
- 6B: implement/tune critical asm modules; keep C fallback; measure real boot/scan/flush/relay timing.
- 6C (optional gate): full compiler-generated assembly build; decide if hand-rewrite needed based on metrics.

Acceptance:
- Mixed C+Assembly image boots and passes full regression (driver, UI, PLC, Web/OTA/program storage); C fallback and asm paths functionally identical; timing/size targets recorded; ABI/ISR clobber reviewed; optional full-asm target passes same suite.

## Phase 7 - Integrate Web App IDE with Hybrid C + Assembly firmware

Goal: end-to-end IDE/OTA/debug/program-storage against the hybrid C + Assembly image (and optional full-assembly image).

Scope:
- Compiler/toolchain integration for firmware image versioning, ELF/HEX/BIN + map/symbol parsing for live debug, download/upload of ladder config/programs, OTA image generation from hybrid build artifacts.
- Online monitor mapping ladder tags/variables to MCU memory/rule slots; diagnostics/fault dump back to IDE; read/write active program storage slot via API; backup/restore project files containing ladder + config.
- Hybrid build manifest (`C`, `C+ASM`, `ASM`) identifies target in OTA/IDE; debug info for asm modules available via ELF/map; same Web IDE view works for both.
- Regression suite over Web IDE + hybrid target; rollback and recovery tests; program storage integrity across OTA/IDE downloads.

Acceptance:
- A ladder program built/uploaded from Web IDE runs on hybrid firmware; OTA from Web IDE updates hybrid image with rollback; debug symbols/monitor match C and asm symbols; program save/restore works across power cycle and OTA; all Phase 5 acceptance tests pass on hybrid target; optional full-asm target passes same tests.

## Phase 8 - Finalize product

Goal: production-ready Smart AI Relay.

Scope:
- Full system validation: hardware/software integration, long-run soak, power cycling, EMC/thermal/electrical tests, relay/pulse timing, SPI/touch endurance, brownout and watchdog recovery.
- Security hardening: credential storage, PIN policy, signed OTA, secure debug lock, no test backdoors.
- Manufacturing: release binary/hex, production flashing procedure, serial/UID programming, factory test firmware, labels/packaging.
- Documentation: user manual, quick start, installer/Web App guide, API/IDE manual, release notes, service/repair guide.
- Release management: version tag, checksum, known issues, support/update plan.

Acceptance:
- Production release checklist signed; factory flashing/test passes; field update/rollback verified; docs and traceability complete.

## Cross-phase risks / decisions

- **Phase 6 cost/risk**: rewriting all C (including LVGL/FSP) in assembly is not recommended for maintenance; decide with stakeholder before Phase 6 whether "assembly" means full hand-written or assembly build target + critical hand-tuned routines.
- **Hardware availability**: many items (touch calibration, SPI 20 MHz, DTC, Flash/OSPI, Wi-Fi, OTA) require real board/probe and must not be declared done from build-only evidence.
- **FSP regeneration**: `ra_gen/bsp_clock_cfg.h`, `ra_gen/hal_data.c`, `configuration.xml` were manually updated (PLL 160 MHz, SPI 20 MHz); regenerating FSP overwrites them. Add FSP config checklist to every phase.
- **Memory budget**: LVGL heap 192 KB + app snapshot + network/Web/OTA buffers; Phase 3/4/5 need RAM/flash budget review before adding TCP/Web/IDE buffers.
- **Layer rule**: UI never calls drivers directly; UI posts runtime commands; services wrap drivers; drivers only hardware access.

## Program storage + Hybrid C/Assembly locked notes (2026-12-22)

- Program storage design locked in `docs/design/PROGRAM_STORAGE_DESIGN.md`; add FSP Flash/OSPI driver stack in Phase 1, `r_storage_service` + `r_app_storage` in Phase 3, Web/IDE upload/download/backup in Phase 5, factory defaults in Phase 8. Program storage is mandatory and separate from OTA firmware partitions.
- Phase 5/6/7 revised to **Hybrid C + Assembly**: C keeps FSP/BSP, LVGL/EEZ/UI, Web/HTTP/WS/OTA, ladder compiler/VM and complex logic; Assembly is hand-tuned `.S` or audited compiler `-S` for critical ISR/scan/relay/SPI DMA/ladder dispatch, using AAPCS ABI, C headers/wrappers, same linker script; ELF/map/symbol export for Web IDE. Full hand-rewrite of LVGL/FSP is optional gate only (not default).
- Google Drive design reference folder (`GENIE_MAP`) could not be read via plain web fetch (Google login/JS); files need to be attached/exported for review before incorporating into plan.

## Locked code implementation order (start here)

1. **WP0 hardware gate**: flash LCDTEST -> ILI9341 red, touch 4 corners, APP_DEMO_APP HOME; confirm PLL160/SPI20 stable.
2. **WP1 storage driver**: add FSP Flash/Data Flash or OSPI/QSPI stack; driver read/write/erase + partition map + CRC/power-loss tests.
3. **WP2 storage service**: `r_storage_service` A/B slot commit + `r_app_storage` TLV serialize/deserialize/validate/defaults; boot load; chunked save; snapshot save status/error; runtime commands `R_APP_CMD_SAVE_CONFIG` + diagnostics.
4. **WP3 PLC engine**: complete AND/OR/NOT/compare/math/retentive timer-counter instructions; program validation; save/restore program slots.
5. **WP4 communication/API**: CJM410 SoftAP/STA state machine, lightweight TCP HTTP/WS server, JSON API for status/config/program/storage/PIN.
6. **WP5 Web UI**: dashboard/config/schedule/rule/program save/backup/restore/auth.
7. **WP6 Web IDE + OTA + Ladder** (hybrid build manifest C / C+ASM / ASM, bootloader A/B or OSPI staging + rollback).
8. **WP7 hybrid Assembly critical modules** (Systick/ISR/scan/relay/SPI DMA/ladder dispatch) with C fallback + parity tests; optional full-asm gate.
9. **WP8 integration/validation/release**: bench/soak/power-cut/OTA/program-storage tests, production flashing, docs, security.
## Design reference: GENIE PLC documents (studied 2026-12-22)

Reference folder contents were downloaded/read (text extracted from Word 97 .doc): GENIE_MAP, GENIE_COMM, GENIE_FUN_X9, GENIE_KEY_x8, IM3102V15, GENIE 編碼x01/x02, GENIE 解網路原則x02. Detailed notes: `docs/design/GENIE_DESIGN_REFERENCE.md`.

Key adoptions to plan:
- Use GENIE-like ladder/function-block model as canonical compact PLC representation: NO/NC contacts, D/d differential contacts, normal/S/R/P outputs, grid AND/OR connections, internal relays M, timers T, counters C, RTC R, analog compare G, text H; pages (15-20) and 10/20-point model variants.
- Program storage schema maps ladder pages + function blocks + presets/current values + coil/status bits into compact binary record (inside `PROGRAM_STORAGE_DESIGN.md` A/B record) plus JSON conversion for Web UI/Web IDE.
- Add GENIE-compatible PC-LINK ASCII protocol layer (STX 02h ... ETX 03h, checksum, 400 ms timeout, 2 retries, error codes 1..4, 19200 8N1 over RS485/USB) for ladder page read/write, function block read/write, coil status read/write, block status read/write, mode read/stop/run, memory clear, password/secret mode. Keep modern JSON/WebSocket API sharing same command semantics.
- Enforce RUN/STOP edit protection and secret/maintenance mode password from reference design: no ladder/function-block write while RUN; writes go through runtime command queue + storage A/B commit.
- TFT Phase 2/5 adds GENIE-style keypad ladder/function-block editing flow (SEL/arrows/OK, page/line, coil/input status, RUN/STOP, password/secret mode) alongside Web IDE drag-drop; Phase 6 hybrid C+asm remains unchanged for RA6M5 but ladder VM dispatch is a candidate hand-tuned assembly module.
- Phase 5 ladder/IDE and Phase 7 Web integration must use GENIE-style compact program bytecode/image; OTA handles firmware only, program/config stored separately in A/B slots.

Updated implementation order with program storage/legacy reference:
1. WP0 hardware gate (LCDTEST red, touch 4 corners, APP_DEMO_APP HOME, PLL160/SPI20 stable).
2. WP1 storage driver (Flash/OSPI) + partition map.
3. WP2 storage service/app serializer (A/B, CRC, JSON converter, GENIE ladder/function-block schema) + Save/Restore/Factory default + TFT/Diagnostics status.
4. WP3 PLC engine complete ladder/function-block semantics (coil types, contacts, D/d, grid AND/OR, T/C/R/G, RUN/STOP/secret mode) + validation.
5. WP4 communication: GENIE PC-LINK protocol compatibility layer + CJM410 HTTP/WS JSON backend/API; shared command handlers.
6. WP5 Web UI + Web IDE/ladder editor + program storage upload/download/backup.
7. WP6 OTA bootloader/staging/rollback with separate firmware/program partitions.
8. WP7 Hybrid C+Assembly critical modules + ELF/map/symbol manifest.
9. WP8 integration/validation/release (power-cut, protocol conformance with PC simulator/host tool, soak/EMC, manufacturing).

## Implementation progress - 2026-12-22 (D1/D2 code)

- **Batch 1 + Batch 2 firmware/code: DONE** (build gate 0 warnings; selector restored `APP_DEMO_LCDTEST`).
- Storage: real RA6M5 internal Data Flash A/B (`0x08000000`/`0x08001000`, 4 KB/slot), FSP 6.5.0 `r_flash_hp`, record schema v2 2600 bytes / 41 blocks, boot restore, readback CRC verify, factory clear, mock removed.
- Hardware services: external WDT `r_wdt_ext` on P206/P205 (50 ms runtime service + flash-safe kicks + pre-reset disable); generated pin config for custom board (X1-X12, WDT, RTC IIC0 P400/P401); RTC transport IIC1 -> IIC0; X1/X3 swap fixed.
- PLC rule engine `D1-PLC-002`: AND mask X1-X12, compare `> < = >= <=`, retentive timer/counter, 21-field scrolling TFT editor; schema v2 persists new fields.
- UI `D1-UI-003`: dedicated dynamic Program/Storage screen (18th screen) with `dirty_program`/`dirty_settings` markers, separate Save Program / Save Settings, Load Config, slot/seq/CRC status; Settings row 5 opens it.
- Final build evidence: `APP_DEMO_APP` 374.360 text / 240 data / 234.792 bss; `APP_DEMO_LCDTEST` 14.588 / 0 / 7.296.
- Remaining blockers: hardware schematic rework (BD37B34 -> BD37B28/29, DS1307 supply, 24 V/protection), real-board test matrix (`docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md`), DTC SPI async, internal FSP WDT optional, external QSPI for large ladder/Web/OTA assets.
- Next: close batch 2 on hardware -> batch 3A/3B (CJM410 + HTTP/WS/JSON API + GENIE bridge + Web UI).

### State machine + logic review - 2026-12-22

- Added central application state machine `r_app_state_machine.c/.h` (`BOOT -> INIT -> RUN <-> SAFE`, `ERROR`, `RESET`) with explicit transition table and `[D1][SM]` logs; runtime initializes/transitions/syncs with `safety_active`; snapshot exposes `app_state`, `app_prev_state`, `app_transition_count`.
- Logic review fixes: removed unconditional row-hide loop in AI Rules list; reset rule timer/counter state after Load Config; normalize invalid Save Config target to ALL; verified storage schema v2 record layout/validation and dirty tracking.
- Build frozen: APP 375.240/240/234.800; LCDTEST 14.588/0/7.296; selector `APP_DEMO_LCDTEST`.

### Gap closure - 2026-12-22 (D1 code)

- Storage schema v3: independent Program (2560 B slot / 2352 B record / 37 blocks) and Settings (512 B slot / 272 B record / 5 blocks) A/B groups; Save Program/Settings semantically separate.
- Non-blocking save state machine (`R_APP_Storage_StartSave/Process`) one 64-byte chunk per loop; runtime handles busy/next target; UI remains responsive during Flash ops.
- Retentive timer/counter persisted in RA6M5 VBATT backup registers (magic/version/FNV checksum; 100 ms timer save, immediate counter save/reset).
- Dirty markers `*`/UNSAVED across Programs, Program Detail, AI Rules list/editor, Relay Schedule, Relay Details, Settings, Program/Storage.
- On-target self-test (`r_app_selftest.c`) integrated into Diagnostics System Check: CRC32, GENIE parser, storage validation, state machine, compare/AND helpers.
- Build frozen: APP 380.176/240→248/243.860 (data 248); LCDTEST 14.588/0/7.296; selector `APP_DEMO_LCDTEST`.
- Deferred scope: GENIE PC-LINK dispatcher/transport, full ladder/program engine, Web/API/OTA (batch 3/4); hardware rework/test board still pending.
