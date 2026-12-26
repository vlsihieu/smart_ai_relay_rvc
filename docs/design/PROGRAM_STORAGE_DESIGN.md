# Smart AI Relay - Program Storage Design (Phase 1/3/5)

- Date: 2026-12-22
- Status: application layer + real internal Data Flash backend implemented (2026-12-22, batch 2); board power-cycle test still required.
- Related: `docs/design/SMART_AI_RELAY_PRODUCT_PLAN.md` section 0.1, Phase 1/3/5/8.

## 1. Scope

Persist user programs and product configuration across reset/power-off and share the same schema with TFT, Web UI and Web IDE:

- Up to `R_APP_MAX_PROGRAMS = 20` programs, `R_APP_MAX_BLOCKS = 20` blocks/program:
  - name, enabled, uses_ai, relay_mask, rules/blocks (when-if-then opcode/operands), schedule text, version/CRC, optional retentive state.
- 8 PLC/AI rules (`r_ai_rule_t`): target/source, min_count, relay, action, pulse/period, enabled.
- 8 relays: names, `relay_safe_mask`, pulse presets (`relay_pulse_ms[8]`).
- Weekly schedules: 8 relays x 3 slots (days_mask, on/off time, enabled).
- Device/network/security settings: device_name, Wi-Fi mode/SSID/password, Web PIN policy, touch calibration constants, UI language.
- Optional retentive counters/timers (policy controlled per rule/program; default config + program only).
- Factory default program/config set (read-only in firmware or separate default slot).

## 2. Storage medium / partition plan

Preferred:
- **External OSPI/QSPI flash** if populated: holds user project/config + Web assets + OTA staging/backup in separate partitions.
- **Internal Data Flash (RA6M5)** for compact config/program if no external flash; compact binary schema required.

Proposed partitions (adjust to actual flash size):
| Partition | Content | Notes |
|---|---|---|
| `config_a` / `config_b` | active/backup config+program record | A/B ping-pong, CRC32 |
| `program_a` / `program_b` (optional split) | user programs/rules/schedules | separate from device/network if desired |
| `factory` | default programs/config | read-only, immutable |
| `web_assets` | HTML/CSS/JS (external flash) | separate from user config |
| `ota_staging` / `firmware_a/b` | OTA image + boot metadata | never overlapped with config |

## 3. Record format

```
Record header (fixed, little-endian):
  magic       u32   'S','A','R','1' (0x31524153)
  schema_ver  u16   current = 1
  flags       u16   bit0 = factory default, bit1 = valid marker
  seq         u32   monotonically increasing commit counter
  payload_len u32   bytes
  payload_crc u32   CRC32 over payload
  header_crc  u32   CRC32 over header bytes before this field
Payload:
  TLV blocks (tag u16, len u16, value[len]) sorted by tag:
   1 device/network/security config
   2 relay config (names, safe mask, pulse presets)
   3 schedules[8][3]
   4 programs[20] + blocks[20] each
   5 AI/PLC rules[8]
   6 retentive state (optional)
```

- Validation before commit: schema range checks, enum ranges, relay < 8, min_count 1..32, pulse 1..3,600,000 ms, program block limits, duplicate/empty validation policy.
- Commit sequence: write inactive slot -> verify readback + payload CRC -> update active slot metadata -> old slot becomes backup. On boot choose highest valid `seq`; if both invalid load factory defaults and set error flag/toast.
- Power-loss safety: header written last (or dual marker); partial write ignored; CRC mismatch increments fallback counter.
- Migration: `schema_ver` switch; unknown newer version rejected (keep old active slot), unknown older migrated or defaulted with log.

## 4. Service/API design

### Driver/service layer
- Phase 1 backend (either internal data flash driver or OSPI driver) exposes:
  - `Init/IsReady/GetInfo`
  - `Read(offset, buf, len)`, `Write(offset, buf, len)`, `Erase(region)`
  - partition map lookup, busy/error status, write/aligned constraints.
- `r_storage_service` (Phase 3):
  - `R_STORAGE_SVC_Init/Process(elapsed)`, non-blocking chunked write state machine
  - `R_STORAGE_SVC_Load(record_selector, buf, cap, out_len)` -> validates header/CRC
  - `R_STORAGE_SVC_Save(record_selector, buf, len)` -> A/B commit, returns busy/ok/fail
  - `R_STORAGE_SVC_SaveStatus()` -> idle/busy/ok/error/active_slot/seq/CRC
  - `R_STORAGE_SVC_FactoryReset()` -> load defaults / mark default slot
  - `R_STORAGE_SVC_ClearError()`

### Application layer
- `r_app_storage.c/.h`:
  - `R_APP_Storage_Init(snapshot*)` loads active record before engine init (after model defaults); validates and applies to snapshot.
  - `R_APP_Storage_SavePrograms/Rule/Schedule/All()` marks sections dirty; runtime calls chunked save during idle/no blocking; save status reflected in snapshot (`save_state`: dirty/saving/saved/error, slot, seq, last_error).
  - Serialize/deserialize functions per TLV tag; CRC32 helper; default image seed.
  - Validation function returns error list/line for Web/IDE.
- Runtime commands:
  - `R_APP_CMD_SAVE_CONFIG` (all sections / selected section), `R_APP_CMD_FACTORY_RESET` (currently exists, extend to storage clear), optional `R_APP_CMD_LOAD_DEFAULTS`.
  - Saves never run inside LVGL callback; queue command -> runtime chunked storage process.
