# Internationalization — English / 繁體中文（台灣）

Status: implemented and building clean (`APP_DEMO_APP` + `APP_DEMO_LCDTEST`, 0 warnings).
**Not yet verified on hardware** — layout/overflow still needs an on-device pass (see TODO).

## How it works

- **Settings → Language** toggles EN ⇄ 繁體中文（台灣）. The adapter applies the change immediately,
  posts `R_APP_CMD_SET_LANGUAGE`, and the runtime stores it in `snapshot.language` with the settings
  dirty flag set. **Save Settings** persists it in the Settings record (the byte lives in the former
  padding after `relay_safe_mask`, so the blob size is unchanged and older records load as English).
- Translation is an exact-match dictionary (`src/applications/src/r_ui_i18n.inc`, 355 entries)
  applied centrally in `ui_set_text()`. Every label the adapter sets — including runtime
  toast/event/error/status strings displayed through it — goes through the dictionary.
- Font: Montserrat has no CJK glyphs, so labels whose text contains CJK codepoints switch to a
  same-size Traditional Chinese subset font (`lv_font_tc_10/12/14`, generated from Microsoft JhengHei).
  Latin-only labels keep/return to Montserrat; unmapped (icon) fonts are left alone.

## Regenerating fonts / extending the dictionary

- Fonts were generated with `lv_font_conv` (bpp 4, no compression) from a single-font TTF
  extracted from `C:\Windows\Fonts\msjh.ttc`, range `32-126` plus every non-ASCII character used
  by the dictionary values. If a new translation introduces a character, regenerate the three
  fonts or the glyph will be missing.
- The dictionary `.inc` is a generated artifact committed as-is; edit it directly to add strings
  (exact final English text as the key).

## NOTE — not yet done (TODO)

1. **Dynamic composed strings stay English.** Texts built with `snprintf()` around values
   (e.g. `%u rules • ...`, `Rule %u: R%u ...`, `%u/8 ON`, relay toasts like `R1 <name>: ON/OFF`,
   system-check counts) do not match dictionary keys and are not translated in TW mode.
   A pattern-based pass would be needed for full coverage.
2. **On-device layout check pending.** Some translations are longer than the English originals and
   may overflow narrow columns (e.g. the 96 px Settings value column). Needs a visual pass on the
   real panel; shorten translations where clipped.
3. **EEZ-generated static labels** in `screens.c` that the adapter never overwrites may remain
   English. (Adapter-driven labels — the vast majority — are covered.)
4. **Chevron glyphs dropped in TW mode** for footer/hint strings (e.g. `‹ Menu` → `功能表`):
   the FontAwesome chevrons (U+F053/F054) are not in the TC subset font.
5. **User-data names are never translated** by design: relay names, program names and the device
   name are data entered by the user, not UI chrome.

## Files touched

`r_app_model.h` (language defines + snapshot field), `r_app_storage.h/.c` (padding byte +
clamped load), `r_app_runtime.h/.c` (`R_APP_CMD_SET_LANGUAGE` + drain case), `r_ui_adapter.c`
(translate/font-swap in `ui_set_text()`, Settings toggle, snapshot sync incl. after Load Config),
`r_ui_i18n.inc` (dictionary), `src/ui/core/src/lv_font_tc_{10,12,14}.c` (subset fonts).
