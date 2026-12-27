# UI 04 — Program Detail

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_PROGRAM_DETAIL` (4), EEZ, objects `program_detail_*` |
| Refresh | `ui_refresh_program_detail()` |
| Entry | Programs list (row tap / SELECT) |

## Purpose
Read-only facts about the snapshot-selected program (`prog_selected`): schedule, AI dependency,
rules/relays, last run — and *why* it stopped, when it did.

## Data shown
- Title = uppercase program name; badge = state (state color).
- `v0` Schedule text; `v1` AI: `Not used`/`Connected`/`Connecting...`/`Offline`/`Not configured` (colored);
  `v2` `<rule_count> rules • R1, R2...` or `No relays`.
- `k3/v3`: STOPPED with a reason → `Stop Reason` + reason (amber); otherwise `Last Run` +
  `Today HH:MM`/`Never`.

## Actions
- **Touch/keys**: hint `Actions →` or SELECT → Program Actions; soft/BACK → Programs.
- No cursor (display page): arrows intentionally do nothing.

## Code map
Refresh `ui_refresh_program_detail()`; navigation in `ui_do_select/hint/back` PROGRAM_DETAIL cases.

## Verification
Code complete. Long program names/reasons are clipped by the EEZ labels — check on HW if needed.
