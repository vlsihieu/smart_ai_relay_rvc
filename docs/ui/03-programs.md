# UI 03 — Programs (list)

| Field | Value |
|---|---|
| Screen ID | `SCREEN_ID_PROGRAMS` (3), EEZ, objects `programs_item0..3` |
| Refresh | `ui_refresh_programs()` |
| Entry | Main Menu tile 1; Home shortcut v0 |

## Purpose
List all programs (up to 20 slots) with live state; picking one selects it in the snapshot and
opens Program Detail.

## Data shown
- 4 visible rows (name + state text, colored): the window follows the cursor —
  `ui_prog_window()` derives the page from the absolute cursor `s_sel`.
- Badge `running/total` (+ amber `*` while `dirty_program`).
- Empty (`prog_count==0`): single row `No program configured`, others hidden.

## Actions
- **Touch**: tap a row → `ui_on_programs_row` maps window+row to the absolute index →
  `ui_programs_open(idx)` (`R_APP_Runtime_SelectProgram` + goto detail).
- **Keys**: UP/DOWN cycle the absolute cursor over *all* programs (wrap); LEFT/RIGHT page ±4 rows;
  SELECT = open; BACK → Main Menu.

## Code map
Refresh `ui_refresh_programs()` (clamps `s_sel` to `prog_count`, windows by 4);
`ui_prog_window(total)` shared by refresh + touch handler; open `ui_programs_open()`.

## Verification
Code complete (paging is the saved-20-programs case: loaded configs with >4 programs are fully
reachable). Pending: tap accuracy on commissioning configs.
