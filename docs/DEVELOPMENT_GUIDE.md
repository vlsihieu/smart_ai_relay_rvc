# Smart AI Relay - Development Guide

- Date: 2026-12-22
- Project root: `D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio`
- Product plan: `docs/design/SMART_AI_RELAY_PRODUCT_PLAN.md`
- Current context note: `D:\workspace\context\smart_relay_rvc\2026-12-22.md`

## 1. Repository layout

| Path | Purpose |
|---|---|
| `src/drivers/**` | Hardware access only: GPIO/SPI/UART/I2C/display/relay/input/camera/WiFi/USB. No app/UI logic. |
| `src/services/**` | Wraps drivers, lifecycle/error handling/state snapshots, optional services. No UI/LVGL. |
| `src/applications/inc`, `src/applications/src` | Model, engine, runtime, UI adapter, demos (`r_demo_*`). |
| `src/ui/core/inc`, `src/ui/core/src` | EEZ-generated `screens.c/h`, `ui.c/h`, images/fonts/styles + project glue `lvgl_port.c`. Do not hand-edit generated files; use adapter/dynamic LVGL overlays. |
| `src/ui/screens/**` | Legacy UI code, not used by current app. |
| `src/third_party/lvgl` | LVGL 8.3.11 + `lv_conf.h`. |
| `ra/fsp`, `ra_gen`, `configuration.xml` | Renesas FSP driver stack and generated config. |
| `docs/**` | Design, modules, UI scenario/plan, product plan, traceability. |
| `Debug/**` | e2studio generated build files; manual additions to `Debug/src/applications/src/subdir.mk` are lost on regeneration. |

## 2. Layering rules

```
ui/core + r_ui_adapter  ->  r_app_runtime (command queue/snapshot)  ->  engine/model
                                   |
                                   v
                              services/**  ->  drivers/**  ->  FSP/HW
```

- UI callbacks must not call drivers/services directly; only mutate adapter cursor state or post `R_APP_Runtime_PostCommand()`.
- Runtime command queue: fixed 16-entry ring `(cmd, arg)` (`R_APP_CMD_QUEUE_SIZE`, power of two) drained at loop start. `R_APP_Runtime_PostCommand()` returns `false` before init/full; when full the command is dropped, runtime logs `[APP] CMD queue full - dropped cmd=.. arg=..`, and toasts `"System busy - try again"` once per overflow until a queued command is drained.
- No direct driver includes/calls from `src/ui/core/**` or runtime/adapter (`r_app_runtime`, `r_ui_adapter`, `r_app_engine`). Demo files `r_demo_*` intentionally call drivers/services directly for hardware bring-up.
- Display path: `lvgl_port.c` -> `R_DISPLAY_SVC_BlitRgb565()` / `R_DISPLAY_SVC_TouchProcess()` -> `R_ILI9341_*` / `R_TOUCH_*`.
- Add new service APIs in `src/services/<module>/inc` and implement in `.c`; keep config in `*_cfg.h`.

## 3. Build

```powershell
make -C "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug" -j8 all
arm-none-eabi-size --format=berkeley "D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio\Debug\spi_ek_ra6m5_ep.elf"
```

- Selector in `src/applications/inc/r_app_config.h`:
  - `APP_DEMO_SELECT = APP_DEMO_APP` - default/restored state, full Smart AI Relay app.
  - `APP_DEMO_SELECT = APP_DEMO_LCDTEST` - small LCD probe/diagnostic build.
- After UI/full-app testing, restore selector to `APP_DEMO_APP` unless diagnostic build explicitly requested.
- Both configs must build with **0 warnings** under strict flags:
  `-Wall -Wextra -Wconversion -Wsign-conversion -Wmissing-declarations -Wshadow -Waggregate-return -Wunused`.
- Third-party LVGL/EEZ headers are wrapped with `#pragma GCC diagnostic push/ignored "-Wconversion"/"-Wsign-conversion"` then pop; do not disable warnings for our own code except documented LVGL bitfield/style call sites.
- Debug link needs `-ffunction-sections`/`-fdata-sections` so unused app/demo objects are GC'ed out of LCDTEST.

Latest verified sizes (2026-12-24, after touch calibration/footer zones + display-service wrappers):
- `APP_DEMO_APP`: `387.192 text / 248 data / 243.964 bss`
- `APP_DEMO_LCDTEST`: `14.756 text / 0 data / 7.296 bss`

## 4. Hardware / FSP config notes

- Clock fix already applied in `ra_gen/bsp_clock_cfg.h`, `configuration.xml`, `ra_gen/hal_data.c`:
  - PLL 160 MHz (XTAL 20 MHz `/2 *16`), ICLK 160 MHz, PCLKA 80 MHz (SPI0 20 MHz `spbr=1, brdv=0`), PCLKB 10 MHz (keeps UART/IIC baud tables), PCLKC 5 MHz, PCLKD 20 MHz, BCLK 10 MHz, FCLK 5 MHz.
  - FSP regeneration overwrites these; reset clock source PLL x16, dividers, SPI0 20 MHz (fallback `spbr=2` ~13.3 MHz or `spbr=4` ~8 MHz) and regenerate.
- LCD 2.8" ILI9341 pins: SPI0 P700/P701/P702, CS P406, DC P703, RESET P704; touch XPT2046 P109/P110/P111/P112 + P301 IRQ (bit-bang, `R_TOUCH_CLK_DELAY_US=1`).
- Touch calibration: runtime 4-corner affine calibration (Settings > Display / Touch > Calibrate Touch) survives
  reboot in Data Flash `0x08001800`; compiled legacy constants remain the fallback. Adapter/runtime access touch
  calibration and diagnostics only through `R_DISPLAY_SVC_Touch*` wrappers (never direct `R_TOUCH_*` calls).
