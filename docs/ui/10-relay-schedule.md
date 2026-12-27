# UI 10 — Relay Schedule (weekly schedule editor)

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_RELAY_SCHEDULE` (10), EEZ, objects `relay_schedule_*` |
| Refresh | `ui_refresh_relay_schedule()` |
| Entry | Relay Control hint (`Schedule →`), carrying the selected relay |

## Purpose
Edit one relay's weekly schedule: which relay, which slot (1–3), which days, ON/OFF times, enable.

## Layout (5 rows in the card)
0. `R<relay>-<name>` — relay picker (wraps 1..8).
1. `#<slot>` — slot picker (1..3).
2. Days `M T W T F S S` — enabled letter / disabled `-`; key focus shows `[M]` around the day.
3. `ON hh:mm → OFF hh:mm` — key focus brackets the field (`[08]:00 → 18:[00]`).
4. `ENABLED` (green) / `DISABLED` (gray).

Badge = the selected relay's next action (`Mon ON 08:00`, or amber `RTC not set`/`No schedule`).

## Actions
- **Touch**: y-mapped rows; row 0/1 cycle relay/slot; row 2 tap a day character (label split in 7)
  toggles its bit; row 3 tap one of 4 horizontal parts increments that field (hour +1 mod 24,
  minute +5 mod 60); row 4 toggles enable.
- **Keys**: UP/DOWN change row; LEFT/RIGHT act per row (cycle relay/slot/day/field, toggle enable);
  SELECT performs the row action; hint = next slot; BACK → Relay Control.
- Every edit posts `SCHEDULE_SET` (`R_APP_SCHED_PACK`) and sets `dirty_program`.

## Code map
Refresh `ui_refresh_relay_schedule()`; editors `ui_sched_*` (step/toggle/select);
posts `ui_sched_post()`.

## Verification
Code complete. Pending: touch segmentation accuracy of the day/time labels on HW.
