# Module 10 - UI: LVGL 8.3 + EEZ Studio screens + hardware port

> Operator/user reference for the whole UI (screens, navigation, input modes, theme, calibration):
> see `docs/ui/README.md`. This module doc covers the LVGL port and EEZ integration details.

| Field | Value |
|---|---|
| Module ID | `MOD-UI` |
| Source | `src/ui/core/inc/**`, `src/ui/core/src/**` (EEZ export + `lvgl_port.*`); library: `src/third_party/lvgl/` |
| Hardware | 2.8" ILI9341 320x240 (via MOD-DISP, board default; 3.5" ILI9488/ST7796 auto-detected) + XPT2046 touch (via MOD-DISP) |
| Traceability | UI-001…005; PLC binding TASK-P1/P2 (planned); TEST-HW-001/002/003 |

## 1. Purpose

Renders the EEZ Studio-designed operator interface (15 screens) with LVGL 8.3.11 on the ILI9341,
using the project's existing display/touch drivers. This module is the **presentation layer only**:
it knows nothing about PLC logic — data binding and commands arrive later through `plc_ui_adapter` `[TASK-P1/P2]`.

## 2. Source layout

| Path | Content |
|---|---|
| `src/ui/core/inc/` | EEZ headers: `screens.h` (425 widget objects, `ScreensEnum`), `ui.h`, `images.h`, `fonts.h`, `styles.h`, `vars.h`, `structs.h`, `actions.h` + project glue header `lvgl_port.h` |
| `src/ui/core/src/` | EEZ sources: `screens.c` (6307 lines, all widget creation), `ui.c` (`ui_init/tick`, `loadScreen`), `images.c`, `styles.c` + glue source `lvgl_port.c` |
| `src/third_party/lvgl/` | LVGL 8.3.11 (`lvgl.h`, `src/**` — 192 C files) + project `lv_conf.h` |
| `src/ui/screens/**` | Legacy custom bitmap screens (pre-LVGL UI) — **not** used by the LVGL path, kept in tree |

Facts about the EEZ export: **15 screens** (MAIN_MENU, HOME, PROGRAMS, PROGRAM_DETAIL, PROGRAM_ACTIONS,
AI_MODULES, AI_DETAIL, AI_ACTIONS, RELAY_CONTROL, RELAY_SCHEDULE, STATUS_SYSTEM, STATUS_NETWORK,
STATUS_DIAG, SETTINGS, QR_SCREEN), **0 image assets** (`images[1] = {0}` — everything is drawn from widgets:
133 containers + 284 labels + 8 switches), no flow variables or actions are bound yet.

## 3. LVGL configuration (`src/third_party/lvgl/lv_conf.h`)

Derived from the LVGL 8.3.11 template (note: the template's `#if 0` guard must be flipped to `#if 1`
or **all** settings are silently ignored — this bit us once during integration):

| Setting | Value | Reason |
|---|---|---|
| `LV_COLOR_DEPTH` | 16 | Panel is RGB565 |
| `LV_COLOR_16_SWAP` | 1 | Framebuffer bytes become big-endian RGB565, streamed unchanged to the panel |
| `LV_MEM_CUSTOM` / `LV_MEM_SIZE` | 0 / **192 KB** | 425 widgets + styles need far more than the 48 KB template default |
| `LV_TICK_CUSTOM` | 0 | Integrator calls `lv_tick_inc(elapsed_ms)` from the 5 ms loop |
| `LV_DPI_DEF` | 130 | EEZ designs at LVGL default DPI |
| `LV_FONT_MONTSERRAT_8…48` | all enabled | EEZ uses sizes 10 (206×), 12 (74×), 14 (7×) heavily, plus single uses of every even size 8–48; trim later (TASK-P7-004) |
| `LV_FONT_DEFAULT` | `&lv_font_montserrat_14` | Template default |
| `LV_USE_SWITCH`, `LV_USE_THEME_DEFAULT` | 1 | Widgets/theme the EEZ code needs |

## 4. Hardware port (`lvgl_port.c`)

```c
void lvgl_port_init(void);                 // lv_init + display/indev drivers + ui_init()
void lvgl_port_handler(uint32_t elapsed_ms); // lv_tick_inc + lv_task_handler
```

- **Display:** one partial draw buffer (320×20 `lv_color_t`, static). On the default 2.8" 320×240 ILI9341, a
  native 320×240 zero-copy flush path streams the big-endian RGB565 buffer directly; on the auto-detected
  480×320 3.5" panel the flush callback scales each area (x 1.5, y 4/3), calls
  `R_DISPLAY_SVC_BlitRgb565(x, y, w, h, pixels)`, opens the GRAM window and streams the bytes, then
  `lv_disp_flush_ready` — even on error, so LVGL never stalls.
- **Input:** pointer device. The read callback calls `R_DISPLAY_SVC_TouchProcess(elapsed, &state)` (service-level
  debounce + calibrated coordinates) and maps the physical panel point back to 320×240. LVGL never calls the
  ILI9341/XPT2046 drivers directly.
