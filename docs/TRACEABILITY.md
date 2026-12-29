# TRACEABILITY — System-wide ID Registry for Smart Relay PLC (RA6M5)

> Purpose: a single place to look up **ID → issue/item → file changed → status → verification evidence**,
> used for fixing bugs and further extensions without digging through long documents again.
> When reporting a new bug or requesting a further fix, just state the ID (e.g. "fix OPEN-006", "do TASK-P1-001").
>
> Source documents: `SAD.md` (architecture) · `SUD.md` (operation) · `DRIVER_DESIGN_RA6M5.md` (drivers, section 4 lists fixed bugs)
> · `PLC_DESIGN.md` (phased PLC scenario) · `spi_ek_ra6m5_ep/smart_ai_relay_rvc_freertos/VSCODE.md` (build/flash/debug).

## ID & Status Conventions

| Prefix | Type | Example |
|---|---|---|
| `BUG-xxx` | Fixed code bug | `BUG-001` SPI timeout does not abort |
| `CFG-xxx` | Fixed FSP configuration error | `CFG-003` SCI6 pins not muxed |
| `UI-xxx` | UI/VS Code/tooling integration item | `UI-001` LVGL integration |
| `TASK-Pn-xxx` | PLC implementation task for phase n | `TASK-P1-001` data binding onto the UI |
| `OPEN-xxx` | Outstanding/unfixed issue (with blocking level) | `OPEN-001` IOPIN has no real pins yet |
| `TEST-xxx` / `TEST-HW-xxx` | Software verification already run / hardware verification pending | `TEST-002` clean build |

| Status | Meaning |
|---|---|
| `Fixed` | Code/configuration fixed + build/link verified |
| `Implemented` | Integration complete + build/link verified |
| `Planned` | Designed, not yet implemented (by phase) |
| `Blocked` | Cannot proceed due to missing decision/schematic/hardware |
| `Pending-HW` | Awaiting verification on real hardware |

---

## 1. BUG — Fixed Code Bugs (driver layer + integrator)

