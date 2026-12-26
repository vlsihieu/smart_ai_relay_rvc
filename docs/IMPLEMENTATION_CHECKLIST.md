# Implementation Checklist - Smart AI Relay (RA6M5)

- Date: 2026-12-22
- Repo: `D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio`
- Trace IDs: `D<batch>-<AREA>-<nnn>` used in source comments, `APP_PRINT("[D1]...")`, docs and commit notes.
- Build gate for every batch: APP + LCDTEST EXIT=0, 0 warning; restore `APP_DEMO_SELECT=APP_DEMO_APP`; record sizes; update docs/context.

> **Status snapshot (2026-12-23):** Batch 1 + Batch 2 **code C gaps closure DONE** (storage v3 split, non-blocking save, VBATT retentive, dirty markers, self-test, external + internal WDT, PLC rule editor, app state machine; 0 warnings; selector `APP_DEMO_LCDTEST`). Hardware rework + real-board tests still pending. Previously: Batch 1 + Batch 2 firmware/code **DONE** (including D1-PLC-002, D1-UI-003, split Program/Settings records schema v3, non-blocking save state machine, VBATT retentive persistence, dirty markers across UI, and on-target self-test; 0 warnings; selector `APP_DEMO_LCDTEST`). Batch 2 is **NOT closed yet**: hardware rework (`BD37B34` -> `BD37B28/29`, DS1307 supply, 24 V/protection) + real-board tests in `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md` remain unchecked. Batch 3+ not started.

## Batch 1 - Application logic / storage layer / UI Save-Load / protocol parser (done; storage mock replaced in batch 2)

Goal: complete non-blocking parts of Phase 2/3 without FSP Flash/WDT/DTC hardware stack.

