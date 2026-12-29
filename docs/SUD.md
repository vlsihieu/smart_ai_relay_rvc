# SUD — Software User Description

## User Guide for Smart Relay PLC Software (RA6M5)

| Item | Value |
|---|---|
| Document | SUD (Software User Description) — usage description for operators/technicians |
| Product | Smart Relay PLC Firmware for the RA6M5 board (ILI9341 320×240 touch display) |
| Status | **Phase 0** version (displays the Main Menu screen + background services running) — the full PLC features per `PLC_DESIGN.md` will update this document phase by phase |
| Related documents | `SAD.md` (architecture), `PLC_DESIGN.md` (PLC design by phase), `DRIVER_DESIGN_RA6M5.md` (driver design), `spi_ek_ra6m5_ep/smart_ai_relay_rvc_freertos/VSCODE.md` (build/flash/debug using VS Code) |

> **Feature status marking:** each section below clearly states `[Available]` (already running in the current firmware),
> `[Phase 1–2]` (coming soon: live data + touch control) or `[Phase 3+]` (PLC engine and following features).
> Do not use features not marked "Available" to operate a real device.

---

## 1. Introduction

Smart Relay PLC is a control device based on the Renesas RA6M5 MCU including:

- A 320×240 touch display showing the graphical interface (15 screens).
- 8 relay outputs controlling loads (lights, fans, electrical equipment…).
- 7 physical buttons and — once pins are configured per the schematic — 12 opto-isolated inputs.
- A real-time clock (RTC).
- HuskyLens AI camera (object recognition), RS485, WiFi and USB communication.

The software controls the device according to a **multi-step PLC program**: each step sets the state of the 8 relays
within a period of time and/or according to input conditions, then automatically moves to the next step.

## 2. System requirements

### 2.1 Minimum hardware for basic operation

| Device | Requirement |
|---|---|
| Smart Relay board (RA6M5) | ILI9341 display correctly wired to the SPI0 pin group (P700–P702, CS/DC/RST per schematic) and stable 5V/3V3 power supply |
| Flash/debug cable | SWD-compatible J-Link (or the EK-RA6M5 kit cable) connecting computer ↔ board |
| Electrical loads via relays | Only connect loads after checking the relay signal level per the schematic (active-HIGH via ULN2803) |

### 2.2 Software on the computer (only needed to flash a program)

| Software | Purpose |
|---|---|
| SEGGER J-Link V9.24a (pre-installed on the development machine) | Flash firmware and debug |
| VS Code + C/C++ and Cortex-Debug extensions (pre-integrated, see `VSCODE.md`) | Edit code (Vietnamese/support), build (`Ctrl+Shift+B`), flash (task "Flash RA6M5"), debug (F5) — *not mandatory if only operating an already-flashed device* |
| e² studio | Only needed when changing hardware configuration in the FSP Configurator (changing pins, peripherals…) — see section 7 |

## 3. Flashing a program (firmware) to the device

### Method 1 — From VS Code (recommended on the integrated machine)

1. Open VS Code, open the folder `D:\workspace\spi_ek_ra6m5\spi_ek_ra6m5_ep\e2studio`.
2. Press `Ctrl+Shift+B` to build. The build succeeds when you see the line `text … data … bss …` and there is no `error:` text.
3. Open Terminal → **Run Task… → "Flash RA6M5 (J-Link, .hex)"**. The task flashes the file
   `Debug\spi_ek_ra6m5_ep.hex` to the board then automatically reruns the program.
4. The Main Menu screen appears about 1–2 seconds after reset (see section 4).

### Method 2 — From e² studio

Open the project `spi_ek_ra6m5_ep` in e² studio, connect the J-Link to the board, press Debug/Download as with ordinary RA projects
(device selected `R7FA6M5BH`, SWD interface).

### Method 3 — Direct debugging

In VS Code press **F5** (configuration "Debug RA6M5 (J-Link)"): the system automatically builds, flashes and stops at `main`,
allowing breakpoints to inspect variables/register values.

> **Safety note when flashing:** do not unplug the cable/debug while flashing is in progress. If flashing fails midway, flash again from the start;
> the relay state after reset is always **all off**, so loads do not unexpectedly turn on.

## 4. Startup and first screen `[Available]`

After power-on or after flashing, the device performs the following sequence:

1. Configures all board pins per the declared pin table.
2. The buttons and relays are ready (relays off).
3. Initializes the display, sets landscape orientation 320×240, clears the screen then draws **Main Menu**.
4. Initializes the clock (DS1307), RS485, USB; then the AI camera and WiFi — these two steps may take a few more seconds
   if the module is not plugged in, **but the screen already appeared from step 3**, so the device does not hang on a black screen.

The **Main Menu** screen consists of:

- **Status bar (top):** Home button, function name, number of relays closed (`R x/8`), WiFi icon,
  AI icon with camera status LED, and clock.
