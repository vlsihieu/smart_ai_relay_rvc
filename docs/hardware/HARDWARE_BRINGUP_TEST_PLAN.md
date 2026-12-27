# Hardware Bring-up & Test Plan - Batch 2 (Phase 1 closure + real storage)

- Date: 2026-12-22
- Scope: test board Smart Relay v2 (RA6M5 + 2.8" ILI9341 + XPT2046 + PS2805-4 I/O + APAN3112 relays + DS1307 + ISO1500 + CJM410 + HuskyLens) to close batch 2.
- Build baseline: `APP_DEMO_LCDTEST` selector; APP build text 370.064 / data 240 / bss 234.480; LCDTEST 14.588 / 0 / 7.296 (0 warnings).
- Trace IDs: `D2-TEST-001..012`.

## 0. Hardware pre-check (must pass before flashing) - D2-TEST-001

- [ ] Measure 3.3 V rail: expected ~3.30 V.
- [ ] Check U12: schematic is `BD37B34` (3.4 V detector); replace with `BD37B28` (2.8 V) or `BD37B29` (2.9 V) OR verify rail/U12 works. Measure `RESET_MCU` after power-up: must be ~3.3 V (not held low).
- [ ] RTC supply: DS1307 requires 4.5-5.5 V; board currently feeds 3.3 V -> replace with 3.3 V RTC or fix 5 V + I2C level shift before RTC test.
- [ ] 24 V input via current-limited supply (~0.3-0.5 A first power-up); measure 12 V, 5 V, 3.3 V; no overheating/short; relay coil rail 12 V present.
- [ ] Confirm current build uses updated generated pin config (`ra_gen/pin_data.c` etc.). FSP Configurator `configuration.xml` pin tab is still legacy EK and must be synced before regeneration, but is not required to flash this build.

## 1. LCD + touch - D2-TEST-002

- [ ] Select `APP_DEMO_SELECT = APP_DEMO_LCDTEST`, build/flash, open RTT log.
- [ ] Pass: ILI9341 displays red phase cleanly; SPI 20 MHz stable, no garbage/flicker.
- [ ] If unstable: test fallback `spbr=2` (~13.3 MHz) then `spbr=4` (~8 MHz) in `g_spi_master_ext_cfg` / clock config.
- [ ] Verify color/rotation/INVON/BGR on actual 2.8" panel.
- [ ] Touch: test 4 corners + center; record raw values for all 4 corners, update `R_TOUCH_*` calibration constants if off; full 320x240 hit-test passes.

## 2. Application boot + WDT - D2-TEST-003/004

- [ ] Select `APP_DEMO_APP`, build/flash.
- [ ] Pass: boots to HOME; runs >5-10 min without unexpected reset; RTT shows `[D2][WDT] external WDT enabled (P206=1, P205 pulse every 50 ms, timeout ~200 ms)`.
- [ ] WDT fault test: freeze main loop / hold `WDT_CLK` low via debugger -> board must reset within ~0.2-0.3 s and boot again.
- [ ] Verify LCDTEST/RELAY/IOPIN demos do not reset from external WDT (WDT disabled during demo).
- [ ] Check reset cause/status after WDT reset.

## 3. Inputs X1-X12 and outputs Y1-Y8 - D2-TEST-005/006

- [ ] Apply 24 V to X1-X12 against `COM_IN` one by one -> UI/input mask changes correctly; note 12 V may be below design threshold (24 V intended).
- [ ] Test rule input ON/RISE/FALL/OFF, edge counter, timers.
- [ ] Toggle Y1-Y8 manually -> relay clicks; measure continuity `OUT_RELAY_n` - `COM_OUT` for each.
- [ ] Test global safe state / reset / power-cut while relays ON -> all relays OFF after reset/power loss.
- [ ] Test pulse timing (500 ms/3 s), relay simultaneous ON thermal check (ULN/relay/12 V rail).

## 4. RTC / RS485 / USB / Wi-Fi / AI - D2-TEST-007

- [ ] RTC on IIC0 P400/P401: read/write time; CR2032 backup keeps time after power-off.
- [ ] RS485: transmit/receive at 19200 8N1 (PC-LINK frame or simple terminal), verify DE/RE direction control.
- [ ] USB CDC: enumerate and echo/console.
- [ ] CJM410 UART: AT command response; verify JP3/JP4 mode straps (GPIO4 high = UART).
- [ ] HuskyLens/AI UART on P613/P614: probe/response; recognition test.

## 5. Real Data Flash storage - D2-TEST-008..011 (core batch 2)

1. [ ] In APP Settings, edit config (relay safe mask/pulse, rule, schedule) -> **Save Config**.
2. [ ] RTT contains `[D2][STOR] save ok: slot=A seq=1 ...`.
3. [ ] Reset and full power-cycle -> RTT contains `[APP] Boot config restored: slot=A seq=1 ...`; UI/config restored exactly.
4. [ ] Save again -> slot B, `seq=2`; save third time -> slot A, `seq=3`.
5. [ ] Power-cut during save (cut 24 V while erasing/writing) -> next boot must use previous valid slot, config intact.
6. [ ] Corrupt active slot (debugger write/erase or partially program) -> boot must fall back to other valid slot.
7. [ ] Corrupt both slots / blank flash -> boot compiled defaults + storage error status.
8. [ ] Factory Reset -> both slots erased; next boot defaults.
9. [ ] Save while relays pulsing/AI scanning -> relay scan unaffected, WDT does not reset, save completes.
10. [ ] Record save duration, slot, seq, CRC; verify Program record 2352 B/37 blocks + Settings record 272 B/5 blocks (schema v3) at `0x08000000`/`0x08001000`.

## 6. Acceptance criteria to close batch 2

- [ ] Board boots reliably after U12/reset and RTC supply fixes.
- [ ] LCD + touch calibrated and stable; no unintended resets.
- [ ] WDT fault test passes (~0.2-0.3 s reset) and runtime does not reset.
- [ ] X1-X12 + Y1-Y8 + safe state pass.
- [ ] Flash save/restore/power-cycle/power-cut/corrupt fallback/factory reset pass.
- [ ] Save does not break relay/AI/UI timing and no WDT timeout during flash ops.
- [ ] Test results (RTT logs, rail measurements, raw touch corners) attached and checklist marked.

## 7. Not in batch 2 / still open

- DTC SPI async (`p_transfer_tx` still NULL; async flush disabled) - Phase 1 follow-up.
- Internal FSP `r_wdt` stack not enabled; external hardware WDT is primary.
- 24 V input buck margin/reverse polarity, input TVS/RC, output snubber/fuse, USB ESD, analog front-end, safety relay/E-stop, external QSPI for large ladder/Web/OTA - hardware changes.
- `configuration.xml` pin tab sync in FSP Configurator before any regenerate.


## 8. D1-PLC-002 / D1-UI-003 feature tests (after hardware boot/WDT pass)

- [ ] **D1-PLC-002 / D1-UI-003** Settings row 5 opens **Program / Storage** dynamic screen (18th screen); footer Back returns to Settings.
- [ ] Dirty markers: edit an AI/PLC rule or schedule -> Program row shows `UNSAVED *`, title badge `UNSAVED`; change relay safe state/pulse preset -> Settings row `UNSAVED *`.
- [ ] Separate saves: tap **Save Program** -> Program row `SAVED`, Settings stays `UNSAVED`; tap **Save Settings** -> Settings `SAVED`; RTT shows `[D2][STOR] save ok` slot/seq/CRC.
- [ ] Load Config loads saved slot A/B and clears both dirty flags; row shows slot/seq/CRC.
- [ ] PLC editor 21 fields (scroll 6 visible rows): Enabled, Target, Min/Preset, Compare, Compare val, Relay, Action, Pulse/Time, Retentive, AND X1..X12.
- [ ] AND mask: enable rule target X1 ON with AND X2, X3 -> relay follows only when X1/X2/X3 all ON; remove X2 -> X1+X3 only.
- [ ] Compare: counter X4 with compare `>` threshold 3 -> relay pulse on 4th edge; test `<`, `=`, `>=`, `<=`; timer compare uses seconds.
- [ ] Retentive counter: count stays after threshold; disable then re-enable rule resets count. Retentive timer latches ON after preset; disable/re-enable resets. Non-retentive counter resets on trigger; periodic timer wraps.
- [ ] Save schema v2 -> reset/power-cycle -> all new fields (AND/compare/retentive) restored and rules behave the same.


## 9. Gap-closure tests (schema v3 / non-blocking / retentive / selftest)

- [ ] **Non-blocking save**: start Save Program, verify UI/touch/relay scan continues during ~0.4-1 s save; RTT shows save start → save ok.
- [ ] **Semantic separation**: change Settings (safe mask/pulse) + edit Program rule -> Save Program -> power-cycle: Program persisted, Settings remains previous saved value; then Save Settings -> power-cycle: both persisted.
- [ ] **Schema v3 independent A/B**: Save Program twice -> P:A#1 -> P:B#2; Save Settings twice -> S:A#1 -> S:B#2; corrupt one group does not invalidate the other.
- [ ] **Retentive persistence**: retentive counter counts to value, device reset/power-cycle with CR2032 -> count restored (test timer phase too within 100 ms); disable rule resets count (persisted); without battery backup -> magic invalid -> starts at 0.
- [ ] **Dirty markers**: edit rule -> `*` on AI Rules/Programs/Program Storage; edit schedule -> `*` Relay Schedule; edit safe/pulse -> `*` Relay Details/Settings; save clears matching markers.
- [ ] **Self-test**: Diagnostics System Check logs `[D1][TEST] ... PASS` for CRC32, GENIE parser, storage validation, SM transitions, compare/AND.
- [ ] **System Check result**: last_check_pass true with all peripherals healthy; logs captured.