- [x] **D1-STOR-001** Storage header + A/B record + CRC32 skeleton (`r_app_storage.h/.c`, mock RAM backend)
- [x] **D1-STOR-002** Save validation + A/B commit + readback verification + status (`R_APP_Storage_Save`)
- [x] **D1-STOR-003** Load highest valid seq slot, validate CRC/range, keep old snapshot on error (`R_APP_Storage_Load`)
- [x] **D1-STOR-004** Factory clear (`R_APP_Storage_FactoryClear`, called on factory reset)
- [x] **D1-STOR-005** Config blob: device name, relay names/safe mask/pulse presets, schedules, programs, AI/PLC rules (`r_app_storage_blob_t`)
- [x] **D1-STOR-006** CRC32 utility and startup status in snapshot (`storage_ready`, `storage_mock`, `save_state/slot/seq/crc/status`)
- [x] **D1-RT-001** Runtime commands `R_APP_CMD_SAVE_CONFIG`, `R_APP_CMD_LOAD_CONFIG` + toasts/events/RTT logs
- [x] **D1-UI-001** Settings row 5 `Save Config` posts save command, shows status
- [x] **D1-UI-002** Settings row 6 `Load Config` posts load command, shows slot/seq
- [x] **D1-PROTO-001** GENIE PC-LINK frame parser STX/ETX + payload buffer (`r_genie_protocol.h/.c`)
- [x] **D1-PROTO-002** Checksum + ASCII hex nibble validation
- [x] **D1-PROTO-003** `R_GENIE_Proto_FeedByte()` callback API ready for RS485/USB/Web bridge
- [x] **D1-PLC-001** Existing PLC rule engine supports AI ID/ANY, X1-X12 ON/RISE/FALL/OFF, Timer 1-60 s, Counter edge (prior baseline)
- [x] **D1-PLC-002** Full PLC rule extension: multi-input AND mask `and_mask` (X1-X12), compare `>` `<` `=` `>=` `<=` (`compare_op/value`), retentive timer/counter mode, 21-field scrolling rule editor; engine evaluated in `r_app_engine.c` (schema v2).
- [x] **D1-PROTO-004** Wire parser to RS485/USB transport + command dispatcher for GENIE command codes — DONE 2026-12-24: response/error encoders in `r_genie_protocol.c`; new `r_app_genie.c/.h` dispatcher (MR/ST/RU/LR/LW/FR/FW/CR/CW/BR/BW/CL/FC/MW/PA) over RS485 19200 + USB raw tap (`R_USB_SVC` tap ring + `R_APP_Usb_ReadRaw`), runtime hooks in `r_app_runtime.c`, on-target self-test `R_APP_Genie_SelfTest`. RUN/secret guards enforced (`2`/`3`); ladder/FB/coil images + password are RAM-session state (documented in `GENIE_DESIGN_REFERENCE.md` §4). Hardware loopback with a GENIE host tool still pending. (Phase 3A/batch 3)
- [x] **D1-SM-006** Non-blocking storage save state machine (`R_APP_Storage_StartSave/Process`, ERASE→WRITE→VERIFY one 64-byte chunk per loop, runtime `storage_busy/next_target`).
- [x] **D1-SM-007** Retentive timer/counter persistence in RA6M5 VBATT backup registers (`R_SYSTEM->VBTBKR`, magic/version/FNV checksum; throttled timer save 100 ms, immediate counter save).
- [x] **D1-TEST-001** On-target pure-logic self-test (`r_app_selftest.c`) for CRC32, GENIE parser framing/checksum, storage blob validation, state machine transitions, rule compare/AND helpers; invoked from System Check.
- [x] **D1-UI-004** Dirty markers across UI: Programs list/detail, AI Rules list/editor (`*`), Relay Schedule, Relay Details (`*`), Settings badge, Program/Storage screen.
- [x] **D1-AI-001** AI model switching + product counting: 7 HuskyLens algorithms selectable at runtime on AI Detail (tap Model row / LEFT/RIGHT → `R_APP_CMD_AI_SET_ALGORITHM` → `R_HUSKY_SVC_SetAlgorithm()`, rollback on failure, session only), cumulative `product_count` (growth-only BLOCK delta, resets on connect/disable/model switch) shown as `<Model> (<count>)`, and new rule target `AI product count` (`R_APP_RULE_TARGET_AI_COUNT` 0x4000) in engine + AI Rules editor. Default algorithm via `R_APP_AI_DEFAULT_ALGORITHM`.
- [x] **D1-STOR-007** Split Program/Settings records with independent A/B slots (schema v3): Program slot 2560 B (record 2352 B/37 blocks), Settings slot 512 B (record 272 B/5 blocks); Save Program no longer writes Settings.
- [x] **D1-SM-001** Central application state machine `r_app_state_machine.c/.h`: states `BOOT`, `INIT`, `RUN`, `SAFE`, `ERROR`, `RESET`; explicit transition table; logs `[D1][SM]`.
- [x] **D1-SM-002** Runtime integration: `R_APP_SM_Init/Transition` during init/display-fail/reset; `R_APP_SM_Sync` every loop maps `safety_active` to `RUN <-> SAFE`; snapshot fields `app_state`, `app_prev_state`, `app_transition_count`.
- [x] **D1-SM-003** Logic review fixes: removed unconditional hide loop in AI Rules list; reset rule timer/counter runtime state after `Load Config` (`R_APP_Engine_RuleRuntimeReset`); normalize invalid Save Config targets to ALL.
- [x] **D1-UI-003** Dedicated dynamic Program/Storage screen (18th screen in `r_ui_adapter.c`): dirty markers `dirty_program` / `dirty_settings`, separate **Save Program**, **Save Settings**, Load Config, storage status; Settings row 5 opens this screen.

Build evidence (batch 1):
- `APP_DEMO_APP`: EXIT=0, 0 warning - text 365.248 / data 248 / bss 234.356
- `APP_DEMO_LCDTEST`: EXIT=0, 0 warning - text 14.684 / data 0 / bss 7.280
- Selector restored to `APP_DEMO_LCDTEST`.
- Mock backend note: RAM only, lost on reset/power-off; not counted as real persistence.

