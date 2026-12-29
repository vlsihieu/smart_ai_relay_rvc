# GENIE PLC Design Reference Notes (from Google Drive)

- Date reviewed: 2026-12-22
- Source folder: `https://drive.google.com/drive/folders/1WJhEIyFRUbZrJiSqEa-XOOPMUlcSf9cK` (GENIE_MAP)
- Files reviewed (text extracted from Word 97 documents):
  - `GENIE_MAP.doc`
  - `GENIE_COMM.doc`
  - `GENIE_FUN_X9.doc`
  - `GENIE_KEY_x8.doc`
  - `IM3102V15.doc`
  - `GENIE 編碼x01.doc`, `GENIE 編碼x02.doc`, `GENIE 解網路原則x02.doc` (structure/protocol references)

## 1. What the reference describes

The reference is a compact smart-relay/PLC system (IM-31-02 V1.0 style) with:

- I/O model: inputs `I1..IC` (up to 12), outputs `Q1..Q8`, internal relays `M1..MF`, timers `T1..TF` (or T1-T8 depending model), counters `C1..C8`, RTC blocks `R1..R8`, analog compare blocks `G1..G4`, text blocks `H1..H8`.
- Fixed memory map for program/function blocks and runtime state (e.g. user program 512 bytes, ladder code ~285 bytes, timer/counter/RTC/analog code areas, current values, communication/LCD/stack buffers, coil/status bits, compiled machine-code area).
- Ladder programming model:
  - contacts NO/NC, rising/falling differential contacts `D`/`d`;
  - outputs normal, Set (S), Reset (R), Pulse (P);
  - grid connection elements (horizontal, vertical, short/branch) implement AND/OR;
  - scan column-by-column through the ladder then function blocks;
  - multiple pages (15 or 20 pages depending model, 10/20-point types).
- Function blocks:
  - Timers: mode N, time base Z, preset PE, reset RE1, current value;
  - Counters: up/down UD, reset RE1, preset PE, current value;
  - RTC: mode Z, week/day control WE, ON/OFF times;
  - Analog compare: mode N2, preset PE, A1/A2 inputs, compare bits;
  - Text display blocks H1..H8.
- Serial PC-LINK protocol:
  - 19200 8N1, max frame 128 bytes, STX (02h) ... ETX (03h), checksum/nibble format, 400 ms timeout, max 2 retries;
  - error codes: 1 frame/checksum/CMD, 2 run-mode command disabled, 3 secret-mode command disabled, 4 data out of range;
  - commands: ladder page read/write, function block read/write, coil status read/write, block status read/write, mode read/stop/run/all memory clear, self-test/EEPROM check, password read/write, points configuration;
  - security: separate RUN vs secret/maintenance mode; ladder/function-block writes disabled in RUN mode; password protection.
- Keypad/LCD operation:
  - SEL / arrow / OK navigation, ladder line/page editor, function block editor, RUN/STOP state, input/output/coil status, password/secret mode; keypad-oriented editing flow.

## 2. What to adopt in Smart AI Relay product plan

1. **Ladder/PLC instruction architecture (Phase 2/3/5)**:
   - Adopt GENIE-like ladder element set as the canonical compact instruction model: NO/NC contacts, D/d differential contacts, outputs normal/S/R/P, AND/OR connection grid, internal relays M, timers, counters, RTC, analog compare, text blocks.
   - Extend with modern blocks: AI trigger/AI status, compare/math, retentive timer/counter, Web/IDE FBD/ST editor that compiles to the same bytecode/rule tables.
   - Keep bytecode compact (hundreds of bytes to a few KB per program) so 20 programs x 20 blocks fit internal Flash/data area or OSPI easily.

2. **Program storage schema (Phase 1/3/5)**:
   - Store compact ladder pages + function-block tables + configuration in the same logical memory map layout as GENIE (program area, ladder code, timer/counter/RTC/analog code, block preset/current values, coil status bits) inside the A/B record payload defined in `PROGRAM_STORAGE_DESIGN.md`.
   - Provide converter between compact binary (device/Flash) and JSON (Web UI/Web IDE), preserving page/element/function-block IDs and validation rules.
   - Persist passwords/secret mode flags securely (hash/PIN policy), never store plaintext credentials in logs.

3. **Protocol/API (Phase 3/4/5)**:
   - Implement a compatibility layer with GENIE-style ASCII PC-LINK commands over RS485/USB (or Web API equivalent): ladder page read/write, function block read/write, coil status read/write, block status read/write, mode read/stop/run, memory clear, password/secret mode; same timeout/retry/checksum/error-code behavior for compatibility.
   - Add modern REST/JSON + WebSocket API for Web UI/Web IDE (same command semantics, stronger validation).
   - Enforce GENIE safety rule: ladder/function-block writes are disabled while PLC is RUNNING (`stop -> edit -> validate -> run`), secret/maintenance mode requires PIN; all writes go through runtime command queue/storage service.

