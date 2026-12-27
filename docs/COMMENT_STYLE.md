# Comment style — Smart AI Relay firmware

Applies to **hand-written** sources: `src/applications/**`, `src/drivers/**`, `src/services/**`,
`src/platform/**`, `src/ui/core/src/lvgl_port.c`, `src/hal_entry.c`, `src/common_utils.h`.
Generated files are exempt and must not be hand-edited for style (regeneration would lose it):
EEZ output under `src/ui/**` (`screens.c`, `styles.c`, `images.c`, `ui.c`, generated headers),
`ra_gen/**`, `ra_cfg/**`, vendor trees `ra/**` and `src/third_party/**`, the generated font files
`lv_font_tc_*.c` (keep the post-generation diagnostic-pragma patch around the LVGL include), and
the generated dictionary table `r_ui_i18n.inc` (header comment only).

## Rules

1. **File header:** `/******...` banner, then `@file` with the exact file name, then `@brief`
   (one or two lines), then optional `@details`. Keep the Renesas copyright block where present.
2. **Public functions:** Doxygen block directly above the definition with `@brief` (mandatory),
   plus `@param`/`@retval` where they add information. One-line `/* @brief ... */` blocks in the
   same banner style are acceptable for simple getters/setters.
3. **Static helpers:** a short `/* ... */` comment or an `@brief` block.
4. **Markers:** `/* NOTE: ... */` for demo-only code and not-yet-done items; no TODO/FIXME
   free-floating markers (track planned work in `docs/` instead).
5. **Language:** code comments in English. User-facing strings are data, not comments.
6. **Line length:** keep comment lines within the banner width used by the surrounding file
   (~120 columns); wrap long descriptions.

## Known inconsistency (not yet fixed)

Two divergent copies of `common_utils.h` exist: `src/common_utils.h` (legacy Renesas EP template)
and `src/platform/inc/common_utils.h` (Smart Relay version). Quoted-include resolution picks the
`src/` copy for most translation units today, so the `platform/inc` copy is largely shadowed.
Consolidate them before relying on macros that differ between the copies
(`APP_PRINT`/`APP_ERR_PRINT`/`APP_ERR_TRAP` variants).

## Verification

Re-audit with a script: every in-scope file has `@file` matching its name and a header `@brief`;
every public (non-static) function definition in `.c` files has `@brief` in the preceding comment
block. Both checks pass (0 gaps) as of the standardization commit.