- Dirty/auto-save policy:
  - TFT/Web explicit Save button -> immediate atomic save.
  - Config edits mark `dirty`; optional debounce auto-save e.g. 2 s after last change if enabled (default off for flash wear until confirmed).
  - Before Restart/OTA: ensure save if dirty or refuse with prompt; before OTA also verify program backup.

## 5. UI / Web / IDE touch points

- TFT (`r_ui_adapter.c`):
  - Settings/Programs/AI Rules/Relay Schedule show `dirty` marker (`*` / `UNSAVED` badge) where practical; primary action `Save` -> `R_APP_CMD_SAVE_CONFIG`.
  - Toast: `Saving...`, `Saved (slot A/B)`, `Save failed: storage error`, `Restored defaults`.
  - Diagnostics screen: storage status (ready/error, active slot, sequence, CRC OK/FAIL).
- Web UI/API:
  - `GET /api/config`, `GET /api/programs`, `PUT /api/programs` (validate + save), `POST /api/save`, `POST /api/factory-reset`, `GET /api/storage/status`, backup/restore JSON file download/upload.
  - Reject invalid payload with HTTP 4xx + field errors; active config unchanged.
- Web IDE:
  - Download project contains programs/rules/schedules/config; upload validates then commits via storage service; version field in project file; compatibility check `schema_ver`.

## 6. Implementation order (locked)

1. Phase 1: verify flash hardware on schematic, add FSP Flash/OSPI stack, implement driver read/write/erase + partition map, test erase/write/readback/CRC/power-cut.
2. Phase 3: implement `r_storage_service` A/B commit + `r_app_storage` TLV serialization/deserialization + validation/defaults; wire load at boot and Save command/chunked process; add diagnostics/snapshot fields.
3. Phase 2/3 TFT: Save action + dirty indicator + toast/DIAG storage status; add `R_APP_CMD_SAVE_CONFIG`.
4. Phase 5: Web API/IDE upload/download/backup/restore + OTA partition separation.
5. Phase 8: factory default image, production flashing defaults, soak/power-cut tests.

## 7. Test cases (minimum)

- Fresh boot factory defaults -> edit program/rules/schedule/names/safe/pulse -> Save -> reset -> exact restore + CRC OK.
- Power cut during write (simulated/bench) -> old slot remains active, boot succeeds.
- Corrupt active slot -> fallback to backup slot; corrupt both -> factory defaults + error log.
- Invalid program/rule upload -> rejected, old config unchanged.
- Save while relays pulsing / AI scanning -> scan timing not broken, save status completes.
- OTA update/rollback does not modify program/config slot.
- Factory reset clears credentials/programs and restores defaults.

## 8. Implementation note - schema v3 + gaps closure (2026-12-22)

- Storage hardware: RA6M5 internal Data Flash 8 KB at `0x08000000`, 64-byte erase blocks, 4-byte write units; FSP 6.5.0 `r_flash_hp` Data Flash only (`FLASH_HP_CFG_DATA_FLASH_PROGRAMMING_ENABLE=1`).
- **Schema v3 split records (semantic Save Program / Save Settings):**
  - Program group: Slot A `0x08000000`..`0x080009FF`, Slot B `0x08000A00`..`0x080013FF` (2560 B each = 40 blocks); record size 2352 B (37 blocks) containing schedules + programs + AI/PLC rules.
  - Settings group: Slot A `0x08001400`..`0x080015FF`, Slot B `0x08001600`..`0x080017FF` (512 B each = 8 blocks); record size 272 B (5 blocks) containing device name + relay names/safe mask/pulse presets.
  - Each group has independent active slot, sequence, CRC and corrupt flag. Save Program never modifies Settings and vice versa. Old v2 combined records are rejected (schema mismatch) -> defaults + error status.
- **Non-blocking save state machine (`D1-SM-006`):** `R_APP_Storage_StartSave(snap,target)` validates/builds record + header and sets phase ERASE; `R_APP_Storage_Process(snap,&target)` runs one 64-byte erase/write chunk per 5 ms runtime loop, then VERIFY (readback header/payload/CRC/memcmp) before switching active slot; runtime tracks `storage_busy/target/next_target` for sequential ALL; old active slot remains valid on power loss.
- **Retentive persistence (`D1-SM-007`):** engine timer phase/counter arrays persist in RA6M5 VBATT backup registers (`R_SYSTEM->VBTBKR`, 52-byte struct with magic/version/FNV checksum). Counter changes and rule resets save immediately; retentive timer phase saves at 100 ms cadence; invalid magic/checksum falls back to zeros. Requires VBATT battery (CR2032 on board) to survive power-off.
- **Dirty markers / UI (`D1-UI-004`):** `*`/UNSAVED indicators now on Programs list/detail, AI Rules list/editor, Relay Schedule, Relay Details (settings edits), Settings badge, and Program/Storage screen; Save Program clears only `dirty_program`, Save Settings only `dirty_settings`, Load clears both.
- **Self-test (`D1-TEST-001`):** `r_app_selftest.c` tests CRC32 known vector, GENIE parser framing/checksum, storage Program/Settings validation, state machine transition table, rule compare/AND helpers; runs from Diagnostics System Check and logs `[D1][TEST]`.
- **Remaining gaps:** GENIE dispatcher/transport + full ladder/program engine remain deferred (batch 3/4); hardware rework and board tests remain per `HARDWARE_BRINGUP_TEST_PLAN.md`.