| ID | Severity | Title | Main file changed | Status | Evidence |
|---|---|---|---|---|---|
| BUG-001 | Critical | ILI9341: SPI timeout does not abort → stuck in `FSP_ERR_IN_USE`, dangling stack buffer | `src/drivers/ili9341/r_ili9341.c` | Fixed | TEST-001, TEST-002 |
| BUG-002 | Major | ILI9341: CS flickers per byte and between RAMWR–pixel data | `r_ili9341.c` (`write_cmd_seq`, `SetAddressKeepCs`) | Fixed | TEST-001/002; needs scope check TEST-HW-002 |
| BUG-003 | Major | ILI9341: `SpiInit` is not idempotent → a failed Init midway cannot recover | `r_ili9341.c` | Fixed | TEST-002 |
| BUG-004 | Minor | ILI9341: `Close` clears the opened flag even when FSP Close fails; sends a command before the NULL check | `r_ili9341.c` | Fixed | TEST-001 |
| BUG-005 | Major | GFX: orientation constant inverted vs ILI9341 (90° rotation wrong) | `src/drivers/ili9341/r_gfx.c/.h` | Fixed | TEST-001 |
| BUG-006 | Major | GFX: circle algorithm wrong (gaps/smearing) and a border error aborts the whole drawing | `r_gfx.c` | Fixed | TEST-001 |
| BUG-007 | Major | GFX: filled-circle/text clipping inconsistent (touching the edge is rejected) | `r_gfx.c` | Fixed | TEST-001 |
| BUG-008 | Major | RTC: timeout does not abort the bus → the next transaction hangs forever | `src/drivers/rtc/r_rtc.c` | Fixed | TEST-001 |
| BUG-009 | Minor | RTC: callback merges START/BYTE_ACK events into ABORTED | `r_rtc.c` | Fixed | TEST-001 |
| BUG-010 | Major | RTC: ignores the `p_i2c` parameter passed in (always uses hardcoded `g_i2c_master`) | `r_rtc.c` | Fixed (reject other instances + validate) | TEST-001 |
| BUG-011 | Critical | Husky: wrong SEN0305 command codes for Save/Load/IsPro/Busy/NeedPro (0x3A/0x3B/0x3E…) | `src/drivers/camera/r_husky.h`, `r_husky.c` | Fixed (checked against protocol v0.5.1) | TEST-001; TEST-HW-006 |
| BUG-012 | Major | Husky: TX timeout/error does not abort → next command gets `FSP_ERR_IN_USE` | `r_husky.c` | Fixed | TEST-001 |
| BUG-013 | Minor | Husky: `-Wconversion` warning in the LE i16 read function | `r_husky.c:761` | Fixed | TEST-001 (0 warnings) |
| BUG-014 | Critical | RS485: missing definitions of `SetLineFormat/GetLineFormat/SendBreak` (promised in header, called by bridge) | `src/drivers/rs485/r_rs485.c` | Fixed | TEST-001, `nm` shows all 3 symbols present |
| BUG-015 | Major | RS485: `WriteBlocking` falsely reports SUCCESS when TX is aborted/kick-fails | `r_rs485.c` (`tx_error` flag) | Fixed | TEST-001 |
| BUG-016 | Major | CJM410: `+++` escape is not verified, retry does not re-escape | `src/drivers/cjm410/r_cjm410.c` | Fixed | TEST-001; TEST-HW-007 |
| BUG-017 | Major | CJM410: no HW-reset and no boot wait → races with the module while it boots | `r_cjm410.c` (`boot_wait_ms` when reset=NULL) | Fixed (boot wait); HW-reset see OPEN-014 | TEST-001 |
| BUG-018 | Major | CJM410: `transparent_read` timeout never expires while data keeps flowing | `r_cjm410.c` | Fixed | TEST-001 |
| BUG-019 | Major | CJM410: `drain_pending`/`cjm410_process` loop forever under continuous RX | `r_cjm410.c` (32-chunk limit) | Fixed | TEST-001 |
| BUG-020 | Major | CJM410: `set_hsuart_config` changes the module baud but does not sync the MCU baud (hook never called) | `r_cjm410.c` | Fixed (UNSUPPORTED guard / call the `set_baud` hook) | TEST-001 |
| BUG-021 | Minor | CJM410: parser misses the `" ok"` line (leading space) | `r_cjm410.c` | Fixed | TEST-001 |
| BUG-022 | Minor | CJM410: parser integer overflow on `+err` lines | `r_cjm410.c` (saturates below 10⁶) | Fixed | TEST-001 |
| BUG-023 | Minor | CJM410: `execute` swallows capture-overflow errors on `+err`; keeps partial line after timeout | `r_cjm410.c` | Fixed | TEST-001 |
| BUG-024 | Minor | CJM410: `http_connect` adds timeout `+1000` without overflow check | `r_cjm410.c` | Fixed | TEST-001 |
| BUG-025 | Critical | USB: opening 2 PCDC ports simultaneously — FSP uses a single global descriptor variable | `src/drivers/usb/r_usb.h` (opens HS only by default) | Fixed (mitigated by configuration) | TEST-001/002; ADR-4 in `SAD.md` |
| BUG-026 | Major | USB: RX ring is not flushed on detach/configure → previous session data leaks | `src/drivers/usb/r_usb.c` | Fixed | TEST-001 |
| BUG-027 | Major | USB: ignores `status` of READ/WRITE_COMPLETE → failed TX still counts as sent | `r_usb.c` (+ added `rx_error_count`) | Fixed | TEST-001 |
| BUG-028 | Minor | USB: `SET_LINE_CODING` sets pending before data is successfully read | `r_usb.c` | Fixed | TEST-001 |
| BUG-029 | Minor | USB: CDC Functional descriptor field order wrong + `bmCapabilities=0x00` | `src/drivers/usb/r_usb_desc.c` | Fixed; enumeration verification needed TEST-HW-008 | TEST-001 |
| BUG-030 | Minor | WiFi service: ISR/main `opened` flag, `rx_isr_byte` missing `volatile` (+ cast when arming RX) | `src/services/communication/wifi/src/r_cjm410_service.c` | Fixed | TEST-002 (no warnings left) |
| BUG-031 | Critical | `hal_entry` empty — firmware called no drivers at all (linked only thanks to GC) | `src/hal_entry.c` | Fixed (integrator bring-up) | TEST-002 (text 7596→307676 B after code retention) |

## 2. CFG — Fixed FSP Configuration Bugs