Build evidence (GENIE dispatcher + SPI0 DTC, 2026-12-24):
- `APP_DEMO_APP`: EXIT=0, 0 warning - text 423.432 / data 5.088 / bss 253.892 (increase vs batch 1: USB CDC stack + GENIE state now linked because the dispatcher really uses them; DTC vector table 108 B NOLOAD @ `0x20000000`; +524 B button-cursor final (Programs paging + Home shortcut cursor), +716 B Siemens light theme walk in adapter)
- `APP_DEMO_LCDTEST`: EXIT=0, 0 warning - text 15.880 / data 0 / bss 7.452
- Selector restored to `APP_DEMO_LCDTEST`; current `Debug/spi_ek_ra6m5_ep.hex` is the LCDTEST build.

## Hardware schematic review (2026-12-22)

See `docs/hardware/HARDWARE_SCHEMATIC_REVIEW.md` (HW-REV-001..020) and detailed bring-up/test checklist `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md` (D2-TEST-001..012). Key gate items before Phase 1 bring-up:

- [ ] **D2-HW-001 / HW-REV-009** Fix/verify WDT-reset IC `BD37B34` (3.4 V detector) on 3.3 V rail; use `BD37B28/B29` or verify rail. Board may stay in reset. *(Hardware rework pending; firmware WDT service ready.)*
- [ ] **D2-HW-002 / HW-REV-011** Fix `DS1307ZN+` 3.3 V supply (out of 4.5-5.5 V spec); replace with 3.3 V RTC or 5 V + level shift. *(Hardware rework pending; firmware RTC moved to IIC0 P400/P401.)*
- [x] **D2-HW-003 / HW-REV-001** Rewrite generated FSP pin config for custom board: X1=P511, X2=P512, X3=P513, X4=P805, X5=P003..X8=P006, X9=P102..X12=P105; fix `r_iopin.h` X1/X3 swap; remove EK Arduino/PMOD/OSPI/IIC1 conflicts in `pin_data.c`/`bsp_pin_cfg.h`/`hal_data.c`/`vector_data.*`. *(Note: `configuration.xml` pin tab still has legacy EK definition; sync in FSP Configurator before regenerate.)*
- [x] **D2-HW-004 / HW-REV-010** Configure WDT_EN=P206, WDT_CLK=P205; external WDT service `r_wdt_ext` disables at boot, enables after runtime init, 50 ms kicks, flash-safe kicks, pre-reset disable. *(Internal FSP `r_wdt` stack not enabled; optional later.)*
- [ ] **D2-HW-005 / HW-REV-002/003** Review 24 V input: FR9863FS9 max 28 V recommended / 30 V abs, SMBJ30A clamp too high, no reverse-polarity protection. *(Hardware schematic change pending.)*
- [ ] **D2-HW-006 / HW-REV-004/005** Verify 24 V opto input threshold (12 V marginal), add per-channel TVS/RC if industrial EMC required. *(Hardware pending.)*
- [ ] **D2-HW-007 / HW-REV-006/007** Relay outputs SPST-NO 5 A 250 VAC with shared `COM_OUT`; add snubber/MOV/fuses; verify creepage/clearance and COM trace current. *(Hardware pending.)*
- [x] **D2-HW-008 / HW-REV-012** No external EEPROM/QSPI on schematic; RA6M5 internal 8 KB Data Flash A/B implemented with FSP `r_flash_hp` (Program/Settings A/B slots in `0x08000000..0x080017FF`, touch-calibration record at `0x08001800`). External QSPI/code-flash partition still needed for large ladder/Web/OTA assets.
- [ ] **D2-HW-009 / HW-REV-015/016** Add USB ESD arrays; verify USB-C CC resistors, CJM410 mode straps JP3/JP4, backlight PWM if brightness needed. *(Hardware pending.)*
- [ ] **D2-HW-010 / HW-REV-017/018** Analog compare G1-G4 needs external ADC front-end; add hardware safety/E-stop relay for machinery safety. *(Hardware pending.)*

## Batch 2 - Phase 1 hardware closure + real storage backend

