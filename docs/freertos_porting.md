# FreeRTOS Porting (RA6M5 / FSP) - Phase 0-2b

## Current status (updated 29/12/2026)
- `configuration.xml` was edited directly: the mistakenly added FreeRTOS+FAT stack was removed; FSP FreeRTOS port module (`module.middleware.rm_freertos_port`) + `config.awsfreertos.thread` were added (static allocation, tick hook enabled, idle hook disabled). The hand-written `FreeRTOSConfig.h` was deleted; FSP generates `ra_cfg/freertos/FreeRTOSConfig.h`.
- `R_APP_USE_FREERTOS` is now `1`. LVGL tick/WDT moved to `vApplicationTickHook()`; idle/timer task memory is provided staticaly in `r_app_rtos.c` (no heap module).
- FSP generation copies the kernel + Renesas port into `ra/` but does not emit `FreeRTOSConfig.h` for this configuration, so the hand-written config lives at `smart_ai_relay_rvc_freertos/src/applications/inc/FreeRTOSConfig.h` (static allocation only). If a future GUI change makes FSP generate `ra_cfg/freertos/FreeRTOSConfig.h`, delete the hand-written one to avoid ambiguity. Clock validation messages (PCLKD/ADC ratio) are pre-existing and do not block generation.
- Next step in e2studio: reload `configuration.xml` from disk (do NOT save the old editor buffer), Refresh, **Generate Project Content**, then Build.

## Previous status
- `develop` source was originally bare-metal (`R_APP_Runtime_Loop5ms()` cooperative loop).
- Local worktree `fix/develop-port-main-ai-fixes` contains Phase 0-2b source-level FreeRTOS integration:
  - `R_APP_USE_FREERTOS` switch in `smart_ai_relay_rvc_freertos/src/applications/inc/r_app_config.h` (default `0`).
  - `smart_ai_relay_rvc_freertos/src/applications/inc/FreeRTOSConfig.h`
  - `smart_ai_relay_rvc_freertos/src/applications/inc/r_app_rtos.h`, `smart_ai_relay_rvc_freertos/src/applications/src/r_app_rtos.c` (`GuiTask` + `AiTask`)
  - Runtime split: `R_APP_Runtime_StepCore()` / `R_APP_Runtime_StepAi()` in `smart_ai_relay_rvc_freertos/src/applications/src/r_app_runtime.c`
  - App entry selects RTOS/bare-metal in `smart_ai_relay_rvc_freertos/src/applications/src/r_demo_app.c`

## What is still required (must be done in smart_ai_relay_rvc_freertos/FSP)
1. Add FreeRTOS to the RA FSP project (`configuration.xml`) using FSP FreeRTOS component/port for RA6M5 (Cortex-M33).
2. Generate FSP code so the FreeRTOS kernel + port sources are included in the build.
3. Set `R_APP_USE_FREERTOS` to `1`.
4. Build and flash.

## FSP integration checklist
- In e2studio RA Configurator: add `FreeRTOS` (FSP port) stack/component for RA6M5.
- Confirm heap/tick settings match project needs (or keep `FreeRTOSConfig.h` aligned with FSP-generated config; avoid duplicate config definitions).
- Confirm tick source/handler:
  - FSP FreeRTOS port usually owns SysTick/PendSV/SVC handlers. Do **not** double-define handlers.
  - If using FSP-generated FreeRTOS config, prefer FSP's handler mappings and remove/avoid conflicting macros in `FreeRTOSConfig.h`.
- Confirm interrupt priorities:
  - Any ISR calling FreeRTOS `...FromISR()` must have logical priority >= `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` (numerically >= configured threshold).
  - SCI/UART callbacks used by HuskyLens/RS485/USB must be reviewed when moved to ISR-driven RTOS mode.
- Confirm stack sizes with `uxTaskGetStackHighWaterMark()`.

## Runtime model (Phase 2b)
- `GuiTask` (5 ms): core step (LVGL handler, command drain, services, RTC/input, rules/state machine, UI refresh).
- `AiTask` (50 ms loop, paced by runtime timers): HuskyLens boot probe/query/reconnect.
- AI blocking UART I/O is executed outside the runtime state lock; snapshot/state mutation is committed under lock.
- AI UI commands that block (reconnect/set algorithm/test/disable-close) are deferred to `AiTask` via internal request flags.

## Known limitations / next hardening
- Replace internal AI request flags with a FreeRTOS queue.
- Split UI LVGL rendering and non-LVGL app logic if needed (separate mutex domains).
- Move RS485/USB/IO polling to event/ISR-driven paths where possible.
- Validate on hardware: boot, UI responsiveness, AI unplug/replug, model switch, RTC, RS485, USB.