| ID | Severity | Title | Main file changed | Status | Evidence |
|---|---|---|---|---|---|
| CFG-001 | Critical | I2C callback named `callback` has no definition (U symbol in `hal_data.o`) | `configuration.xml`, `ra_gen/hal_data.c` (→ `NULL`) | Fixed | TEST-003 |
| CFG-002 | Critical | SCI6 callback name mismatch: configured `cjm410_ra6m5_uart_callback` vs actual function `wifi_cjm410_uart_callback` | `configuration.xml`, `ra_gen/hal_data.c/.h` | Fixed | TEST-003 (`nm` shows `T wifi_cjm410_uart_callback`) |
| CFG-003 | Critical | SCI6 pins P505/P506 not muxed to any peripheral (WiFi silent despite successful Open) | `configuration.xml`, `ra_gen/pin_data.c` | Fixed; cross-check real wiring TEST-HW-007 | `ra_cfg.txt` lines 234–235 |
| CFG-004 | Critical | Touch MISO (P110) configured as OUTPUT LOW causing contention with XPT2046 | `configuration.xml`, `ra_gen/pin_data.c` (→ INPUT) | Fixed | TEST-002; TEST-HW-003 |
| CFG-005 | Major | 7 buttons missing pull-ups despite being declared "active-low with pull-up" | `configuration.xml`, `ra_gen/pin_data.c` | Fixed; check external pull-ups TEST-HW-005 | — |
| CFG-006 | Major | Main stack 1024 B too small for the LCD driver's 512 B stack buffer | `configuration.xml` (`config.bsp.common.main`), `ra_cfg/fsp_cfg/bsp/bsp_cfg.h` (→ 0x1000) | Fixed | TEST-002 (bss +3072 B) |
| CFG-007 | Minor | `flow_control=RTS` on SCI UARTs misleading (in practice CTRMS=0 so harmless) | Note in `DRIVER_DESIGN_RA6M5.md` section 5 | Fixed (documented) | — |

## 3. UI — Interface & Tooling Integration

| ID | Type | Title | Main file | Status | Evidence |
|---|---|---|---|---|---|
| UI-001 | Implemented | Integrated LVGL 8.3.11 + `lv_conf.h` (RGB565 swap, 192 KB arena, fonts 8–48, tick from the loop) | `src/third_party/lvgl/` | Implemented | TEST-002, TEST-004 |
| UI-002 | Implemented | Placed the EEZ UI into the existing `src/ui/core/inc` + `src/ui/core/src` structure (15 screens, 0 loose images, EEZ files kept unchanged) | `src/ui/core/**` | Implemented | TEST-002/004 |
| UI-003 | Implemented | LVGL↔ILI9341/touch bridge: `lvgl_port` (flush, indev, tick, `ui_init`) | `src/ui/core/src/lvgl_port.c` | Implemented; real display TEST-HW-001 | TEST-004 |
| UI-004 | Implemented | Boot order: LVGL init + first frame right after display, without waiting for Husky/WiFi | `src/hal_entry.c` | Implemented | TEST-002 |
| UI-005 | Implemented | Wired LVGL+UI into the e² studio/VS Code build: `lvgl_eez.mk` (197 files), `-include` line in `Debug/makefile`, `compile_commands.json` completed | `Debug/lvgl_eez.mk`, `Debug/makefile`, `Debug/compile_commands.json` | Implemented | TEST-002 |
| UI-006 | Implemented | VS Code integration: `.vscode/settings/tasks/launch/extensions` + `VSCODE.md` (IntelliSense, build, J-Link flash, F5 debug) | `smart_ai_relay_rvc_freertos/.vscode/**`, `smart_ai_relay_rvc_freertos/VSCODE.md` | Implemented | Valid JSON; task build command exits 0 |
| UI-007 | Implemented | `opencode` command in PATH on Windows: `.cmd` shim cannot spawn → hardlink `opencode.exe` + set `opencode.path` | `~/.local/bin/opencode.exe`, `.vscode/settings.json` | Implemented (spawn verified) | TEST-005 |

## 4. TASK — PLC Implementation Tasks by Phase (`PLC_DESIGN.md`)

