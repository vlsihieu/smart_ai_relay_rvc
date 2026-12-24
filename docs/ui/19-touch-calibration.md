# UI 19 — Touch Calibration Overlay

| Field | Value |
|---|---|
| Type | Full-screen LVGL overlay built by the adapter (`s_cal_screen`), from Settings > Display/Touch |
| Entry | `Calibrate Touch` row (`ui_cal_start()`) |
| Exit | Done button, BACK key, or FRONT key (to Main Menu) |

## Purpose
Capture the 4 raw corner points of the resistive touch panel, solve the affine map, persist it to
Data Flash, and let the operator verify tracking with a test dot — all without rebooting.

## Flow
1. **Capture**: 4 targets in order — `(16,16) (303,16) (16,223) (303,223)` (design space).
   A 10 ms timer (`ui_cal_timer_cb`) samples raw coordinates (`R_DISPLAY_SVC_TouchReadRaw`);
   up to 12 bursts are averaged per point, latched on release; degenerate samples are rejected
   by the affine solver. Axis swaps/flips are tolerated by construction.
2. **Save**: `R_DISPLAY_SVC_TouchCalibrationApply()` solves and `...Save()` writes the 36-byte
   record (magic `0x4C414352` 'TCAL' family, version 2, CRC-32) to Data Flash `0x08001800` with
   read-back verification.
3. **Verify (test mode)**: a blue dot follows the calibrated coordinates with raw/px readouts;
   *Done* keeps the calibration, *Cancel* discards it (previous record/legacy transform restored).

## Fallback & persistence
Boot loads the record before LVGL starts (`R_DISPLAY_SVC_TouchCalibrationLoad()` in runtime init);
absent/invalid → compiled legacy transform (still usable, less accurate). *Reset Calibration*
factory-clears the record back to legacy. In `APP_INPUT_MODE_BUTTONS` the start is refused with a
toast (touch is never polled in that mode); hardware keys still exit the overlay safely if it was
opened before switching modes.

## Code map
Create/show: `ui_cal_create()`, `ui_cal_start()`, `ui_cal_show_target()`, `ui_cal_show_test()`;
capture: `ui_cal_capture()`, `ui_cal_timer_cb()`, `ui_cal_done_or_cancel()`, `ui_cal_stop()`;
service: `R_DISPLAY_SVC_Touch*Calibration*` in `src/services/display/`, math in
`src/drivers/ili9341/r_touch.c` (`R_TOUCH_CalibrationApply`).

## Verification
Code complete. Pending on HW (TEST-HW-003): 4 corners + center accuracy, test-dot tracking,
save → reboot load, reset-to-legacy.
