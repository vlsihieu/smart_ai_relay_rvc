# Smart AI Relay UI — Documentation Index

One document per UI screen/topic. Start here for the overview, then open the screen you need.
Status: Batch 1+2 code complete (builds 0-warning); hardware verification pending per screen
(see each doc's *Verification* section and `../FIRMWARE_UI_CHECKLIST.md`).

## Overview
| Doc | Covers |
|---|---|
| [Input & navigation](20-input-and-navigation.md) | Touch, hardware-key cursor, footer zones, `APP_INPUT_MODE_SELECT` (BOTH/BUTTONS/TOUCH), toast/hints/dirty markers |
| [Theme & assets](21-theme-and-assets.md) | Siemens light palette, EEZ theme walk, fonts, RGB565 icon overlays, status colors |
| [Internationalization](22-internationalization.md) | EN / 繁體中文（台灣）switching in Settings, dictionary + TC subset fonts, persistence, remaining gaps |
| [UI gaps checklist](23-ui-gaps-checklist.md) | Open items: Wi-Fi/Web integration, AI Learn, i18n leftovers, on-device verification per screen |
| [QR & web app note](24-qr-and-web-app.md) | QR screen behavior (Wi-Fi credentials → device URL), firmware-served HTTP page, limits, board test steps |

## Screens (in navigation order)
| # | Screen | Doc | Type |
|---|---|---|---|
| 1 | Main Menu | [01-main-menu.md](01-main-menu.md) | EEZ |
| 2 | Home | [02-home.md](02-home.md) | EEZ |
| 3 | Programs | [03-programs.md](03-programs.md) | EEZ |
| 4 | Program Detail | [04-program-detail.md](04-program-detail.md) | EEZ |
| 5 | Program Actions | [05-program-actions.md](05-program-actions.md) | EEZ |
| 6 | AI Modules | [06-ai-modules.md](06-ai-modules.md) | EEZ |
| 7 | AI Detail | [07-ai-detail.md](07-ai-detail.md) | EEZ |
| 8 | AI Actions | [08-ai-actions.md](08-ai-actions.md) | EEZ |
| 9 | Relay Control | [09-relay-control.md](09-relay-control.md) | EEZ |
| 10 | Relay Schedule | [10-relay-schedule.md](10-relay-schedule.md) | EEZ |
| 11 | Relay Details | [11-relay-details.md](11-relay-details.md) | Dynamic (adapter) |
| 12 | Status System | [14-status-system.md](14-status-system.md) | EEZ |
| 13 | Status Network | [15-status-network.md](15-status-network.md) | EEZ |
| 14 | Status Diagnostics | [16-status-diagnostics.md](16-status-diagnostics.md) | EEZ |
| 15 | Settings (+ Date&Time / Device Info / Display-Touch) | [17-settings.md](17-settings.md) | EEZ + adapter sub-views |
| 16 | QR Screen | [18-qr-screen.md](18-qr-screen.md) | EEZ |
| 17 | AI Rules (list + editor) | [12-ai-rules.md](12-ai-rules.md) | Dynamic (adapter) |
| 18 | Program/Storage | [13-program-storage.md](13-program-storage.md) | Dynamic (adapter) |
| — | Touch Calibration overlay | [19-touch-calibration.md](19-touch-calibration.md) | Overlay (adapter) |

## Architecture in 30 seconds
15 screens are EEZ-generated (`src/ui/core/src/screens.c` — **never hand-edit**); the adapter
(`src/applications/src/r_ui_adapter.c`) binds every callback, refreshes widgets from the runtime
snapshot (active screen only, on-change only, every 200 ms), builds the 3 dynamic screens, and
translates touch taps **and** hardware keys into the same navigation/actions. Writes always go back
as `R_APP_Runtime_PostCommand(...)` — the UI never touches drivers. The LVGL port
(`src/ui/core/src/lvgl_port.c`) only moves pixels/points between LVGL and `R_DISPLAY_SVC`.
Full architecture: `../DESIGN_OVERVIEW.md` §9 · port/module detail: `../modules/10-ui-lvgl-eez.md` ·
historical plan/scenario: `../design/SMART_AI_RELAY_UI_PLAN.md`, `../design/SMART_AI_RELAY_UI_SCENARIO.md`.