| ID | Phase | Task | Planned module | Status |
|---|---|---|---|---|
| TASK-P1-001 | 1 | `plc_ui_adapter`: 200 ms refresh pushes snapshot onto the shared statusbar (RTC clock, relay x/8, WiFi, AI LED) | `src/ui/core/src/plc_ui_adapter.c` (new) | Planned |
| TASK-P1-002 | 1 | HOME screen binding (k/v: program, relay, time, network, AI) + basic STATUS_DIAG/NETWORK | `plc_ui_adapter.c` | Planned |
| TASK-P2-001 | 2 | Navigation events: Main Menu tiles + home button → `loadScreen()` | `plc_ui_adapter.c` | Planned |
| TASK-P2-002 | 2 | 8 Relay Control switches → `R_RELAY_SVC_SetChannel`, re-display the real mask | `plc_ui_adapter.c` + relay service | Planned |
| TASK-P3-001 | 3 | PLC engine: RAM program store + "Office Mode" sample program | `src/applications/src/r_plc_engine.c` (new) | Planned |
| TASK-P3-002 | 3 | 10 ms scan cycle: STOP/RUN/PAUSE, time-based step transitions, safe-stop to mask 0 | `r_plc_engine.c` | Planned |
| TASK-P3-003 | 3 | Wire Start/Pause/Stop + badge/current step (PROGRAM_ACTIONS/DETAIL/HOME) | adapter + engine | Planned |
| TASK-P4-001 | 4 | Step conditions from physical buttons (`R_BTN_SVC_Process` output) | engine | Planned |
| TASK-P4-002 | 4 | Step conditions from opto inputs | engine + `r_iopin` | **Blocked** by OPEN-001 |
| TASK-P5-001 | 5 | AI binding: AI_MODULES/DETAIL/ACTIONS (algorithm selection, Learn/Forget, Save/Load model) | adapter + `R_HUSKY_SVC_*` | Planned |
| TASK-P5-002 | 5 | `AI_DETECTED` step condition + safety timeout on camera loss | engine | Planned |
| TASK-P6-001 | 6 | Modbus RTU over RS485: relay/run-state registers per the map in `PLC_DESIGN.md` | engine + `R_RS485_SVC_*` | Planned |
| TASK-P6-002 | 6 | WiFi provisioning shown on STATUS_NETWORK (SoftAP/Station via existing services) | adapter + wifi app | Planned |
| TASK-P6-003 | 6 | Store programs to flash (add FSP flash instance, CRC + version, write only when stopped) | new flash driver + engine | Planned |
| TASK-P6-004 | 6 | Relay Schedule by RTC time | engine + adapter | Planned |
| TASK-P7-001 | 7 | Watchdog: add WDT instance + connect the system service | FSP config + `r_system_service` | Planned (see OPEN-005) |
| TASK-P7-002 | 7 | Ring-buffer fault log + STATUS_DIAG display, formal force/interlock | engine + adapter | Planned |
| TASK-P7-003 | 7 | Fix bridge service (define SetPortMode, break-callback, duplicate header) if using 2 USB ports | services | Planned (see OPEN-002..004) |
| TASK-P7-004 | 7 | Finishing touches: touch calibration, LVGL font trimming, private USB VID | configuration + EEZ | Planned (see OPEN-009/013) |

## 5. OPEN — Outstanding Issues (Unfixed)

| ID | Severity | Title | Impact | Remediation |
|---|---|---|---|---|
| OPEN-001 | **Blocking** | IOPIN: 12 fallback pins completely mismatch `pin_data` (collide with IIC1/OSPI0/LED1/analog), ignored by the integrator | Opto inputs unusable | Confirm schematic → reconfigure the 12 pins in FSP Pins → remove fallback in `r_iopin.h` (unblocks TASK-P4-002) |
| OPEN-002 | Major | Bridge calls `R_USB_SVC_SetPortMode/GetPortMode` with no definition | Bridge cannot be initialized | Implement in the USB service (TASK-P7-003) |
| OPEN-003 | Major | Bridge break-callback stub always returns `FSP_ERR_UNSUPPORTED` → port claim rolls back | Bridge init fails | Add the callback to the USB driver + stub returns SUCCESS (TASK-P7-003) |
| OPEN-004 | Minor | Two headers with the same name `r_usb_service.h` (bridge/inc and usb/inc), same include guard | APIs easily confused across TUs | Delete the duplicate, keep one header (TASK-P7-003) |
| OPEN-005 | Major | System service references `g_wdt0_*`/`R_WDT_*` with no configured instance | `R_SYS_SVC_Init` cannot be called | Add a WDT stack in the Configurator (TASK-P7-001) |
| OPEN-006 | Minor | RTC service: fallback time-load path does not write the SRAM magic → elapsed-time reference lost on every reboot | Wrong time after reboot when RTC power is lost | Write the magic like the standard path, keep `time_valid=false` |
| OPEN-007 | Minor | RS485 service frames by a fixed 5 ms silence, ignoring baud (≤4800 baud truncates Modbus frames early) | Framing errors at low baud | Compute silence = max(3.5 chars, 1 ms) from the current baud |
| OPEN-008 | Minor | Husky timeout is per byte: total command time can exceed nominal when the camera is lost | Slow startup/loop blocking | Switch to a total deadline per frame/command |
| OPEN-009 | Major (HW) | Touch calibration hard-coded for 1 rotation/framing; runtime 4-corner affine calibration now implemented (Settings > Display / Touch), persisted at Data Flash `0x08001800`; real-board accuracy not yet measured | Touch offset when orientation changes / legacy fallback | Verify calibrated corners/center, save/reset/reboot load on board (TEST-HW-003) |
| OPEN-010 | Major (HW) | LCD backlight: no BL pin in configuration, unclear whether the module has a built-in BL jumper | Dark screen despite correct code | Check schematic/module jumper (TEST-HW-001) |
| OPEN-011 | Major (HW) | Panel wired to SPI0 group (P700–P702) or SPI1/PMOD2 (P410–P412, no instance yet) unconfirmed | Dark screen if wired to the wrong group | Cross-check schematic; if wrong, add an SPI1 instance (TEST-HW-001) |
| OPEN-012 | Minor | 10-deep USB event queue + blocking Husky update can overflow events when the loop is blocked long | Sporadic USB event loss | Keep Poll cadence ≤5 ms; Husky queries must not block long (architecture note `SAD.md` 6.4) |
| OPEN-013 | Minor | USB VID is still Renesas `0x045B` (evaluation) | Cannot be commercialized | Register/replace with a private VID (TASK-P7-004) |
| OPEN-014 | Minor | Enabling HW-reset for CJM410 will not compile: missing symbol `WIFI_RESET_Pin`, default `USE_HW_RESET=0` | Only the 5 s boot-wait remains as fallback | Define the real CHIP_PWD_L pin per schematic, then enable |
| OPEN-015 | Minor | Integrator clock is a synthetic counter adding a hard-coded 5 ms/loop (no hardware tick yet) | Approximate debounce/watchdog accuracy | Replace with an AGT tick in production |

