# Smart Relay Ladder Editor (web)

A GX-Works2-style ladder editor for the Smart AI Relay board (RA6M5).
It programs the 15 GENIE ladder pages (3 rows x 4 contacts + 4 outputs each) and
downloads them to the board through the GENIE PC-LINK protocol over USB CDC
(WebSerial) or an RS485 USB-serial adapter. A built-in virtual board simulator
lets you try everything without hardware.

## Run

```powershell
cd web
python -m http.server 8000
# then open http://localhost:8000 in Chrome or Edge
```

WebSerial requires a secure context (localhost or HTTPS) and a Chromium browser.
The virtual transport works in any modern browser.

## Workflow

1. Pick **Virtual board** (simulator) or **USB serial (WebSerial)**, then **Connect**.
2. Click a ladder cell, then pick type (I/Q/M/T/C/R/G), number (1..F), NO/NC,
   SHORT or OPEN on the palette. Output cells accept Q/M coils only.
3. **Build** (GX-style Convert): validates the whole project and compiles all
   15 pages into a built image with an FNV-1a checksum. Any edit invalidates the
   build; **Download** rebuilds automatically when stale. **Save built (.bin)**
   exports the 525-byte compiled image.
4. **Download to board**: sends `ST`, then `LW` for all 15 pages from the built
   image (the firmware rejects writes while a program is RUNNING or in secret mode).
5. **Verify vs board**: reads every page back (`LR`) and compares with the built image.
6. **Upload from board**: reads all pages back with `LR` into the editor.
7. **Monitor**: polls contact/coil states (`CR`) and highlights energized elements.

Drag & long-program typing:
- Drag a palette type/number (or SHORT/OPEN) onto any cell to place it; drag a cell onto
  another cell to move the element; drag a rung label (R1-R3) to swap rows; drag page
  buttons to reorder pages (note: M-latch scan order changes).
- Or type a program line in the typing bar (e.g. `I1 I2 i3 =Q1 =M2`, Enter to apply):
  contacts fill pages in order and advance across pages automatically.

Extras beyond the basic editor: per-cell and per-rung comments (local only, double-click a cell),
a device watch table with live values and click-to-write for I/Q/M, cross-reference
(click a watch device to highlight every use), simulator inputs I1?I12, keyboard
palette shortcuts (type letter / number / N for NC / Enter to apply), and ladder zoom.

Projects save/load as JSON (`smart_relay_ladder.json`) and autosave to
browser localStorage.

## Firmware semantics (phase 1)

- Each page result = OR of its 3 rows; each row = AND of its 4 elements.
- Lowercase type = NC (inverse) contact. `-` = short (always ON), blank = open.
- Q outputs drive relays through the normal RULE arbitration; M outputs latch
  auxiliary coils readable by later pages/contacts.
- The GENIE V-digit row-link encoding is currently ignored by the firmware
  interpreter (rows are simply OR-ed) — the editor always writes `V=0`.
- Differential contacts (D/d) are not supported yet.
- Downloaded ladder pages live in RAM (session only) and are lost on reset.
  Flash persistence of ladder pages is planned firmware work.

## Simulator notes

The virtual board implements MR/ST/RU/CL/FC/MW/PA/LR/LW/CR/CW/BR/BW/FR/FW
subset with the same RUN/secret write guards and error codes as the firmware.
FR/FW simulator content lengths are approximate; BW G writes set the analog
value used by PID `GENIE_G` process-variable sources on the real board.