- [x] **D2-FSP-001** Add FSP 6.5.0 `r_flash_hp` stack (Data Flash only) + `g_flash0_ctrl/g_flash0_cfg`; kept PLL160/SPI20/touch config.
- [x] **D2-STOR-001** Implement real Data Flash read/write/erase backend (`r_storage_flash.c/.h`), HOCO enable for FSP Flash HP v4 (clear `HOCOCR.HCSTP` with `PRCR.PRC0`/CGC protection disabled, else writes are ignored and open fails `HOCO not stable`), 64-byte chunked erase/write with external WDT kicks. Boot RTT confirmed `status=Flash ready - no config` after the protection fix.
- [x] **D2-STOR-002** Real Data Flash A/B commit: separate Program/Settings groups (schema v3), Program record 2352 B/37 blocks in 2560 B slot, Settings record 272 B/5 blocks in 512 B slot; readback CRC/validation before active switch.
- [x] **D2-STOR-003** Boot restore `R_APP_Storage_BootLoad()` after defaults/engine init; corrupt slot fallback / both invalid keeps defaults + error status.
- [x] **D2-WDT-001** External hardware WDT service (`r_wdt_ext.c/.h`, P206/P205, 50 ms runtime kick, 1 ms SysTick tick, pre-reset disable) + internal FSP `r_wdt` stack enabled (`g_wdt0`, PCLKB/128, 16384 cycles ~210 ms, reset on underflow) refreshed every 50 ms in runtime loop.
- [x] **D2-DTC-001** Add SPI0 DTC TX instance; test `R_ILI9341_ASYNC_ENABLE=1` + `LVGL_PORT_ASYNC_FLUSH=1`; keep fallback — CODE DONE 2026-12-24: SPI0 DTC TX instance hand-wired in `ra_gen/hal_data.c/.h` (`g_transfer_tx`, activation `VECTOR_NUMBER_SPI0_TXI`, RX stays NULL; re-apply after Configurator regenerate). Map verifies `gp_dtc_vector_table` (108 B @ `0x20000000`) + `R_DTC_Open` linked. Async flags intentionally remain `R_ILI9341_ASYNC_ENABLE=0` / `LVGL_PORT_ASYNC_FLUSH=0` (blocking fallback) until hardware validation of the async flush path; SPI writes themselves now complete via DTC TX + TEI callback.
- [ ] **D2-LCD-001** LCDTEST phase ILI9341 red; check INVON/BGR/rotation on 2.8" panel; SPI 20 MHz stability/fallback
- [ ] **D2-TOUCH-001** Touch calibration/layout: runtime 4-corner affine calibration overlay + Settings > Display/Touch sub-view + Data Flash persistence (`0x08001800`) implemented; display-service wrappers wired. Real-board 4 corners/center, test-dot tracking, save/reset/reboot load and footer hit zones still require hardware confirmation. **Update 2026-12-24 (per user direction): button-cursor navigation finalized as the primary D1/D2 UI path — hardware keys (Up/Down/Left/Right/Select/Back/Front) now drive every screen incl. Home shortcut cursor and Programs paging over all 20 slots (touch kept working in parallel, HW touch verification deferred).**
- [ ] **D2-TEST-001** Hardware test matrix per `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md` (detailed sub-checklist below)
- [x] **D2-DOC-001** Updated `HARDWARE_SCHEMATIC_REVIEW.md`, `PROGRAM_STORAGE_DESIGN.md`, `HARDWARE_BRINGUP_TEST_PLAN.md`, this checklist, context note. Board test report still pending hardware.

### Batch 2 hardware test sub-checklist (see `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md`)

