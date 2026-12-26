# Module 12 — Storage (internal Data Flash, schema v3)

| Field | Value |
|---|---|
| Module ID | `MOD-STORAGE` (D1-STOR, D2-STOR traceability) |
| Source | `src/applications/src/r_app_storage.c/.h`; backend `src/services/system/src/r_storage_flash.c/.h` |
| Hardware | RA6M5 internal Data Flash 8 KB @ `0x08000000` (FSP `r_flash_hp`, `g_flash0`) |
| Design overview | `docs/DESIGN_OVERVIEW.md` §8 · schema design: `docs/design/PROGRAM_STORAGE_DESIGN.md` |

## 1. Purpose

Persists everything the user configures (programs, schedules, AI/PLC rules, device/relay names, safe
masks, pulse presets) across reset/power-off, with corruption tolerance: a torn or corrupt record must
never brick the configuration.

## 2. Design idea — two independent A/B groups

Schema v3 splits persistence into two record groups with independent A/B slots, sequences and CRCs,
so **Save Program never touches Settings** and vice versa (the UI exposes them separately):

| Group | Slot A | Slot B | Record |
|---|---|---|---|
| Program (schedules/programs/rules) | `0x08000000` (2,560 B) | `0x08000A00` (2,560 B) | 2,352 B / 37 blocks |
| Settings (names/safe mask/pulses) | `0x08001400` (512 B) | `0x08001600` (512 B) | 272 B / 5 blocks |

Each record: magic `SAR1`, schema version 3, sequence number, payload length, CRC32 (plugin
checked with `R_APP_Storage_Crc32`). The touch-calibration record lives separately at `0x08001800`
(module 04). Each group keeps only gen+1 slot semantics via sequence: load picks the highest valid
sequence; save always writes the *inactive* slot and flips only after read-back verification — a
power cut mid-save therefore leaves the previous valid record active.

## 3. Non-blocking save FSM

`R_APP_Storage_StartSave(target)` snapshots the blob(s) into the job; `R_APP_Storage_Process()`
advances one 64-byte erase/write chunk per runtime loop (genuine Flash erase/write happens in the
backend between external-WDT kicks), then reads back and CRC-validates before marking the slot active
and clearing the corresponding dirty flag (`dirty_program`/`dirty_settings`). Boot
(`R_APP_Storage_BootLoad`) validates both groups independently: a corrupt group keeps compiled
defaults + an error status while the other group still loads.

## 4. Backend notes

`r_storage_flash` wraps FSP `r_flash_hp`: 64-byte lock/program units, HOCO must be started by
clearing `HOCOCR.HCSTP` with CGC register protection temporarily disabled (`PRCR.PRC0`) — without
that, writes are silently ignored and open fails with "HOCO not stable" (found in bring-up, fixed).
Factory clear erases all four slots synchronously from the reset command path (WDT kicked per chunk).
Retentive PLC timer/counter state is *not* in these records — it lives in VBATT backup registers
(magic/version/FNV checksum, throttled writes; see module 11).

## 5. Failure behavior (what the reviewer should verify in code)

- Power cut during save → old slot still active (sequence not yet flipped).
- Corrupt active slot → fall back to the other slot; both corrupt → defaults + error toast/log.
- Schema newer than supported → record rejected, defaults kept (never crash on a future format).
- Save while relays pulse / AI scans → chunked job + kicks keep timing; no WDT reset.
