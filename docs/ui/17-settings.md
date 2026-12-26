# UI 17 — Settings (list + Date&Time + Device Info + Display/Touch)

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_SETTINGS` (14), EEZ, objects `settings_item0..9` + sub-view reuse |
| Refresh | `ui_refresh_settings()` → list/datetime/devinfo/display helpers |
| Entry | Main Menu tile 6 |

## Purpose
Device configuration hub. One EEZ screen hosts 4 views (LIST / DATETIME / DEVINFO / DISPLAY);
sub-views reuse the same rows — the adapter swaps their content and tracks the return row
(`s_set_ret`) so BACK from a sub-view lands back on the originating list row.

## LIST view (10 rows, 5-row scrolling window)
Badge `(sel+1)/10` (+ amber `*` when `dirty_program || dirty_settings`):

| Row | Label | Action |
|---|---|---|
| 0 | Scan QR Code → | QR Screen (#18) |
| 1 | Language = English | Toast `Language: English only` (no i18n by design) |
| 2 | Date & Time = HH:MM/`--:--` | DATETIME editor |
| 3 | Network → | Status Network (#15) |
| 4 | Display = 320x240 | DISPLAY/Touch sub-view |
| 5 | Program / Storage | Dynamic screen #13 |
| 6 | Load Config | Post `LOAD_CONFIG` (highest valid Flash record) |
| 7 | Device Information → | DEVINFO |
| 8 | Restart Device | Double-press within 3 s → `SYSTEM_RESTART` |
| 9 | Factory Reset | Double-press within 3 s → `FACTORY_RESET` (confirm state shows `Tap again` amber) |

## DATETIME view (6 compact rows)
Year (2000–2099) / Month (1–12) / Day (month/leap-aware clamp) / Hour / Minute / Save.
Initialized from the RTC when valid (else 2026-01-01 00:00). RIGHT/SELECT/tap = +1, LEFT = −1;
Save stages the value and posts `RTC_SET`.

## DEVINFO view (5 rows)
Firmware, Board, Uptime, Last Reset, MCU UID (truncated). Any confirm/back returns to LIST.

## DISPLAY/Touch sub-view (5 rows)
`Calibrate Touch` (opens [19-touch-calibration.md](19-touch-calibration.md)), `Reset Calibration`,
live `Touch Raw` / `Touch Pixel` readouts, `Calibration` status (custom record vs legacy fallback).

## Keys
LIST/ sub-views: UP/DOWN move (LIST wraps 0–9, window follows), LEFT/RIGHT step values in DATETIME,
SELECT/hint = row action (`OK: Open`/`OK: +1`/`Back →` per view), BACK → list → Main Menu.

## Code map
Refresh `ui_refresh_settings()` + `ui_refresh_settings_list/datetime/devinfo/display()`;
activate `ui_settings_activate()` / `ui_display_activate()` / `ui_datetime_step()`;
confirm state `s_confirm/s_confirm_until`.

## Verification
Code complete. Pending: sub-view fit (10-row list window, datetime rows) on the fitted panel.