## 6. TEST — Verification

### Already Run (development environment)

| ID | Item | Result |
|---|---|---|
| TEST-001 | Compile 12 driver files separately using the exact commands in `compile_commands.json` | 0 errors / 0 warnings |
| TEST-002 | Full-project clean build (`make clean && make all -j8`) | Exit 0 — text 307676 B / data 4998 B / bss 227934 B (including LVGL) |
| TEST-003 | `nm` check for callback symbols/missing definitions | Has `wifi_cjm410_uart_callback`, `spi_master_callback`, `rs485_uart_callback`, 3 new RS485 functions; no remaining undefined `callback`/`cjm410_ra6m5_uart_callback` |
| TEST-004 | UI symbols in the ELF | Has `ui_init`, `create_screen_main_menu`, `create_screen_home`, `lvgl_port_init/handler` |
| TEST-005 | Tooling: `opencode serve --port 41999` via an absolute exe path | Prints `server listening on http://127.0.0.1:41999` |

### Pending Verification on Real Hardware (`Pending-HW`)

| ID | Item | Expected |
|---|---|---|
| TEST-HW-001 | Flash the latest hex, observe boot: Main Menu appears within ~1–2 s after reset | Dark blue background, "Smart AI Relay" text, function tiles; also check OPEN-010/011 if the screen is dark |
| TEST-HW-002 | Inspect logic/RGB: colors correct (no red–green swap), CS held low throughout the frame | Solid red/green fills match panel colors |
| TEST-HW-003 | Flash APP_DEMO_APP, open Settings > Display / Touch: calibrate 4 corners, verify raw/px rows + test dot, reset, reboot and confirm custom calibration loads; tap footer hints (`Select a function >` and others) without physical buttons | Calibration save/load and touch hit zones work on real panel |
| TEST-HW-004 | Toggle each relay in Relay Control `[Phase 2]` + measure dwell ≥50 ms | Correct channels, no contact chatter |
| TEST-HW-005 | Press each button S1–S7, including long presses | Correct events, no drift when not pressed (pull-ups CFG-005) |
| TEST-HW-006 | Husky: KNOCK, algorithm selection, Learn/Save/Load model with real files | Responds correctly instead of timing out (BUG-011) |
| TEST-HW-007 | WiFi: probe `AT+VER=`, SoftAP/Station, send data both ways | No more escape/timeout errors (BUG-016/017) |
| TEST-HW-008 | USB HS enumeration on a PC (PID 0x5311), open COM port, change baud | Enumerates correctly, SET_LINE_CODING applies (BUG-028/029) |
| TEST-HW-009 | RTC: read/write time, remove backup battery then reapply | Time retained correctly or clearly reports power loss (related to OPEN-006) |
| TEST-HW-010 | RS485: capture frames with another machine/USB-RS485 adapter, change baud + break | DE releases after the last stop bit; line format applied correctly |

## 7. Day-to-Day Use of the ID Registry

- **Reporting a new bug:** create the next ID of the corresponding type (`BUG-032`, `OPEN-016`…) with file + reproduction steps.
- **Requesting a fix:** state the ID, e.g. "fix OPEN-006", "do TASK-P1-001", "run TEST-HW-001" — the file to change and required evidence are immediately traceable.
- **Closing an ID:** move its status to `Fixed`/`Implemented`, add evidence (build command/`nm`/board photo) in the relevant column.
- **Never renumber** issued IDs; if an ID is cancelled, mark it `Cancelled` with a reason instead of deleting the row.