- [ ] **D2-TEST-001A** Pre-check: 3.3 V rail ~3.30 V; `RESET_MCU` high; U12 `BD37B34` -> `BD37B28/29` or verified; DS1307 supply fixed; 24 V current-limited power-up, 12 V/5 V/3.3 V rails; no short/overheat.
- [ ] **D2-TEST-001B** LCDTEST: ILI9341 red clean, SPI 20 MHz stable, fallback `spbr=2/4` if needed, color/rotation/INVON/BGR on 2.8" panel.
- [ ] **D2-TEST-001C** Touch: raw 4 corners + center recorded, update `R_TOUCH_*`, full 320x240 hit-test.
- [ ] **D2-TEST-001D** APP boot: HOME stable >5-10 min no reset; RTT `[D2][WDT] enabled`; demos do not reset from WDT.
- [ ] **D2-TEST-001E** WDT fault: freeze main loop / hold `WDT_CLK` low -> reset in ~0.2-0.3 s; reboot OK.
- [ ] **D2-TEST-001F** Inputs X1-X12 with 24 V `COM_IN`; rule ON/RISE/FALL/OFF, counter, timer.
- [ ] **D2-TEST-001G** Outputs Y1-Y8: relay click + continuity `OUT_RELAY_n`-`COM_OUT`; safe state on reset/power-cut; pulse timing; thermal check.
- [ ] **D2-TEST-001H** RTC IIC0 + CR2032; RS485 19200/DE; USB CDC; CJM410 AT + JP3/JP4; HuskyLens UART.
- [ ] **D2-TEST-001I** Storage save slot A seq1; reset + power-cycle restore (`Boot config restored`); save slot B seq2; record 2536 bytes/40 blocks.
- [ ] **D2-TEST-001J** Power-cut during save -> old slot active; corrupt active slot -> fallback; corrupt both/blank -> defaults + error; factory reset clears both.
- [ ] **D2-TEST-001K** Save while relays pulsing/AI scanning -> timing OK, no WDT reset; collect RTT logs + rail/touch measurements; update checklist and mark batch 2 closed.

## Batch 3 - Phase 3 communication/API backend + Phase 4 Web UI

- [ ] **D3-WIFI-001** CJM410 SoftAP/STA state machine, credential storage, reconnect, IP/RSSI snapshot
- [ ] **D3-HTTP-001** Lightweight HTTP server + JSON API (status/config/programs/rules/schedules/save/load/storage diagnostics)
- [ ] **D3-WS-001** WebSocket/live monitor + PIN/session auth 2-5 min, write protection in RUN/secret mode
- [x] **D3-PROTO-004** GENIE PC-LINK transport bridge RS485/USB + command dispatcher mapping — DONE 2026-12-24 (same implementation as D1-PROTO-004: `r_app_genie.c/.h`, sole poller of `R_APP_Rs485_*`/`R_APP_Usb_*`, writes only via runtime command queue/engine/RTC staging). Remaining: real-board GENIE host loopback test.
- [ ] **D3-WEB-001** Responsive Web UI: dashboard/relay/input/AI/schedule/rules/programs/storage/diagnostics/settings/login
- [ ] **D3-WEB-002** Upload/download/backup/restore program config, validation errors, save status
- [ ] **D3-TEST-001** API + browser test laptop/phone, reconnect, soak test, RAM/flash budget

## Batch 4 - Phase 5 IDE + OTA + Ladder/Program storage file

- [ ] **D4-OTA-001** OTA bootloader/dual-bank or external flash staging + rollback + signed image
- [ ] **D4-LADDER-001** Web ladder/FBD editor + compiler to GENIE-style compact bytecode + simulation/validate
- [ ] **D4-IDE-001** Web IDE upload/download/project files, online monitor, force in maintenance mode, versioning
- [ ] **D4-PROG-001** Program storage file format + import/export + schema migration + factory defaults
- [ ] **D4-TEST-001** Create/edit/upload ladder program runs on MCU; OTA updates/rolls back; recovery via USB/programmer

## Batch 5 - Phase 6/7 hybrid C + Assembly + IDE integration

