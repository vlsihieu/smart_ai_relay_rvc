# TRACEABILITY — System-wide ID Registry for Smart Relay PLC (RA6M5)

> Purpose: a single place to look up **ID → issue/item → file changed → status → verification evidence**,
> used for fixing bugs and further extensions without digging through long documents again.
> When reporting a new bug or requesting a further fix, just state the ID (e.g. "fix OPEN-006", "do TASK-P1-001").
>
> Source documents: `SAD.md` (architecture) · `SUD.md` (operation) · `DRIVER_DESIGN_RA6M5.md` (drivers, section 4 lists fixed bugs)
> · `PLC_DESIGN.md` (phased PLC scenario) · `spi_ek_ra6m5_ep/e2studio/VSCODE.md` (build/flash/debug).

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
| UI-006 | Implemented | VS Code integration: `.vscode/settings/tasks/launch/extensions` + `VSCODE.md` (IntelliSense, build, J-Link flash, F5 debug) | `e2studio/.vscode/**`, `e2studio/VSCODE.md` | Implemented | Valid JSON; task build command exits 0 |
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
| OPEN-009 | Major (HW) | Touch calibration hard-coded for 1 rotation/framing; not yet measured on real hardware | Touch offset when orientation changes | Calibrate 4 corners on the board, update constants in `r_touch.h` (TEST-HW-003) |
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
| TEST-HW-003 | Touch the 4 corners + screen center, record coordinate offsets | Used for OPEN-009 calibration if offset |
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