## 8. Implementation traceability - D-batch IDs (2026-12-22)

> Working trace matrix for implementation batches (D1/D2/D3...). Each ID maps to code and evidence. Hardware tests remain tracked in `HARDWARE_BRINGUP_TEST_PLAN.md`.

### 8.1 ID convention and status

| Prefix | Meaning | Evidence location |
|---|---|---|
| `D1-*` | Batch 1: logic/storage layer/UI Save-Load/protocol parser | checklist + code + build |
| `D1-PLC-002` | Extended PLC rule engine/editor (AND mask, compare, retentive) | `r_app_model.h`, `r_app_engine.c`, `r_ui_adapter.c` |
| `D1-UI-003` | Dedicated Program/Storage dynamic screen + dirty markers + separate saves | `r_ui_adapter.c`, `r_app_runtime.c` |
| `D2-*` | Batch 2: Phase 1 closure code + real Data Flash backend + WDT | checklist + hardware test plan |
| `D2-TEST-*` | Hardware bring-up tests (pending real board) | `HARDWARE_BRINGUP_TEST_PLAN.md` |

Statuses: Implemented (code/build verified), Pending-HW (requires board/test), Planned.

### 8.2 D1 trace matrix

| ID | Design requirement | Code / function | Status | Evidence |
|---|---|---|---|---|
| D1-STOR-001 | Storage format/header/A-B/CRC skeleton | `src/applications/inc/r_app_storage.h`, `r_app_storage.c` | Implemented (real Flash since D2) | APP/LCDTEST build; `[D2][STOR]` logs |
| D1-STOR-002 | Save validation + A/B commit + readback | `R_APP_Storage_Save`, `storage_flash_commit` | Implemented | compile-time static asserts; build |
| D1-STOR-003 | Load highest valid slot, validate CRC/range | `R_APP_Storage_Load`, `storage_scan_slots` | Implemented | build; HW power-cycle pending |
| D1-STOR-004 | Factory clear | `R_APP_Storage_FactoryClear` | Implemented | build; HW pending |
| D1-STOR-005 | Persisted blob fields | `r_app_storage_blob_t` (schema v2) | Implemented | record 2600 B/41 blocks |
| D1-STOR-006 | CRC32/status fields | `R_APP_Storage_Crc32`, snapshot storage fields | Implemented | build |
| D1-RT-001 | SAVE/LOAD_CONFIG runtime commands | `r_app_runtime.c` (`runtime_cmd_save_config/load_config`) | Implemented | `[D2][STOR]` logs |
| D1-UI-001 | Settings Save Config action | `r_ui_adapter.c` (row 5 opens Program/Storage; Save Program row 2) | Superseded by D1-UI-003 | build |
| D1-UI-002 | Settings Load Config action | `ui_settings_activate` case 6 | Implemented | build |
| D1-PROTO-001 | GENIE frame parser STX/ETX | `src/applications/src/r_genie_protocol.c` | Implemented | build |
| D1-PROTO-002 | Checksum/hex nibble | `R_GENIE_Proto_Checksum`, `R_GENIE_Proto_HexNibble` | Implemented | build |
| D1-PROTO-003 | Feed-byte callback API | `R_GENIE_Proto_FeedByte` | Implemented | build |
| D1-PROTO-004 | GENIE response/error encoders + command dispatcher over RS485/USB | `r_genie_protocol.c` encoders; `r_app_genie.c/.h`; `r_usb_service.c` raw tap; `R_APP_Usb_ReadRaw`; runtime hooks | Implemented (code) | APP/LCDTEST 0 warnings 2026-12-24; HW host loopback pending |
| D3-PROTO-004 | GENIE PC-LINK transport bridge + dispatcher mapping | same files as D1-PROTO-004 | Implemented (code) | HW loopback pending |
| D1-PLC-001 | Baseline rule targets/actions | `r_app_engine.c` (`engine_rule_condition`, `engine_evaluate_ai_rules`) | Implemented | build |
| D1-PLC-002 | AND mask, compare, retentive timer/counter, 21-field editor | `r_ai_rule_t` fields; `engine_compare_value`, `engine_and_inputs_ok`, `engine_rule_condition`; `ui_ar_step_field`, `ui_refresh_ai_rules` | Implemented | build 374.360/240/234.792; HW rule tests pending |
| D1-UI-003 | Dedicated Program/Storage screen + dirty markers + separate Save Program/Save Settings | `r_ui_adapter.c` (`ui_st_create`, `ui_refresh_storage`, `ui_st_activate`, `ui_open_storage`); `r_app_model.h` dirty flags; `r_app_runtime.c` dirty/save targets | Implemented | build; HW UI test pending |
| D1-UI-003 data | Settings list entry + storage status | `ui_refresh_settings_list` row 5; `ui_refresh_storage` rows 0-5 | Implemented | build |
| D1-AI-001 | Runtime AI model switching (7 HuskyLens algorithms) + cumulative product counting + `AI product count` rule target | `r_app_model.h` (`algorithm`, `product_count`, `R_APP_RULE_TARGET_AI_COUNT`), `r_app_config.h` (`R_APP_AI_DEFAULT_ALGORITHM`), `r_app_runtime.h/.c` (`R_APP_CMD_AI_SET_ALGORITHM`, `R_APP_AI_ALGO_PACK`, `runtime_cmd_ai`, `runtime_ai_connect`, `runtime_ai_update_result`), `r_app_engine.c` (`engine_rule_condition`), `r_ui_adapter.c` (`ui_ai_model_step`, `ui_refresh_ai_detail`, `ui_ar_target_*`) | Implemented (code) | APP 427,104/5,088/253,964 + LCDTEST 15,880/0/7,452 EXIT=0 0 warnings 2026-12-25; HW HuskyLens test pending (TEST-HW-006) |