- **Ordering:** the display driver is registered **before** `ui_init()`, because EEZ `create_screens()`
  calls `lv_disp_get_default()` to install the default theme. `ui_init()` then creates all 15 screens
  and loads `SCREEN_ID_MAIN_MENU`.
- **Boot labelling:** `lvgl_port_init()` + one `lvgl_port_handler(5)` run immediately after display init
  in `hal_entry`, before the slow Husky/WiFi inits (UI-004), so the home screen appears within ~1–2 s of reset.

## 5. Boot screen selection

| Desired first screen | Code change |
|---|---|
| Home Overview (`SCREEN_ID_HOME`) - **default now** | none - `ui_init()` in `ui.c` loads `SCREEN_ID_HOME` |
| Main Menu (`SCREEN_ID_MAIN_MENU`) | change `ui_init()` back to `loadScreen(SCREEN_ID_MAIN_MENU)` |

The EEZ screens are still designed at 320x240; `lvgl_port_flush()` scales each flush area to the physical
480x320 ILI9488 panel (x 1.5, y 4/3) and maps touch coordinates back from 480x320 to the 320x240 UI space.

## 6. Build integration

- `Debug/lvgl_eez.mk` lists all 192 LVGL sources + the 5 UI sources explicitly and pattern-rules them into
  `Debug/src/third_party/**` and `Debug/src/ui/core/src/` object trees.
- `Debug/makefile` includes it with `-include lvgl_eez.mk` (after `objects.mk`). **If e² studio regenerates
  the makefile, re-add that line** and make sure the object mirror directories exist.
- Flags: project CPU/FPU flags, `-DLV_CONF_INCLUDE_SIMPLE=1`, include paths for `src/third_party`,
  `src/third_party/lvgl`, `src/ui/core/inc`, FSP/BSP headers, and `-I"."` (Debug dir, for `bsp_linker_info.h`).
- `compile_commands.json` carries entries for the new files so VS Code IntelliSense resolves LVGL/EEZ symbols.
- Size after integration: text 307676 B / data 4998 B / bss 227934 B — flash/RAM headroom is ample (2 MB / 512 KB).

## 7. Fonts and icon glyphs

- Labels use Montserrat 10/12/14 almost everywhere; enabling every size 8–48 is the safe first integration
  (several sizes are referenced once). Revisit when editing the design in EEZ Studio (TASK-P7-004).
- Icon labels are FontAwesome private-use codepoints (e.g. `\uf015` home, `\uf1eb` WiFi, `\uf06e` eye).
  LVGL's built-in symbol glyphs use the same codepoints, so they are expected to render with Montserrat —
  confirm visually on the bench (TEST-HW-001) and fall back to a subset icon font only if boxes appear.

## 8. Touch behaviour and integration rules

- When LVGL is active it **owns** the touch input: `lvgl_port_touch_read()` is the only caller of
  `R_DISPLAY_SVC_TouchProcess()`; the integrator does not poll touch separately.
- Calibration constants live in `r_touch.h` and assume the default horizontal rotation. The adapter/runtime never
  call `R_TOUCH_*` directly: calibration save/load/apply/clear and raw/pixel diagnostics go through
  `R_DISPLAY_SVC_Touch*` wrappers in `r_display_service.c`. `R_APP_Runtime_Init()` calls
  `R_DISPLAY_SVC_TouchCalibrationLoad()` after display init and before `lvgl_port_init()`. Changing rotation
  requires recalibration (OPEN-009).
- **Runtime calibration UI:** Settings > Display / Touch opens an in-place sub-view on the SETTINGS screen
  (`UI_SET_DISPLAY`, rows: Calibrate Touch / Reset Calibration / Touch Raw / Touch Pixel / Calibration). Calibrate
  loads an LVGL-only overlay screen (`TOUCH CALIBRATION`) with 4 corner targets `(16,16),(303,16),(16,223),(303,223)`;
  a 10 ms timer averages up to 12 raw bursts per target, solves the affine map, saves to Data Flash via the display
  service, then switches to a test mode drawing a green dot at calibrated coordinates and showing raw/px values.
  `Done`/`Cancel` button, physical BACK and FRONT exit the overlay; FRONT jumps to Main Menu. No `screens.c` edits.
- **Footer hit zones:** EEZ footer labels are only 14 px high inside the 26 px bar, so the adapter adds transparent
  full-height hit zones inside each EEZ/dynamic footer without editing generated `screens.c`: left zone
  `x=0,w=128` -> `ui_on_soft`, right zone `x=128,w=192` -> `ui_on_hint`. The left zone is omitted when a screen has no
  soft label (Main Menu right zone only). This covers the full hint label (`x=150..312`) and soft label (`x=8..118`)
  so `Select a function >` and equivalent bottom-right footer hints accept taps anywhere in the footer region.