- [ ] **D5-ASM-001** Build pipeline mixed C + `.S` + per-module fallback macros; linker/map/symbol export
- [ ] **D5-ASM-002** Hand-tuned critical asm: SysTick ISR, relay pulse/scan, SPI DMA flush, ladder VM dispatch (optional)
- [ ] **D5-ASM-003** Parity test suite C vs hybrid; ABI/clobber review; size/timing record
- [ ] **D5-IDE-001** Web IDE/OTA/debug supports C / C+ASM / optional ASM manifest + symbol mapping + program storage
- [ ] **D5-TEST-001** End-to-end ladder upload/monitor/OTA/program save-restore on hybrid target

## Batch 6 - Phase 8 product finalization

- [ ] **D6-TEST-001** Soak/EMC/thermal/brownout/WDT/relay timing/touch endurance/SPI endurance
- [ ] **D6-SEC-001** Secure credentials/PIN policy/signed OTA/debug lock/anti-rollback
- [ ] **D6-MFG-001** Production flashing/test fixture/UID/serial/factory defaults image
- [ ] **D6-DOC-001** User manual, quick start, Web App/IDE guide, API/GENIE protocol doc, release notes, service guide
- [ ] **D6-REL-001** Release checklist/sign-off/known issues/checksum

## Progress log

- 2026-12-22: batch 1 implemented (storage mock A/B + runtime save/load + UI settings save/load status + GENIE parser skeleton + docs/checklist). Build gate passed (APP 365.248/248/234.356, LCDTEST 14.684/0/7.280).

