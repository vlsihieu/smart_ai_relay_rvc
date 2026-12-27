# UI — Theme & Assets (Siemens light palette, fonts, icons)

## Palette (`UI_COLOR_*` in `r_ui_adapter.c`)
Restrained Siemens-style light theme: white surfaces, petrol-blue primary, one muted semantic color
per meaning. The adapter applies it over the EEZ-baked dark styles at init
(`ui_apply_siemens_theme()`: baked dark backgrounds → white, baked light labels → dark slate;
roots/footers/titles tinted explicitly; switches get a light track + petrol checked state).

| Token | Value | Used for |
|---|---|---|
| `UI_COLOR_SCREEN_BG` | `0xE7EEF1` | Screen roots |
| `UI_COLOR_CARD_BG` / `TILE_BG` | `0xFFFFFF` | Cards, rows, tiles |
| `UI_COLOR_FOOTER_BG` | `0xDCE7EC` | Footer bars |
| `UI_COLOR_CARD_BORDER` | `0xB9CDD6` | Idle borders |
| `UI_COLOR_SEL_BG` | `0xD8E9EE` | Focused/selected row |
| `UI_COLOR_HINT` | `0x007A87` | Petrol blue: hints, focus borders |
| `UI_COLOR_TITLE`/`FOOTER`/`TOAST` | `0x00505E` | Titles, footer text, toasts |
| `UI_COLOR_WHITE` | `0x16303A` | Primary text (historical name — dark on light) |
| `UI_COLOR_SLATE`/`GRAY`/`DIM` | `0x52656F`/`0x8496A0`/`0xB7C5CC` | Secondary / disabled / inactive |
| `UI_COLOR_GREEN`/`RED`/`AMBER` | `0x1E7A46`/`0xB3261E`/`0x9A6B00` | Semantic only: OK-running / fault / pending |
| `UI_COLOR_RELAY_ON_BG` | `0xE2EFE6` | Relay card while ON |

To re-tint the whole UI, change these constants only — every refresh path goes through them
(EEZ-baked colors are normalized by the init walk). Adjust `SCREEN_BG`/`FOOTER_BG`/`CARD_BORDER`
for a darker/lighter impression.

## Typography
EEZ Montserrat subsets (10/12/14 px in the views). All UI strings are ASCII plus a few UTF-8
glyphs (`→`, `•`, `←`) — the bundled fonts have no Vietnamese diacritics; a Vietnamese UI would
need a subset font generated into EEZ.

## Icons
14 pre-rendered RGB565 bitmaps (`r_ui_icons.c/.h`, 16×16 status-bar + 24×24 tiles, chroma key
0x07E0) overlaid by `ui_overlay_icon()`/`ui_apply_icon_overlays()`; the generated text-glyph labels
underneath are hidden. Icons keep their own small internal colors by design.

## Panels
Design space is 320×240; `lvgl_port_flush()` scales each flushed area to the fitted panel
(`R_LCD_PANEL_SELECT`, see `../modules/04-display-ili9341.md` §9–§10). Theme colors are
panel-independent (RGB565 values; RGB666 panels get the same hues via driver expansion).