- Footer taps: transparent full-height hit zones inside each footer (left 128 px soft/back, right 192 px hint/select)
  are injected by the adapter without editing `screens.c`; add new screens through `ui_bind_footer_zones()`.
- Data Flash backend (`r_storage_flash.c`) clears `HOCOCR.HCSTP` with CGC register protection disabled
  (`R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_CGC)`); writes are ignored if PRCR.PRC0 stays protected and
  `R_STORAGE_FLASH_Open()` fails with `HOCO not stable`.
- FSP SPI DTC is not wired (`p_transfer_tx = NULL`) even though configuration XML mentions DTC; async flush scaffold exists but currently falls back blocking.
- Report control loop uses SysTick 1 ms + LVGL tick; `lvgl_port_delay_ms()` waits with WFI.

## 5. Coding conventions

- ASCII UI strings + UTF-8 glyphs via macros; Montserrat fonts lack Vietnamese diacritics.
- Fixed-size buffers (`snprintf` bounded), no `malloc` in app/UI code; LVGL owns its heap (`LV_MEM_SIZE=192 KB`).
- All UI text/color updates go through cached helpers (`ui_set_text`, color compare `.full`) to avoid needless invalidations.
- Use `uint32_t`/casts carefully for strict conversion/sign warnings.
- Header includes: `#pragma GCC diagnostic push/pop` around `lvgl/lvgl.h`/`ui.h` in our `.c` files.
- New app `.c` files must be added manually to `Debug/src/applications/src/subdir.mk` (check e2studio regen) or placed in an existing compiled file.
- Do not edit EEZ generated `screens.c`, `screens.h`, `ui.c`, `images.c`, `styles.c`, `fonts.c`; dynamic screens are built with LVGL in adapter (Relay Details, AI Rules) and icon overlays via `ui_overlay_icon()`.
- Keep code comments describing non-obvious behavior and document every build/behavior change in `docs/design/SMART_AI_RELAY_UI_SCENARIO.md` and `docs/design/SMART_AI_RELAY_UI_PLAN.md` (or product plan appendix).

## 6. Feature workflow

1. Clarify requirement against NOTE PDF / product plan.
2. Update model/engine/runtime/service design before UI hook.
3. Implement in correct layer; keep services optional and non-blocking.
4. Build both `APP_DEMO_APP` and `APP_DEMO_LCDTEST` with 0 warnings; record sizes.
5. Restore `APP_DEMO_SELECT = APP_DEMO_APP`.
6. Update docs and context note under `D:\workspace\context\smart_relay_rvc\<YYYY-MM-DD>.md`.
7. If hardware behavior changed, add test checklist item and mark not verified until board test.

## 7. Review checklist

- Layer violation? (driver/service includes or calls in UI/runtime/adapter)
- Unbounded blocking / infinite loops? delays must be bounded; main loop must stay responsive.
- Integer warnings: conversions, shifts, `%` with signed values, array bounds.
- Buffer sizes: model strings, `snprintf`, command packing (`R_APP_AI_RULE_PACK` 3+3+26 bits).
- Relay arbitration: SAFETY > MANUAL > RULE > SCHEDULE, pulse edge/retry, safe outputs before reset.
- UI state machine: back/soft/hint/select/move for all screens; dynamic screen flags reset in `ui_goto`.
- FSP regeneration impact (clock/pin/peripheral config).
- Docs/context updated with date and exact paths.

## 8. Hardware test quick checklist

- LCD: flash LCDTEST -> phase 1 ILI9341 red 5 s; RTT ID logs; then APP_DEMO_APP HOME/icons/colors/orientation.
- Touch: 4 corners + center; run Settings > Display / Touch > Calibrate Touch, check test dot tracks, Reset
  Calibration, reboot and confirm `Calibration: Custom` / `[DISP][TOUCH] cal loaded`; verify footer hint/soft zones
  (`Select a function >` on Main Menu and bottom-right hints on other/dynamic screens) without physical buttons.
- Relay: R1-R8 manual on/off, pulse presets 500 ms/1 s/2 s/5 s/10 s, safe state per relay, global safe mode.
- Inputs: X1-X12 state/rising/falling, timer/counter rules.
- AI: HuskyLens probe/query, ID/unknown detection, AI rules Follow/Pulse.
- RTC/schedules: set date/time, verify next action and schedule windows (including overnight).
- Comm: RS485 loopback, CJM410 AT/SoftAP/TCP, USB CDC enumerate.
- Power-cycle: safe state outputs, config persistence (once Flash phase implemented).

## Program storage + Hybrid C/Assembly rules (2026-12-22)

- Program storage: see `docs/design/PROGRAM_STORAGE_DESIGN.md`. Never write flash from UI callbacks; runtime queues `R_APP_CMD_SAVE_CONFIG` and storage state machine writes chunked A/B records with CRC32. Save status/error exposed in snapshot and Diagnostics. Keep program/config partition separate from OTA/firmware partition.
- Hybrid C + Assembly: keep C for FSP/BSP, LVGL/EEZ, network/Web/OTA, ladder compiler/VM, complex logic. Add assembly only in `src/asm/` (`.S`) with C headers/wrappers, AAPCS ABI, documented clobbers, per-module fallback macro (for example `R_APP_USE_ASM_*`). Same GCC/linker script; export ELF/map/symbols for Web IDE/OTA manifest (`C` / `C+ASM` / `ASM`). Full hand-written assembly for LVGL/FSP is not default.
- Storage implementation status: blocked on FSP Flash/OSPI driver stack; do not fake persistence in RAM-only builds.