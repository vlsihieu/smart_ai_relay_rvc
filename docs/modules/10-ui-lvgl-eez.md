# Module 10 — UI: LVGL 8.3 + EEZ Studio screens + hardware port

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

- **Display:** one partial draw buffer (320×20 `lv_color_t`, static). The flush callback opens a GRAM window
  with `R_ILI9341_SetAddressKeepCs(x1,y1,x2,y2)` and streams `width×height×2` bytes via `WriteRawStream`,
  then `lv_disp_flush_ready` — even on error, so LVGL never stalls.
- **Input:** pointer device. The read callback polls `R_TOUCH_IsPressed()`; only when pressed does it call
  `R_TOUCH_ReadCoordinates()` (the expensive 7-sample bit-bang) and clamp the point to 319×239.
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

- When LVGL is active it **owns** the touch input; the integrator does not call `R_DISPLAY_SVC_TouchProcess`.
- Calibration constants live in the touch driver (`r_touch.h`) and assume the default horizontal rotation —
  the same rotation the display service configures at init. Changing rotation requires recalibration (OPEN-009).
- EEZ screens currently register **no events/actions**: touching widgets produces LVGL press feedback only.
  Navigation and control wiring is TASK-P1/P2 (adapter registers its own callbacks on `objects.*`).

## 9. Known limitations

- Static content: every label shows EEZ sample text until TASK-P1 binding lands.
- All 15 screens are created upfront by `create_screens()` (memory cost accepted; RAM budget verified).
- `ui_tick()`/`tick_screen*` are empty in this export — the future adapter drives updates itself (200 ms cadence).
- Bench verification pending: TEST-HW-001 (first frame), TEST-HW-002 (colour order), TEST-HW-003 (touch accuracy).