- 2026-12-22 (batch 2 code): added FSP r_flash_hp 6.5.0 (Data Flash), r_storage_flash backend, real A/B r_app_storage (2x4KB slots at 0x08000000/0x08001000, record 2536 bytes, boot restore/factory clear/readback CRC), external WDT r_wdt_ext (P206/P205, 50ms service, flash-safe kicks), custom-board pin config (X1-X12, WDT, IIC0 P400/P401), RTC transport IIC1->IIC0, X1/X3 swap fix. Build gate passed: APP 370.064/240/234.480; LCDTEST 14.588/0/7.296; selector LCDTEST. Hardware rework/test still pending for BD37B34->BD37B28/29, DS1307 supply, 24V/input/output protection, DTC, touch/LCD, flash power-cut test.
- 2026-12-22 (test plan): created `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md`; added detailed D2-TEST-001A..K sub-checklist; documented hardware pre-check, LCD/touch, WDT fault, I/O, peripherals, storage save/restore/power-cut/corrupt/factory-reset and acceptance criteria to close batch 2. Status: batch 2 firmware done, hardware test pending.
- 2026-12-22 (D1-PLC-002 + D1-UI-003): schema v2 rule fields (`and_mask`, `compare_op/value`, `retentive`), engine compare/AND/retentive timer-counter, 21-field scrolling PLC editor; dedicated Program/Storage dynamic screen with dirty markers + Save Program/Save Settings/Load Config/status; runtime dirty tracking and save-target flags. Build gate: APP 380.496/248/243.880; LCDTEST 14.588/0/7.296; selector LCDTEST. Hardware tests still pending.
- 2026-12-22 (D1-SM + logic review): added central app state machine `r_app_state_machine.c/.h` (BOOT/INIT/RUN/SAFE/ERROR/RESET), wired runtime init/display-error/safety/reset, snapshot state fields; fixed AI Rules list rows hidden bug, reset rule timer/counter on Load Config, normalized Save Config target. Build: APP 380.496/248/243.880; LCDTEST 14.588/0/7.296; selector LCDTEST.
- 2026-12-22 (gaps closure): split storage v3 Program/Settings independent A/B + semantic Save Program/Settings; non-blocking save state machine (one 64B chunk/loop) + runtime busy/next queue; retentive timer/counter persisted in VBATT backup registers; dirty markers on Programs/AI Rules/Relay Schedule/Relay Details/Settings; on-target self-test integrated in System Check. Build: APP 380.496/248/243.880; LCDTEST 14.588/0/7.296; selector LCDTEST. Hardware test/schematic rework still pending.
- 2026-12-22 (internal WDT): added FSP r_wdt 6.5.0 stack (`ra/fsp/src/r_wdt/*`, `r_wdt_cfg.h`, `g_wdt0_ctrl/cfg`), enabled `R_SYS_SVC_ENABLE_WDT=1`, runtime refreshes internal WDT every 50 ms alongside external WDT. Build APP 380.496/248/243.880; LCDTEST 14.588/0/7.296; selector LCDTEST.
- 2026-12-24 (build fix after FSP regeneration): e2studio regenerated project content from stale configuration.xml and removed r_flash_hp/r_wdt generated config, causing g_flash0/g_wdt0 and WDT pin undeclared errors. Restored ra_cfg/fsp_cfg/r_flash_hp_cfg.h + r_wdt_cfg.h, g_flash0/g_wdt0 declarations/definitions in ra_gen/hal_data.h/.c, WDT_CLK_Pin/WDT_EN_Pin in bsp_pin_cfg.h and P205/P206 GPIO output-low in pin_data.c; added r_flash_hp/r_wdt components, modules, configs and WDT pin settings to configuration.xml so regeneration keeps them. Build gate: APP EXIT=0 0 warnings 380.664/248/243.876; LCDTEST EXIT=0 0 warnings 14.756/0/7.296; selector restored APP_DEMO_LCDTEST. Note: reopen/refresh e2studio project before generating content so its cached model does not overwrite configuration.xml.
- 2026-12-24 (touch calibration + footer reliability + Data Flash HOCO fix): added 4-corner affine calibration API in `r_touch.c/.h` (7-sample raw read, degenerate-sample reject, CRC-32 record magic `0x4C414354` v2 at `0x08001800`, save readback verify, load at boot, clear/reset, legacy fallback); wrapped all calibration/diagnostic calls through `r_display_service.c/.h` so adapter/runtime do not call `R_TOUCH_*` directly; added Settings > Display/Touch sub-view and LVGL-only calibration overlay (targets `(16,16),(303,16),(16,223),(303,223)`, 10 ms timer averaging up to 12 raw bursts, release finalize, test dot) in `r_ui_adapter.c`; injected transparent full-height footer hit zones on all 15 EEZ + 3 dynamic screens (left x=0 w=128 soft/back, right x=128 w=192 hint/select, Main Menu right-only). Fixed `R_STORAGE_FLASH_Open()` failing `HOCO not stable`: `r_storage_flash_hoco_start()` now disables CGC register protection (`PRCR.PRC0`) before clearing `HOCOCR.HCSTP`; RTT boot log confirmed `status=Flash ready - no config`. Build gate: APP EXIT=0 0 warnings 387.192/248/243.964; LCDTEST EXIT=0 0 warnings 14.756/0/7.296; selector restored APP_DEMO_LCDTEST. Last APP image actually flashed before the final display-service wrapper refactor was 387.140 (same user-visible features) and RTT confirmed flash-ready; reflash of 387.192 + calibration save/reboot/footer tap hardware tests pending (J-Link probe dropped off USB during final reflash).

- 2026-12-26 (hardening review): changed default `APP_DEMO_SELECT` from `APP_DEMO_LCDTEST` to `APP_DEMO_APP` for product builds (`APP_DEMO_LCDTEST` remains the panel diagnostic selector); raised runtime command queue `R_APP_CMD_QUEUE_SIZE` 8 -> 16 and added throttled full-queue reporting (`cmd_drop_reported`: `R_APP_Runtime_PostCommand()` returns false before init/full; full drops the command, logs `[APP] CMD queue full - dropped cmd=.. arg=..`, toasts `"System busy - try again"` once per overflow until drained). Updated readme/DEVELOPMENT_GUIDE/DESIGN_OVERVIEW/DEMO_DRIVERS/modules+fsp runtime docs/FIRMWARE_UI_CHECKLIST/UI scenario. Build gate: APP EXIT=0 0 warnings 427268/5088/254028; LCDTEST EXIT=0 0 warnings 15880/0/7452; selector left `APP_DEMO_APP`; `Debug/spi_ek_ra6m5_ep.hex` is the APP build.
