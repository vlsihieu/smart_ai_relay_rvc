# UI 16 — Status: Diagnostics

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_STATUS_DIAG` (13), EEZ, objects `status_diag_item*` |
| Refresh | `ui_refresh_status_diag()` |
| Entry | Status Network (hint/SELECT) |

## Purpose
Where faults are seen and cleared: run the built-in self-check, browse the error history, ACK
entries, clear ACKed history. Dual-view screen (MAIN ⇄ HISTORY) reusing the same widgets.

## MAIN view (3 action rows)
- Badge `ALL OK` (green) or `n WARN` (red), `n` = unacknowledged count.
- `Run System Check` — badge `OK`/`ISSUES`; runs the on-target self-tests (CRC, GENIE, storage
  validation, state machine, PLC helpers) plus service-readiness + RTC/AI checks; result lands in
  `last_check_pass` and the log.
- `View Error History` — badge = current entry count; opens HISTORY.
- `Clear History` — removes ACKed entries (toast confirms, or `Nothing to clear`).

## HISTORY view (3 rows/page)
- Title `ERROR HISTORY`, badge `Page x/y`; rows `E<code> <text>` + `HH:MM`
  (unACKed red/amber, ACKed gray shown as `ACK HH:MM`); empty → `No errors logged`.
- Tap/SELECT a row → `ACK_ERROR(index)`; LEFT/RIGHT page (wrapping); hint `Next →` pages or
  returns to MAIN when empty; BACK → MAIN.

## Code map
Refresh `ui_refresh_status_diag()`; actions `ui_diag_activate()` / `ui_diag_ack()` /
`ui_diag_page_step()`; view state `s_diag_view/s_diag_page`; self-test entry
`R_APP_SelfTest_Run()` via `CMD_SYSTEM_CHECK`.

## Verification
Code complete. Pending: long error text fitting the rows on the fitted panel.
