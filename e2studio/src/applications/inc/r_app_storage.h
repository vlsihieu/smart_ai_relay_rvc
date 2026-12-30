/*******************************************************************************************************************//**
 * @file r_app_storage.h
 * @brief Application storage layer: separate Program and Settings A/B records in RA6M5 internal Data Flash.
 *
 * @details
 *  Schema v3 splits the persisted configuration into two independent A/B record groups so Save Program and
 *  Save Settings are semantically separate:
 *    - Program group (rules/schedules/programs/AI-PLC rules):
 *        Slot A 0x08000000 .. 0x080009FF (2560 B), Slot B 0x08000A00 .. 0x080013FF (2560 B)
 *    - Settings group (device name/relay names/safe mask/pulse presets):
 *        Slot A 0x08001400 .. 0x080015FF (512 B), Slot B 0x08001600 .. 0x080017FF (512 B)
 *  Save is non-blocking: R_APP_Storage_StartSave() prepares a job; R_APP_Storage_Process() performs one
 *  64-byte erase/write chunk per runtime loop and finishes with readback CRC/validation.
 *  Traceability: D1-STOR-001..006, D2-STOR-002..006, D1-UI-003, D1-SM-006.
 **********************************************************************************************************************/

#ifndef R_APP_STORAGE_H_
#define R_APP_STORAGE_H_

#include <stdbool.h>
#include <stdint.h>
#include "r_app_model.h"

#ifdef __cplusplus
extern "C" {
#endif

#define R_APP_STORAGE_MAGIC                   (0x31524153UL) /**< 'SAR1'. */
#define R_APP_STORAGE_SCHEMA_VERSION          (3U)           /**< v3: split Program/Settings A/B records. */
#define R_APP_STORAGE_SETTINGS_SCHEMA_VERSION (4U)           /**< v4: Settings blob gains persisted PID rule configs (Program stays v3). */
#define R_APP_STORAGE_SETTINGS_LEGACY_BLOB_SIZE (248U)       /**< sizeof(Settings blob) in v3 records, for legacy migration. */
#define R_APP_STORAGE_SLOT_COUNT              (2U)
#define R_APP_STORAGE_SLOT_NONE               (0xFFU)

#define R_APP_STORAGE_PROGRAM_SLOT_A_OFFSET   (0x0000UL)
#define R_APP_STORAGE_PROGRAM_SLOT_B_OFFSET   (0x0A00UL)     /**< 2560 B (40 blocks) per program slot. */
#define R_APP_STORAGE_PROGRAM_SLOT_SIZE       (0x0A00UL)
#define R_APP_STORAGE_SETTINGS_SLOT_A_OFFSET  (0x1400UL)
#define R_APP_STORAGE_SETTINGS_SLOT_B_OFFSET  (0x1600UL)     /**< 512 B (8 blocks) per settings slot. */
#define R_APP_STORAGE_SETTINGS_SLOT_SIZE      (0x0200UL)

/** Result returned by storage APIs/state machine. */
typedef enum e_r_app_storage_result
{
    R_APP_STORAGE_OK = 0,    /**< Operation completed successfully. */
    R_APP_STORAGE_EMPTY,     /**< No valid record in requested group(s). */
    R_APP_STORAGE_INVALID,   /**< Validation/CRC/schema/verify error. */
    R_APP_STORAGE_IO_ERROR,  /**< Backend read/write/erase error. */
    R_APP_STORAGE_BUSY,      /**< Non-blocking save job still in progress. */
    R_APP_STORAGE_IDLE       /**< No job active / nothing to process. */
} r_app_storage_result_t;

/** Persisted PID rule configuration subset (runtime state is not stored). */
typedef struct st_r_app_storage_pid_cfg
{
    bool     enabled;
    uint8_t  pv_source;
    uint8_t  mode;
    bool     reverse;
    uint8_t  relay;
    int32_t  setpoint;
    float    kp;
    float    ti_ms;
    float    td_ms;
    uint32_t sample_ms;
    uint32_t period_ms;
    uint8_t  out_mode;
    int32_t  relay_hi;
    int32_t  relay_lo;
    bool     manual;
    int32_t  manual_output;
} r_app_storage_pid_cfg_t;

/** Settings-only persisted blob (Settings record payload). */
typedef struct st_r_app_storage_settings_blob
{
    char     device_name[20];
    char     relay_name[R_APP_RELAY_COUNT][R_APP_NAME_LEN];
    uint8_t  relay_safe_mask;
    uint8_t  language;            /**< UI language (R_APP_LANG_EN / R_APP_LANG_TW); stored in the former padding so the blob size is unchanged. */
    uint8_t  reserved[2];
    uint32_t relay_pulse_ms[R_APP_RELAY_COUNT];
    r_app_storage_pid_cfg_t pid_cfg[R_APP_MAX_PID_RULES]; /**< Persisted PID rules (schema v4; zeroed defaults for legacy v3 records). */
} r_app_storage_settings_blob_t;

/** Program/rules persisted blob (Program record payload). */
typedef struct st_r_app_storage_program_blob
{
    r_schedule_t     schedule[R_APP_RELAY_COUNT][R_APP_MAX_SCHEDULES];
    uint8_t          prog_count;
    r_program_info_t prog[R_APP_MAX_PROGRAMS];
    r_ai_rule_t      ai_rule[R_APP_MAX_AI_RULES];
} r_app_storage_program_blob_t;

/** D2-STOR-002/003: open Data Flash, scan Program/Settings A/B groups and publish status. */
void R_APP_Storage_Init(r_app_snapshot_t * snap);

/** D1-SM-006: start non-blocking save of one group (R_APP_SAVE_TARGET_PROGRAM or ...SETTINGS). */
r_app_storage_result_t R_APP_Storage_StartSave(r_app_snapshot_t * snap, uint32_t target);

/**
 * D1-SM-006: advance active save job by one erase/write chunk.
 * Returns R_APP_STORAGE_BUSY while running; on completion returns OK/INVALID/IO_ERROR and writes target to
 * *p_target (when non-NULL). When no job is active returns R_APP_STORAGE_IDLE.
 */
r_app_storage_result_t R_APP_Storage_Process(r_app_snapshot_t * snap, uint32_t * p_target);

/** D1-SM-006: true while a save job is in progress. */
bool R_APP_Storage_IsBusy(void);

/** D2-STOR-003: load highest valid Program and/or Settings record into snapshot. Leaves snapshot unchanged on error. */
r_app_storage_result_t R_APP_Storage_Load(r_app_snapshot_t * snap);

/** D2-STOR-003: boot restore; keeps defaults and IDLE status when no record exists. */
r_app_storage_result_t R_APP_Storage_BootLoad(r_app_snapshot_t * snap);

/** D2-STOR-004: erase all Program/Settings A/B slots (factory reset). */
r_app_storage_result_t R_APP_Storage_FactoryClear(r_app_snapshot_t * snap);

/** D1-STOR-005: validate Program and Settings blobs independently. */
bool R_APP_Storage_ValidateProgramBlob(r_app_storage_program_blob_t const * blob);
bool R_APP_Storage_ValidateSettingsBlob(r_app_storage_settings_blob_t const * blob);

/** D1-STOR-006: CRC32 utility (poly 0xEDB88320). */
uint32_t R_APP_Storage_Crc32(uint8_t const * data, uint32_t length);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_STORAGE_H_ */