- **Middle area:** the function tiles (Home, Program, AI Module, Relay, Status, User…).
- **Bottom bar:** key/action hints for the current screen.

In the Phase 0 version, the digits on the status bar are **sample values from the design**
(for example the clock displays "12:00") — real data from RTC/relays/WiFi/camera will display correctly from Phase 1,
touch screen-switching buttons are available from Phase 2. Background services (USB, RS485, buttons…) already run even though the interface
is not yet connected to data.

## 5. Screen descriptions

| Screen | Meaning | Main data/actions | Status |
|---|---|---|---|
| Main Menu | Home screen: select a function using 6 tiles | Touch a tile to enter the corresponding screen | Display `[Available]` · screen switching `[Phase 2]` |
| Home | System overview | Program name, RUN/STOP status, number of closed relays, time, WiFi, AI | `[Phase 1]` real data |
| Programs | PLC program list | Select the program to run/view | `[Phase 3]` |
| Program Detail | Details of the program steps | Each step: closed relays, time, step transition condition; the running step is marked | `[Phase 3]` |
| Program Actions | Program run control | **Start / Pause / Stop**; displays the current step and remaining time | `[Phase 3]` |
| AI Modules | HuskyLens camera status | Camera present/absent, currently selected algorithm | `[Phase 1]` status · `[Phase 5]` algorithm selection |
| AI Detail | Latest recognition result | Number of results, type/id/coordinates of each detected object | `[Phase 5]` |
| AI Actions | Learn and manage AI samples | Learn (learn a new object), Forget, Save photo, Save/Load model | `[Phase 5]` |
| Relay Control | Direct control of the 8 relays | 8 switches to close/open each relay individually; a channel driven by the PLC is clearly indicated | `[Phase 2]` |
| Relay Schedule | Relay timers | List of schedules by hour:minute of the RTC clock | `[Phase 6]` |
| Status System | System information | Firmware version, block statuses | `[Phase 1]` |
| Status Network | Network/WiFi | Connection status, traffic, WiFi transmission errors | `[Phase 1]` view · `[Phase 6]` configuration |
| Status Diag | Diagnostics | RS485/USB communication counters, most recent error, number of PLC errors | `[Phase 1]` basic · `[Phase 7]` error log |
| Settings | Settings | Adjust time, WiFi and device options | `[Phase 6]` |
| QR Screen | Device information | Device name, version, network information in card/QR form | `[Available]` interface display |

## 6. PLC operation (per the target scenario — the phases specify each item)

### 6.1 Running a program `[Phase 3]`

1. From Main Menu touch **Program** → program list.
2. Select a program (for example the sample program "Office Mode") → the detail screen shows the steps.
3. Touch **Start** in Program Actions.
4. The device closes/opens relays per step; the screen shows the current step and remaining time.
5. At the end of the last step, the program automatically stops and all relays return to off.
6. **Pause** freezes progress (keeps the relay state unchanged); **Start** again to continue.
7. **Stop** stops immediately and turns off all relays.

### 6.2 Manual control and manual force `[Phase 2–3]`

- Enter **Relay Control**, toggle the switch of the channel you want to control directly.
- If the PLC program is driving that channel, the manual toggle switches the channel to manual-force mode:
  the PLC will not overwrite this channel until you toggle back to the automatic state.
- The screen clearly distinguishes a channel in automatic mode vs manual force to avoid confusion during operation.

### 6.3 Step transition conditions `[Phase 4–5]`

Each step can move to the next step according to one of the following conditions:

- **Step time expires** (`duration`).
- **Press a physical button** on the device (OK/NEXT button depending on the program).
- **Opto-isolated input** reaches the required level (requires finalizing the 12 IO pins per the schematic — section 9).
- **AI camera sees an object** belonging to a learned code (for example sees a face → closes the bell relay).
- Combination: time expires **or** an input signal is present (whichever condition comes first also transitions).

If the input/camera signal is lost midway, the step still transitions next according to the maximum time with a warning
on the diagnostic screen — the device does not hang indefinitely.

### 6.4 External communication `[Phase 6]`

- **RS485:** an external device (HMI/another PLC/computer) reads/writes relay state and running state
  via Modbus RTU frames (register map in `PLC_DESIGN.md`).
- **WiFi:** the device emits a SoftAP or connects to a station network per the configuration in Settings/Status Network.
- **USB:** the computer USB port acts as a COM port to monitor/send commands from PC software.

## 7. Maintenance and software updates

### 7.1 Firmware update

1. Edit code in the `src/` folder (absolutely do not manually edit tool-generated files — see 7.2).
2. Build using `Ctrl+Shift+B` in VS Code; build errors must all be fixed before flashing.
3. Flash using the task "Flash RA6M5 (J-Link)" or e² studio as in section 3.
4. Check that the Main Menu comes up correctly and the relays are off before connecting loads.

### 7.2 Files not to edit manually (will be overwritten when regenerating from e² studio)