### 8.3 D2 trace matrix

| ID | Design requirement | Code / config | Status | Evidence |
|---|---|---|---|---|
| D2-FSP-001 | FSP Flash HP Data Flash stack | `ra/fsp/src/r_flash_hp/r_flash_hp.c`, `ra_cfg/fsp_cfg/r_flash_hp_cfg.h`, `hal_data.c` (`g_flash0_ctrl/cfg`) | Implemented | build; board test pending |
| D2-STOR-001 | Real Data Flash backend/partition | `src/services/system/src/r_storage_flash.c` (HOCO start with CGC register protection disabled, 64-byte chunks/WDT kicks) | Implemented | build; RTT boot shows `Flash ready`; write/power-cut test pending |
| D2-STOR-002 | Real A/B commit in `r_app_storage` | `r_app_storage.c` (`storage_flash_commit`, 41 blocks/slot) | Implemented | build; power-cut test pending |
| D2-STOR-003 | Boot restore + corrupt fallback | `R_APP_Storage_BootLoad`, `storage_scan_slots` | Implemented | build; HW pending |
| D2-WDT-001 | External WDT service P206/P205 | `src/services/system/src/r_wdt_ext.c/.h`; hooks in `r_app_main.c`, `r_app_runtime.c`, `lvgl_port.c` | Implemented | build; WDT fault test pending |
| D2-HW-003 | Custom board pin config | `ra_gen/pin_data.c`, `bsp_pin_cfg.h`, `hal_data.c`, `vector_data.*`, `r_iopin.h` | Implemented | build; FSP `configuration.xml` pin tab sync pending |
| D2-HW-004 | WDT pin enable/disable + service | `r_wdt_ext.c` | Implemented | build |
| D2-HW-008 | Internal Data Flash storage for 8 KB config | `r_storage_flash.c`, `r_app_storage.c` | Implemented | build; HW pending |
| D2-DTC-001 | DTC SPI async | SPI0 DTC TX instance `g_transfer_tx` in `ra_gen/hal_data.c/.h` (activation `VECTOR_NUMBER_SPI0_TXI`); `gp_dtc_vector_table` 108 B @ `0x20000000`, `R_DTC_Open` linked | Implemented (code); async flags remain 0 (blocking fallback) | APP/LCDTEST 0 warnings 2026-12-24; HW async-flush validation pending |
| D2-LCD-001 | ILI9341 2.8" red/SPI20 calibration | hardware | Pending-HW | - |
| D2-TOUCH-001 | Touch 4-corner affine calibration, persistence, footer hit zones | `r_touch.c/.h` calibration API + record at `0x08001800`; `r_display_service.c/.h` wrappers; `r_ui_adapter.c` Display/Touch sub-view + overlay + `ui_footer_zone/ui_bind_footer_zones`; `r_app_runtime.c` boot load | Implemented | build 0 warnings; HW calibration/footer tap test pending |
| D2-TEST-001 | Hardware test matrix (D2-TEST-001A..K + D1 feature tests) | `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md` | Pending-HW | checklist unchecked |
| D2-HW-001/002/005..010 | Schematic rework items | `docs/hardware/HARDWARE_SCHEMATIC_REVIEW.md` | Pending-HW | checklist unchecked |

### 8.4 Documentation trace

