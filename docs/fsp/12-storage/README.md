# 12 — Storage (internal Data Flash, schema v3)

Full doc: [`../../modules/12-storage.md`](../../modules/12-storage.md) ·
Schema design: [`../../design/PROGRAM_STORAGE_DESIGN.md`](../../design/PROGRAM_STORAGE_DESIGN.md) · Index: [`../README.md`](../README.md)

## Short summary

Persists everything the user configures (programs, schedules, AI/PLC rules,
device/relay names, safe masks, pulse presets) across reset/power-off, with
corruption tolerance: a torn or corrupt record must never brick the
configuration. Schema v3 uses **two independent A/B groups** (Program and
Settings) with separate slots, sequences and CRCs — Save Program never touches
Settings and vice versa. Saves run as a non-blocking FSM (one 64 B erase/write
chunk per runtime loop, read-back + CRC before the slot flips active).

- Source: `src/applications/src/r_app_storage.c/.h`; backend `src/services/system/src/r_storage_flash.c/.h`
- Module ID: `MOD-STORAGE` (D1-STOR, D2-STOR)

## FSP MCU configuration

| Item | Value |
|---|---|
| MCU | `R7FA6M5BH3CFC` (RA6M5, LQFP-176), FSP 6.5.0 |
| Data Flash | 8,192 B total @ `0x08000000` (MCU built-in Data Flash area) |
| FSP instance | **`g_flash0`** — FSP `r_flash_hp` (high-performance flash driver) |
| Access unit | 64-byte lock/program units |
| Interrupts / DTC | `g_flash0` itself is polled (`data_flash_bgo = false`, callback `NULL`, FCU IRQ/IPL disabled in the generated cfg). System-wide in the same generated config: `g_wdt0` (timeout 16384 ÷128, callback `NULL` — kicked by the runtime, including during writes) and the DTC transfer instances wired to SPI0/module 04 (not used by Flash) |

| Group | Slot A | Slot B | Record |
|---|---|---|---|
| Program (schedules/programs/rules) | `0x08000000` (2,560 B) | `0x08000A00` (2,560 B) | 2,352 B / 37 blocks |
| Settings (names/safe mask/pulses) | `0x08001400` (512 B) | `0x08001600` (512 B) | 272 B / 5 blocks |
| Touch calibration (module 04) | — | `0x08001800` (64 B block) | magic `0x4C414354`, v2, CRC-32 |

Each record: magic `SAR1`, schema version 3, sequence number, payload length,
CRC32. Load picks the highest valid sequence; save always writes the
**inactive** slot and flips only after read-back verification — a power cut
mid-save leaves the previous valid record active.

## Notes

- **HOCO requirement (bring-up fix):** `r_storage_flash` must start the HOCO
  by clearing `HOCOCR.HCSTP` with CGC register protection temporarily disabled
  (`PRCR.PRC0`) — without that, Data Flash writes are silently ignored and
  open fails with "HOCO not stable".
- Factory clear erases all four slots synchronously from the reset command
  path (WDT kicked per chunk).
- Retentive PLC timer/counter state is **not** in these records — it lives in
  VBATT backup registers (magic/version/FNV checksum, throttled writes).
- A record with a newer schema than supported is rejected (defaults kept);
  both groups corrupt → compiled defaults + error toast/log, never a crash.