4. **TFT UI (Phase 2/5)**:
   - Provide GENIE-style keypad editing flow on TFT: page/line navigation, SEL/arrow/OK, contact/coil/function-block selection, RUN/STOP indicator, input/output status monitor, password/secret mode.
   - Keep modern Web IDE for drag-drop/FBD; both produce the same project model.

5. **Web IDE/Ladder/OTA (Phase 5/7)**:
   - Ladder editor generates the GENIE-compatible compact program image; download/upload uses program storage A/B commit; OTA updates firmware only, never corrupts program/config.
   - Debug monitor maps coil/block/function-block addresses/IDs from memory map to live values.

## 3. Differences vs our RA6M5 product (keep/upgrade)

- Keep GENIE logical element/function-block model and command compatibility, but use 32-bit RA6M5, 8 relays/X1-X12, HuskyLens AI, TFT 320x240, Wi-Fi/USB/RS485 and modern JSON/WebSocket/OTA/CRC/A-B storage.
- Program capacity can exceed legacy 512-byte limit (use Flash/OSPI storage) while still supporting import/export of legacy GENIE-style ladder pages where feasible.
- Add modern safety: watchdog, safe-state mask, signed OTA, TLS-less local PIN/session auth; retain RUN/STOP edit protection.
- Document legacy command mapping and test with a PC tool/host serial simulator before claiming compatibility.

## 4. Implementation status (2026-12-24, D1-PROTO-004 / D3-PROTO-004)

Implemented in `smart_ai_relay_rvc_freertos/src/applications/src/r_app_genie.c/.h` (+ encoders in `r_genie_protocol.c`, USB raw tap
ring in `src/services/communication/usb/src/r_usb_service.c`, `R_APP_Usb_ReadRaw` wrapper, runtime hooks in
`r_app_runtime.c`). The GENIE module is the sole poller of `R_APP_Rs485_*` (19200 baud) and `R_APP_Usb_*`;
all product writes go through the runtime command queue / engine / RTC staging — never direct driver calls.

Command mapping (all frames STX `?`/`#`/`%` ... CS(H) CS(L) ETX, checksum over prefix+body):

| GENIE | Product mapping |
|---|---|
| MR | D1 = any program PGM_RUNNING; D2D3 = fw major/minor digits (`V2.1.0` -> `21`); D4 = MW points; D5 = `1` (DS1307 fitted) |
| ST / RU | Posts `PROGRAM_STOP` (running) / `PROGRAM_START` (selected) via runtime queue |
| CR / CW | Q1..Q8 <-> `relay_mask` (CW posts `RELAY_MANUAL`); I1..I12 <-> `input_mask`; T/C report enabled timer/counter rules; R1 = `rtc_valid`; G = OFF (no analog front-end); M + CW-written T/C/R/I use the session coil overlay. `FF` broadcast counts: T/M=15, C/R/Q=8, G=4, I=12 |
| LR / LW | 15 pages; canonical 35-byte element block (12x TYNUM + 3x V + 4x ONUM) stored in RAM; LW disabled in RUN/secret |
| FR / FW | T/C/R/G parameters in RAM, canonical content lengths 24/25/21/10 bytes; FW disabled in RUN/secret |
| BR / BW | Current values in RAM (T/C 5 B, R 4 B read / 5 B write, G 8 B); BW R additionally stages DS1307 hour/minute (week byte validated, weekday recomputed by runtime) and posts `RTC_SET`; BW allowed in RUN |
| CL | Clears GENIE RAM images only — deliberately never erases product programs/rules/storage |
| FC | OP1 sets test-mode flag; OP2 returns IX=`1` (internal Data Flash), EX=`0` |
| MW / PA | Points code (1=10, 2=20, default 2) and 4-digit password kept in RAM for the session only — storage schema v3 intentionally unchanged; plaintext is never logged |

Error precedence: malformed length/unknown command (`1`) -> RUN-mode guard (`2`) -> secret-mode guard (`3`,
module flag OR product SAFE state) -> value out of range (`4`). Frames failing framing/checksum are answered
with error `1` at ETX; codes `5` (ROM) and `6` (RTC absent) are defined but not emitted by this product.
Self-test: `R_APP_Genie_SelfTest()` (Diagnostics System Check) covers encoders, CR mapping, PA/MW, FC, LR/LW
and FW/FR/BW/BR round-trips, CL, and the RUN/secret guards against a fake snapshot.
**Pending:** real-board loopback against a GENIE host tool (RS485 DE timing, USB CDC enumeration) — the
legacy BR/BW/FB content encodings are reproduced at the documented byte-layout level and kept as opaque
session images, so host-tool rendering of those values remains to be confirmed on hardware.
