# 11 — Runtime, Engine & Application State Machine

Full doc: [`../../modules/11-runtime-engine.md`](../../modules/11-runtime-engine.md) · Index: [`../README.md`](../README.md)

## Short summary

The application core: owns the 5 ms cooperative loop, the single
`r_app_snapshot_t` every other layer reads, the command queue between
UI/GENIE and control logic, and the engine that arbitrates relay outputs
(priority **SAFETY > MANUAL > RULE > SCHEDULE** per channel). One
`r_app_state_machine_t` (BOOT/INIT/RUN⇄SAFE/ERROR/RESET) is synced from
`safety_active` every loop; system status is derived from the 16-entry error
ring (WARNING iff unacknowledged entries exist, else READY).

- Source: `src/applications/src/r_app_runtime.c/.h`, `r_app_engine.c/.h`, `r_app_state_machine.c/.h`, `r_app_model.h`, `r_app_selftest.c`
- Module ID: `MOD-RUNTIME` (D1-RT, D1-SM) · Overview: `../../DESIGN_OVERVIEW.md` §4–§7

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| FSP instance | **None of its own** — application layer; it polls every service and kicks the system watchdog |
| Watchdog | `g_wdt0` (WDT instance in the system config) — kicked once per loop iteration with the measured elapsed time (clamped 1…100 ms) |
| Depends on | All services (polling): buttons (01), relay (02), display/UI (04/10), RTC (05), RS485 (06), Husky (07), USB (09), storage (12), GENIE (13) |
| Interrupts / DTC | None allocated by this module (all peripheral IRQs belong to the driver instances above) |

Per-iteration order: measured elapsed → WDT kick → drain commands → storage
job step → GENIE poll → buttons/relay/sys/AI (600 ms boot probe, 200 ms poll)/
RTC (1 s)/inputs poll → engine tick → state sync → toast countdown → adapter
key input → LVGL handler → adapter refresh (200 ms).

## Notes

- **Optional services, mandatory display:** boot brings display/LVGL up first
  (a panel failure is the only fatal one → state machine ERROR, halt); every
  other service may fail with a warning + error-log entry and the loop
  continues degraded.
- AI subsystem: 4 slots (`ai[4]`), exactly one wired module — `ai[0]`
  HuskyLens (module 07); algorithm switched at runtime via
  `R_APP_CMD_AI_SET_ALGORITHM` (session only, rollback on failure).
- Command queue: fixed 16-entry ring (`R_APP_CMD_QUEUE_SIZE`, power of
  two) of `(cmd, arg)` items drained at the start of each loop.
  `R_APP_Runtime_PostCommand()` returns false before init or when full;
  on full the runtime logs and toasts once per overflow until a command is
  drained, and the dropped command is not executed.
- Self-tests (`r_app_selftest.c`, Diagnostics → System Check) are pure logic:
  no Flash writes, no relay drives.
- Runtime is only linked into `APP_DEMO_APP`; in LCDTEST builds it is
  compiled but GC'd out.
