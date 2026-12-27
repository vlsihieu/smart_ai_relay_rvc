# Implicit contracts — rules the compiler cannot enforce

These are conventions the firmware relies on. None of them are checked by the type system or the
build, so breaking one fails silently at runtime (watchdog reset, untranslated UI, lost config,
regeneration regressions) rather than at compile time. New code must follow them; reviewers should
check them explicitly. Last audited against the tree at the LCD-recovery / comment-standardization
commits.

## 1. Watchdog servicing contract (most important)

- Two watchdogs run back-to-back once the runtime is up: external BD37 supervisor (**~200 ms**,
  `R_WDT_EXT_Service()`/kick pulse) and internal RA6M5 WDT (**~210 ms**, 16384 ÷ PCLKB/128).
- They are serviced at the top of `R_APP_Runtime_Loop5ms()` and inside long operations via hooks:
  - HuskyLens UART waits → `R_HUSKY_WaitHook()` (RX poll + TX complete loops)
  - RTC I2C waits → `R_RTC_WaitHook()` (I2C completion poll)
  - ILI9341 reset/init delays → `R_ILI9341_WaitHook()` (delays sliced to ≤10 ms steps)
  - LVGL full redraws → `lvgl_port_service_watchdogs()` from the flush callback (per 20-line chunk)
  - Data Flash erase/write chunks → kicked after every block/chunk in `r_storage_flash.c`
- **Rule:** any new blocking wait longer than ~50 ms (UART/I2C/SPI/file/flash) must poll one of
  these hooks (or add a new weak `*_WaitHook` in its driver header + a one-line strong override in
  `r_app_runtime.c` calling `runtime_service_watchdogs_from_wait()`), and long `SoftwareDelay`
  calls must be sliced to ≤10–20 ms steps. Forgetting this is exactly what caused the original
  "resets continuously / cannot enter menu" bugs.
- `APP_PRINT()` assumes the RTT up-buffer stays in `NO_BLOCK_SKIP` mode. Switching it to a blocking
  mode invalidates the watchdog budget everywhere.

## 2. Bounded-wait contract

- Every blocking driver wait must have a finite budget and, on timeout, abort the peripheral
  transfer so the FSP instance is not left `FSP_ERR_IN_USE` forever (see Husky `communicationAbort`,
  RTC `R_IIC_MASTER_Abort`, CJM410 `R_SCI_UART_Abort`, USB TX abort/reset-tail).
- Prefer one shared budget across retries/frames of a transaction (Husky ping) over
  `retries × timeout`.

## 3. UI ↔ runtime contract

- The UI adapter **never touches drivers**. UI actions only post `R_APP_Runtime_PostCommand()`
  (queue depth 16) or navigate screens; the runtime drains commands at the top of the loop.
- The runtime owns the single `r_app_snapshot_t`; the UI reads it read-only. New cross-layer data
  goes in the snapshot (fixed-size buffers, no malloc) and is produced/consumed at the existing
  points (engine tick, service polls, 200 ms UI refresh).
- Services are optional: failures in `runtime_service_inits()` degrade to warnings and the UI keeps
  running — **except** display/LVGL init, which is fatal. New services must register there and gate
  their `Process()` calls behind their ready flag.

## 4. Internationalization contract

- Any new user-visible string must be added to `src/applications/src/r_ui_i18n.inc` (exact final
  English text as key) or it silently stays English in Traditional Chinese mode. Strings built with
  `snprintf()` around values need a prefix/contains/suffix pattern rule in `ui_translate_text()`.
- If a translation introduces a CJK character that is not yet in the TC subset fonts, regenerate
  `lv_font_tc_{10,12,14}.c` (see `docs/ui/22-internationalization.md`) or the glyph renders as a box.
- Language choice persists only through **Save Settings** (`R_APP_CMD_SET_LANGUAGE` + dirty flag);
  rebooting without saving reverts to the stored/default language. User-data names (relay/program/
  device) are intentionally never translated.

## 5. Generated-code contract

- Never hand-edit generated files: EEZ output (`src/ui/core/src/{screens,styles,images,ui}.c` and
  generated headers), `ra_gen/**`, `ra_cfg/**`. They change only by regenerating from the owning tool.
- Exceptions that must be reapplied after regeneration: the diagnostic-pragma wrap around the LVGL
  include in `lv_font_tc_*.c` (see `docs/ui/22-internationalization.md`).
- `configuration.xml` + `R7FA6M5BH3CFC.pincfg` are the FSP Configurator source of truth for pins.
  Current audit state and the one remaining delta (P1100/P1101 USB-HS) are recorded in
  `docs/hardware/CONFIGURATION_SYNC.md` — read it before regenerating pins.

## 6. Data Flash map contract

The internal 8 KB Data Flash is fully allocated; new persistent data must find a free range and
check for overlap first:

| Offset | Contents |
|---|---|
| 0x0000 / 0x0A00 | Program record slots A/B (0x0A00 each) |
| 0x1400 / 0x1600 | Settings record slots A/B (0x0200 each) |
| 0x1800 | Touch calibration block (1 × 64 B) |
| 0x1840–0x2000 | Free |

- Saves go through the storage job state machine (erase → write → verify, one block per
  `R_APP_Storage_Process()` call, both watchdogs kicked per chunk). The only sanctioned direct
  writers outside it are the touch-calibration block APIs. Factory clear erases both groups.

## 7. LCD recovery contract

- A timed-out SPI transfer closes the transport in the ILI9341 driver (`spi_opened=false`); without
  recovery the panel stays black until reboot.
- Recovery policy lives in the display service (`r_display_svc_maybe_recover()`, exponential backoff
  over failed draws). **New draw entry points in `R_DISPLAY_SVC_*` must route failures through it**
  and retry once on success, or they reintroduce the black-screen failure mode.

## 8. Memory contract

- No `malloc`/`free` in firmware paths (none may be introduced casually): use static buffers and
  the LVGL static pool. Main stack is 4 KB (`BSP_CFG_STACK_MAIN_BYTES`); avoid stack arrays above
  ~256 B and keep deep call chains (LVGL render → flush → SPI burst) in mind.

## 9. Build/commit contract

- Before committing: `APP_DEMO_APP` and `APP_DEMO_LCDTEST` must both build with **0 warnings**
  (count warnings in the full log — incremental builds hide warnings from files that were not
  recompiled, e.g. the generated fonts).
- One feature per commit on the `spi_ek_ra6m5_ep` branch so any part can be reverted independently
  (`git revert <hash>`), in reverse order when later commits touched the same code.
- Comment style itself is standardized in `docs/COMMENT_STYLE.md`.