- EEZ screens register no events in `screens.c`; the adapter registers its own callbacks on `objects.*` and dynamic
  screens (Relay Details 16, AI/PLC Rules list + 21-field editor 17, Program/Storage 18) are built directly with LVGL
  in `r_ui_adapter.c`.

## 9. Known limitations

- Static EEZ sample text is overridden at runtime by the adapter for all wired screens (dynamic screens 16–18 are
  fully adapter-built).
- All 15 screens are created upfront by `create_screens()` (memory cost accepted; RAM budget verified).
- Toasts/hints use a 2 s overlay timer in the adapter; hardware button focus is tracked separately (`s_hw_focus`).
- Bench verification pending: TEST-HW-001 (first frame), TEST-HW-002 (colour order), TEST-HW-003 (touch accuracy,
  calibration save/reboot load, footer hit zones).

## 10. Hardware-key cursor navigation (final D1/D2 UI, 2026-12-24)

The 7 physical keys (S1 Up, S2 Down, S3 Left, S4 Right, S5 OK/Select, S6 Back, S7 Front) drive the whole UI
without touch: `R_UI_Adapter_ProcessInput()` maps actions to `ui_do_move/ui_do_select/ui_do_back` and suppresses
arrows/Select while the touch-calibration overlay is active (Back/Front still exit it). Coverage:

- Cursor on every interactive surface: Main Menu grid (2x3), Home shortcut rows (5, `>` marker, Select=Open),
  Programs list (absolute cursor over all programs, 4-row window follows, Left/Right page by 4), Program/AI
  action lists, Relay Control grid (2 cols x 4 rows), Relay Schedule (5 rows incl. day/field cursors), Status
  Diag main + history paging, Settings list/datetime/display sub-views, and the dynamic Relay Details /
  AI Rules (list + field editor) / Program-Storage screens.
- Pure display pages (Program/AI Detail, Status System/Network, QR, Device Info) intentionally have no cursor:
  Select advances, Back returns, Front jumps to Main Menu from anywhere.
- Touch remains fully functional in parallel (taps clear `s_hw_focus`); touch calibration verification on
  hardware is deferred — the button path alone reaches every D1/D2 function.
- Build-time selection: `APP_INPUT_MODE_SELECT` in `r_app_config.h` = `APP_INPUT_MODE_BOTH` (default) /
  `APP_INPUT_MODE_BUTTONS` / `APP_INPUT_MODE_TOUCH`, derived `APP_INPUT_BTN_ENABLED` / `APP_INPUT_TOUCH_ENABLED`
  gate the button service init (`r_app_runtime.c`), `R_UI_Adapter_ProcessInput()` + calibration start
  (`r_ui_adapter.c`), and the LVGL touch read callback (`lvgl_port.c`, panel never polled in buttons-only).
  All three modes build warning-free (APP text: BOTH 422716, BUTTONS 418796, TOUCH 419496); default restored
  to BOTH + `APP_DEMO_LCDTEST`.

## 11. Siemens-style light theme (2026-12-24)

Per user direction the dark-navy/Tailwind theme was replaced by a restrained white/blue palette (Siemens-like):
white cards (`0xFFFFFF`), light blue-gray screen (`0xE7EEF1`) and footer (`0xDCE7EC`), petrol-blue primary
(`0x007A87` hint/focus, `0x00505E` titles/footer text), dark slate primary text (`0x16303A`), and exactly one
muted semantic color per meaning (green `0x1E7A46` OK, red `0xB3261E` fault, amber `0x9A6B00` pending).
Implementation stays in the adapter (generated `screens.c` untouched): the `UI_COLOR_*` palette was revalued,
hardcoded dark literals in the dynamic screens (Relay Details/AI Rules/Storage/calibration) were replaced by
palette tokens, and `ui_apply_siemens_theme()` walks each EEZ screen once at Init — baked dark backgrounds
become white, baked light label colors become dark slate (runtime-refreshed values keep semantic colors),
switches get a light track with petrol checked state — then roots/footers/titles get their explicit tints.
Icon bitmaps keep their own (small) colors. Visual confirmation is part of TEST-HW-002 on hardware.

## 12. Design idea (for reviewers)

Generated-vs-owned split: EEZ produces the 15 static screens (`screens.c` — never hand-edit, any
change is lost on re-export); everything interactive is owned by `r_ui_adapter.c`, which binds
callbacks onto the generated `objects.*` once at init and builds the 3 dynamic screens (Relay
Details, AI Rules, Program/Storage) plus the calibration overlay directly with LVGL calls. The
refresh model is *pull, on-change*: every 200 ms the adapter re-reads the snapshot and rewrites only
changed text/colors (active screen only, status bars excepted), which keeps LVGL invalidations tiny.
Input is unified: touch taps and hardware keys funnel into the same `ui_do_move/select/back/hint`
actions, with `s_hw_focus` recording "the last input was a key" purely to decide whether the cursor
highlight is drawn. Calibration is runtime-only state (4 raw corner samples → affine solve → persisted
record) applied inside the display service — the port/adapter never see raw touch counts.