| Document | Purpose |
|---|---|
| `docs/IMPLEMENTATION_CHECKLIST.md` | master batch checklist D1..D6 + status snapshot + hardware test subitems |
| `docs/hardware/HARDWARE_BRINGUP_TEST_PLAN.md` | detailed board bring-up/test cases to close batch 2 |
| `docs/hardware/HARDWARE_SCHEMATIC_REVIEW.md` | schematic review findings + firmware closure status |
| `docs/design/PROGRAM_STORAGE_DESIGN.md` | storage record/partition/schema v2 + implementation notes |
| `docs/design/SMART_AI_RELAY_PRODUCT_PLAN.md` | product plan + implementation progress |
| `docs/design/SMART_AI_RELAY_UI_PLAN.md` / `UI_SCENARIO.md` | UI plan/scenario + dynamic screens 16-18 update |
| `D:/workspace/context/smart_relay_rvc/2026-12-22.md` | daily conversation/working context log |

### 8.5 State machine + logic review (2026-12-22 D1-SM)

| ID | Item | Code / function | Status | Evidence |
|---|---|---|---|---|
| D1-SM-001 | Central app lifecycle state machine (BOOT/INIT/RUN/SAFE/ERROR/RESET) | `src/applications/inc/r_app_state_machine.h`, `src/applications/src/r_app_state_machine.c` (`R_APP_SM_Init`, `R_APP_SM_Transition`, transition table) | Implemented | build 375.240/240/234.800; `[D1][SM]` logs |
| D1-SM-002 | Runtime integration + safety sync + snapshot state fields | `r_app_runtime.c` (`R_APP_Runtime_Init`, `R_APP_Runtime_Loop5ms`, `runtime_do_reset`); `r_app_model.h` (`r_app_sm_state_t`, `app_state/app_prev_state/app_transition_count`) | Implemented | build |
| D1-SM-003 | Logic review fix: AI Rules list rows were hidden after populate | `r_ui_adapter.c` `ui_refresh_ai_rules` (removed unconditional hide loop) | Fixed | build |
| D1-SM-004 | Logic review fix: reset rule timer/counter runtime state on Load Config | `r_app_engine.c` `R_APP_Engine_RuleRuntimeReset`; called from `runtime_cmd_load_config` | Fixed | build |
| D1-SM-005 | Logic review fix: invalid Save Config target normalized to ALL | `r_app_runtime.c` `runtime_cmd_save_config` | Fixed | build |

### 8.6 Gap closure trace (2026-12-22)

| ID | Item | Code / function | Status | Evidence |
|---|---|---|---|---|
| D1-STOR-007 | Split Program/Settings records, schema v3 independent A/B | `r_app_storage.h/.c` (`r_app_storage_program_blob_t`, `r_app_storage_settings_blob_t`, `storage_scan_group`, `storage_build_job_record`) | Implemented | Program 2352 B/37 blocks in 2560 B slot; Settings 272 B/5 blocks in 512 B slot; build |
| D1-SM-006 | Non-blocking save state machine | `R_APP_Storage_StartSave`, `R_APP_Storage_Process`, `r_app_runtime.c` (`runtime_storage_process`, `storage_busy/target/next_target`) | Implemented | build; UI responsiveness test pending HW |
| D1-SM-007 | Retentive timer/counter persistence | `r_app_engine.c` (`engine_ret_load/save`, `VBTBKR`) | Implemented | build; VBATT/CR2032 test pending HW |
| D1-UI-004 | Dirty markers across UI | `r_ui_adapter.c` Programs/Program Detail/AI Rules/Relay Schedule/Relay Details/Settings/Storage | Implemented | build; visual test pending HW |
| D1-TEST-001 | On-target self-test | `r_app_selftest.c/.h`; `R_APP_SM_SelfTest`, `R_APP_Engine_SelfTest`; called from `runtime_system_check` | Implemented | build; run in Diagnostics System Check on HW |
| D1-STOR-008 | Separate Save Program/Settings semantics | `storage_build_job_record` per group; runtime clears only target dirty flag | Implemented | build; semantic save test pending HW |

### 8.7 Internal FSP WDT (2026-12-22)

| ID | Item | Code | Status | Evidence |
|---|---|---|---|---|
| D2-WDT-002 | Internal FSP WDT secondary layer | `ra/fsp/src/r_wdt/r_wdt.c`, `ra/fsp/inc/api/r_wdt_api.h`, `ra/fsp/inc/instances/r_wdt.h`, `ra_cfg/fsp_cfg/r_wdt_cfg.h`, `hal_data.c` (`g_wdt0_ctrl/cfg`) | Implemented | build; reset test pending HW |
| D2-WDT-003 | Enable + runtime refresh | `r_system_service_cfg.h` (`R_SYS_SVC_ENABLE_WDT=1`); `r_app_runtime.c` refresh every 50 ms | Implemented | build; HW fault test pending |
