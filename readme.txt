Smart AI Relay v2 - RA6M5 firmware
==================================

Smart AI Relay is an industrial smart-relay / PLC controller built on the Renesas
RA6M5 (R7FA6M5BH). It provides 8 relay outputs, 12 opto-isolated digital inputs,
an AI camera input (HuskyLens), a weekly-schedule + program/rule engine, DS1307
real-time clock, RS485 and USB CDC communication (including a GENIE PC-LINK
compatible protocol), CJM410 Wi-Fi, and a 320x240 LVGL touch/display UI driven by
EEZ Studio screens plus hardware-key cursor navigation.

Repository layout
-----------------
  smart_ai_relay_rvc_freertos/   Renesas e2studio (FSP 6.5.0) project: drivers, services, applications, UI
  docs/       Design, checklist, traceability and module documentation (start here:
              docs/FIRMWARE_UI_CHECKLIST.md for the done/pending status)
  readme.txt  This file

Build
-----
Requirements: e2studio with FSP 6.5.0, or the command line with
arm-none-eabi-gcc (GCC 10.2) and GNU make on PATH.

  cd e2studio\Debug
  make -j8 all

Two build configurations are gated in CI-style checks (both must pass with
0 warnings):
  * APP_DEMO_APP     - full Smart AI Relay application (LVGL UI + runtime + services, default selector)
  * APP_DEMO_LCDTEST - ILI9341 pin-mapping diagnostic

Select the demo in e2studio\src\applications\inc\r_app_config.h:

  #define APP_DEMO_SELECT      APP_DEMO_APP   /* or APP_DEMO_LCDTEST and the per-driver demos */

UI input mode (product app): APP_INPUT_MODE_SELECT in the same header selects
APP_INPUT_MODE_BOTH (default) / APP_INPUT_MODE_BUTTONS / APP_INPUT_MODE_TOUCH.

Status
------
Batch 1 + 2 firmware/UI code is complete (runtime, engine, storage v3 in internal
Data Flash, GENIE PC-LINK dispatcher over RS485/USB, SPI0 DTC TX, dual watchdog,
15 EEZ screens + 3 dynamic screens, Siemens-style light theme). Hardware
verification (board rework + test matrix) and Batches 3-6 (Wi-Fi/Web, OTA, Web
IDE, hybrid C/ASM, production) are pending - see docs/FIRMWARE_UI_CHECKLIST.md
and docs/IMPLEMENTATION_CHECKLIST.md.

Branch: feature/smart_relay_develop_ui