- `Debug/makefile` and the `subdir.mk` files (except one `-include lvgl_eez.mk` line noted in the VS Code document).
- Files in `ra_gen/` and `ra_cfg/fsp_cfg/` — to change pin/peripheral/clock configuration you must do so in the
  **FSP Configurator of e² studio** then check against the checklist in `DRIVER_DESIGN_RA6M5.md` section 5.
- UI code generated by EEZ Studio (`src/ui/core/src/screens.c`…) — to modify the interface, edit in EEZ Studio and export again;
  the data wiring lies in the separate `plc_ui_adapter`, so it is not lost when the UI is re-exported.

### 7.3 Backup

Before each major edit round you should compress the project folder as a milestone (the project currently does not use git).
The most important flash file to keep is `Debug/spi_ek_ra6m5_ep.hex` of the version verified on board.

## 8. Common troubleshooting

| Symptom | Common cause | Remedy |
|---|---|---|
| Dark black screen, Main Menu does not come up | Insufficient power; the module backlight not jumpered to VCC; the panel wired to the SPI1 port (P410–P412) while the firmware uses SPI0 (P700–P702) | Check power and the BL jumper on the module; compare the panel SPI routing against the schematic; flash the latest hex again |
| Screen all white/pale or wrong colors | RGB565 byte order mismatch or the panel uses RGB order instead of BGR | Photograph the screen and send it to a technician — this is a color configuration error, handled at the driver layer (section 8 of the driver document) |
| Image present but touch offset | Touch calibration constants are only correct for one mounting orientation | Recalibrate per the procedure in `DRIVER_DESIGN_RA6M5.md` section 8.1; note not to use buttons in the offset region until calibration is complete |
| Screen correct but clock/status text not yet changing with real data | Currently at Phase 0 (binding not yet connected) | This is the current design state — track Phase 1 progress in `PLC_DESIGN.md`; background services still run |
| Startup shows the screen coming up slowly, taking a few seconds | Camera/WiFi initialization waits for an unplugged module | Normal: Main Menu is already displayed before those steps; if waiting too long and there is still no menu, check that the flashed hex file is the latest version |
| Relay does not close on command | Wrong trigger level (depends on ULN2803/schematic), or the channel is being manually forced/the PLC is stopped | Check the status in Relay Control; confirm the active level per the schematic before connecting real loads |
| Button intermittently works | Missing pull-up for the button | Internal pull-up is already enabled in the current configuration; if still faulty, check the external pull-up resistor on the schematic |
| Device not seen when USB is plugged into the computer | Using the physical USB FS port while the firmware by default opens the HS port; or no COM port driver | Plug into the correct USB HS port of the board; check Device Manager (PID 0x5311); if the board only has an FS port, a build version flipping the USB port macro is needed (noted in `VSCODE.md`) |
| Build error after editing configuration in e² studio | Generated files overwritten, losing manual edits (callback names, SCI6 pin mux, LVGL include line…) | Run Clean in VS Code then check against the checklist in `DRIVER_DESIGN_RA6M5.md` section 5 before rebuilding |

## 9. Current limitations to know before real deployment

1. **12-channel opto-isolated inputs not yet working:** the driver software exists but the 12 pins are not yet configured
   per the schematic — do not connect PLC signals to these pins until the pin table is finalized at Phase 4.
2. **The PLC program cannot yet run in the Phase 0 version:** the interface only displays; program Start/Stop
   belongs to Phase 3, AI conditions belong to Phase 5.
3. **No hardware watchdog yet:** if the software hangs, the device does not auto-reset (Phase 7 will add it) —
   while waiting, cutting power is the most reliable emergency stop method.
4. **USB VID is still another vendor's shared VID (0x045B):** for internal/testing use only, must be replaced with its own VID before selling/commercial deployment.
5. **Not yet verified on a real board in the development environment:** the operation items above need acceptance testing
   using the checklist in `DRIVER_DESIGN_RA6M5.md` section 8 before connecting real loads.

## 10. Terminology and places to look up more

| Term | Short meaning |
|---|---|
| PLC | Programmable Logic Controller — a controller programmable by a step program |
| Scan cycle | PLC scan cycle: read inputs → compute step logic → write outputs, repeat continuously |
| Safe state | Default safe state of outputs (relays off) when stopping/error/power loss |
| Force (manual force) | Mode controlling relays manually, the PLC does not overwrite that channel |
| Hold/dwell | Minimum wait time between two relay close/open operations to protect contacts |

Look up details: system architecture in `SAD.md`, driver design in `DRIVER_DESIGN_RA6M5.md`,
the PLC roadmap by phase in `PLC_DESIGN.md`, how to build/flash/debug using VS Code in `VSCODE.md` in the project folder.
The ID catalog to look up errors/items (`BUG-…`, `OPEN-…`, `TEST-HW-…`) and report fixes by ID is in `TRACEABILITY.md`.
