/*******************************************************************************************************************//**
 * @file r_app_storage.c
 * @brief Split Program/Settings A/B storage in RA6M5 internal Data Flash + non-blocking save state machine.
 *
 * @details
 *  Traceability: [D1-STOR-001..006], [D2-STOR-002..006], [D1-UI-003] semantic Save Program/Settings,
 *  [D1-SM-006] non-blocking save job (erase -> write -> verify, one 64-byte chunk per Process call).
 **********************************************************************************************************************/

#include <stddef.h>
#include <string.h>
#include "r_app_storage.h"
#include "r_storage_flash.h"
#include "common_utils.h"
#include "r_app_pid_asm.h"

/* ARM assembly CRC-32 core (r_storage_crc_asm.S); NULL data returns 0 there as well. */
uint32_t storage_crc32_asm(uint8_t const * data, uint32_t length);

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define STORAGE_GROUP_PROGRAM       (0U)
#define STORAGE_GROUP_SETTINGS      (1U)
#define STORAGE_GROUP_COUNT         (2U)
#define STORAGE_TARGET_PROGRAM      (1U) /**< Matches R_APP_SAVE_TARGET_PROGRAM. */
#define STORAGE_TARGET_SETTINGS     (2U) /**< Matches R_APP_SAVE_TARGET_SETTINGS. */
#define STORAGE_WIRE_SIZE(n)        (((uint32_t) (n) + 3UL) & ~3UL)
#define STORAGE_BLOCKS_FOR(n)       ((STORAGE_WIRE_SIZE(n) + R_STORAGE_FLASH_BLOCK_SIZE - 1UL) / R_STORAGE_FLASH_BLOCK_SIZE)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_storage_header
{
    uint32_t magic;
    uint16_t schema_version;
    uint16_t flags;
    uint32_t seq;
    uint32_t payload_length;
    uint32_t payload_crc;
    uint32_t header_crc;
} r_app_storage_header_t;

typedef struct st_r_app_storage_program_record
{
    r_app_storage_header_t        header;
    r_app_storage_program_blob_t  blob;
} r_app_storage_program_record_t;

typedef struct st_r_app_storage_settings_record
{
    r_app_storage_header_t        header;
    r_app_storage_settings_blob_t blob;
} r_app_storage_settings_record_t;

typedef struct st_storage_group_state
{
    bool     valid[R_APP_STORAGE_SLOT_COUNT];
    uint32_t slot_seq[R_APP_STORAGE_SLOT_COUNT];
    uint8_t  active_slot;
    uint32_t active_seq;
    uint32_t active_crc;
    bool     corrupt_seen;
} storage_group_state_t;

typedef enum e_storage_job_kind
{
    STORAGE_JOB_NONE = 0,
    STORAGE_JOB_PROGRAM,
    STORAGE_JOB_SETTINGS
} storage_job_kind_t;

typedef enum e_storage_phase
{
    STORAGE_PHASE_IDLE = 0,
    STORAGE_PHASE_ERASE,
    STORAGE_PHASE_WRITE,
    STORAGE_PHASE_VERIFY
} storage_phase_t;

typedef struct st_storage_job
{
    bool                active;
    storage_job_kind_t  job;
    storage_phase_t     phase;
    uint32_t            target;
    uint8_t             slot;
    uint32_t            seq;
    uint32_t            payload_crc;
    uint32_t            erase_offset;
    uint32_t            erase_remaining;
    uint32_t            write_offset;
    uint32_t            write_total;
} storage_job_ctx_t;

/* Compile-time guards: each record must fit its Data Flash slot and be 4-byte aligned. */
typedef char r_app_storage_prog_fits[(sizeof(r_app_storage_program_record_t) <= R_APP_STORAGE_PROGRAM_SLOT_SIZE) ? 1 : -1];
typedef char r_app_storage_set_fits[(sizeof(r_app_storage_settings_record_t) <= R_APP_STORAGE_SETTINGS_SLOT_SIZE) ? 1 : -1];
typedef char r_app_storage_prog_align[((sizeof(r_app_storage_program_record_t) % 4U) == 0U) ? 1 : -1];
typedef char r_app_storage_set_align[((sizeof(r_app_storage_settings_record_t) % 4U) == 0U) ? 1 : -1];

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static r_app_storage_program_record_t  s_prog_work;
static r_app_storage_program_record_t  s_prog_verify;
static r_app_storage_settings_record_t s_set_work;
static r_app_storage_settings_record_t s_set_verify;
static storage_group_state_t           s_groups[STORAGE_GROUP_COUNT];
static storage_job_ctx_t               s_job;
static bool                            s_flash_ready;

/***********************************************************************************************************************
 * Private functions: generic helpers
 **********************************************************************************************************************/
static void storage_copy_str(char * dst, size_t cap, char const * src)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == cap))
    {
        return;
    }
    if (NULL != src)
    {
        while (((i + 1U) < cap) && ('\0' != src[i]))
        {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static void storage_set_status(r_app_snapshot_t * snap, r_save_state_t state, char const * text)
{
    if (NULL == snap)
    {
        return;
    }
    snap->save_state = state;
    storage_copy_str(snap->save_status, sizeof(snap->save_status), text);
}

static uint32_t storage_slot_offset(uint32_t group, uint8_t slot)
{
    uint32_t offset;

    if (STORAGE_GROUP_PROGRAM == group)
    {
        offset = (0U == slot) ? R_APP_STORAGE_PROGRAM_SLOT_A_OFFSET : R_APP_STORAGE_PROGRAM_SLOT_B_OFFSET;
    }
    else
    {
        offset = (0U == slot) ? R_APP_STORAGE_SETTINGS_SLOT_A_OFFSET : R_APP_STORAGE_SETTINGS_SLOT_B_OFFSET;
    }
    return offset;
}

static uint32_t storage_group_record_size(uint32_t group)
{
    return (STORAGE_GROUP_PROGRAM == group) ? (uint32_t) sizeof(r_app_storage_program_record_t) :
           (uint32_t) sizeof(r_app_storage_settings_record_t);
}

static uint32_t storage_group_wire_size(uint32_t group)
{
    return STORAGE_WIRE_SIZE(storage_group_record_size(group));
}

static void * storage_work_ptr(uint32_t group)
{
    return (STORAGE_GROUP_PROGRAM == group) ? (void *) &s_prog_work : (void *) &s_set_work;
}

static void * storage_verify_ptr(uint32_t group)
{
    return (STORAGE_GROUP_PROGRAM == group) ? (void *) &s_prog_verify : (void *) &s_set_verify;
}

static uint8_t storage_group_slot_from_job(storage_job_kind_t job)
{
    return (STORAGE_JOB_PROGRAM == job) ? (uint8_t) STORAGE_GROUP_PROGRAM : (uint8_t) STORAGE_GROUP_SETTINGS;
}

static uint8_t storage_job_next_slot(uint32_t group)
{
    storage_group_state_t const * g = &s_groups[group];

    if (R_APP_STORAGE_SLOT_NONE == g->active_slot)
    {
        return 0U;
    }
    return (0U == g->active_slot) ? 1U : 0U;
}

static bool storage_header_valid(r_app_storage_header_t const * h, uint32_t expected_len, uint16_t expected_schema)
{
    r_app_storage_header_t copy;
    uint32_t               crc;

    if (NULL == h)
    {
        return false;
    }
    (void) memcpy(&copy, h, sizeof(copy));
    if ((R_APP_STORAGE_MAGIC != copy.magic) ||
        (expected_schema != copy.schema_version) ||
        (expected_len != (uint32_t) copy.payload_length) ||
        (0U != (copy.flags & 0x0001U)))
    {
        return false;
    }
    copy.header_crc = 0U;
    crc = R_APP_Storage_Crc32((uint8_t const *) &copy, (uint32_t) sizeof(copy));
    return (crc == h->header_crc);
}

static void storage_fill_header(r_app_storage_header_t * h, uint32_t seq, uint32_t payload_len, uint32_t payload_crc,
                            uint16_t schema_version)
{
    (void) memset(h, 0, sizeof(*h));
    h->magic          = R_APP_STORAGE_MAGIC;
    h->schema_version = schema_version;
    h->flags          = 0U;
    h->seq            = seq;
    h->payload_length = payload_len;
    h->payload_crc    = payload_crc;
    h->header_crc     = 0U;
    h->header_crc     = R_APP_Storage_Crc32((uint8_t const *) h, (uint32_t) sizeof(*h));
}

static bool storage_program_record_valid(r_app_storage_program_record_t const * rec)
{
    if ((!storage_header_valid(&rec->header, (uint32_t) sizeof(rec->blob), (uint16_t) R_APP_STORAGE_SCHEMA_VERSION)) ||
        (R_APP_Storage_Crc32((uint8_t const *) &rec->blob, (uint32_t) sizeof(rec->blob)) != rec->header.payload_crc))
    {
        return false;
    }
    return R_APP_Storage_ValidateProgramBlob(&rec->blob);
}

static bool storage_settings_record_valid(r_app_storage_settings_record_t const * rec)
{
    uint32_t const len    = rec->header.payload_length;
    bool const     legacy = (len == (uint32_t) R_APP_STORAGE_SETTINGS_LEGACY_BLOB_SIZE);
    uint16_t const schema = legacy ? (uint16_t) R_APP_STORAGE_SCHEMA_VERSION :
                                     (uint16_t) R_APP_STORAGE_SETTINGS_SCHEMA_VERSION;

    if ((!storage_header_valid(&rec->header, len, schema)) ||
        (R_APP_Storage_Crc32((uint8_t const *) &rec->blob, len) != rec->header.payload_crc))
    {
        return false;
    }
    return R_APP_Storage_ValidateSettingsBlob(&rec->blob);
}

static bool storage_read_record(uint32_t group, uint8_t slot, void * rec)
{
    bool const ok = R_STORAGE_FLASH_Read(storage_slot_offset(group, slot), rec, storage_group_record_size(group));

    if (ok && (STORAGE_GROUP_SETTINGS == group))
    {
        r_app_storage_settings_record_t * srec = (r_app_storage_settings_record_t *) rec;

        if (R_APP_STORAGE_SETTINGS_LEGACY_BLOB_SIZE == srec->header.payload_length)
        {
            /* Legacy v3 record: PID config tail reads as factory defaults (all zero = disabled). */
            (void) memset(srec->blob.pid_cfg, 0, sizeof(srec->blob.pid_cfg));
        }
    }
    return ok;
}

static bool storage_record_valid(uint32_t group, void const * rec)
{
    if (STORAGE_GROUP_PROGRAM == group)
    {
        return storage_program_record_valid((r_app_storage_program_record_t const *) rec);
    }
    return storage_settings_record_valid((r_app_storage_settings_record_t const *) rec);
}

/***********************************************************************************************************************
 * Private functions: snapshot <-> blob
 **********************************************************************************************************************/
static void storage_settings_from_snapshot(r_app_snapshot_t const * snap, r_app_storage_settings_blob_t * blob)
{
    (void) memset(blob, 0, sizeof(*blob));
    storage_copy_str(blob->device_name, sizeof(blob->device_name), snap->device_name);
    (void) memcpy(blob->relay_name, snap->relay_name, sizeof(blob->relay_name));
    blob->relay_safe_mask = snap->relay_safe_mask;
    blob->language        = (R_APP_LANG_TW == snap->language) ? R_APP_LANG_TW : R_APP_LANG_EN; /* UI language, persisted with Settings. */
    (void) memcpy(blob->relay_pulse_ms, snap->relay_pulse_ms, sizeof(blob->relay_pulse_ms));
    {
        uint32_t pi;

        for (pi = 0U; pi < R_APP_MAX_PID_RULES; pi++)
        {
            r_app_storage_pid_cfg_t * cfg  = &blob->pid_cfg[pi];
            r_pid_rule_t const *      rule = &snap->pid_rule[pi];

            cfg->enabled       = rule->enabled;
            cfg->pv_source     = rule->pv_source;
            cfg->mode          = rule->mode;
            cfg->reverse       = rule->reverse;
            cfg->relay         = rule->relay;
            cfg->setpoint      = rule->setpoint;
            cfg->kp            = rule->kp;
            cfg->ti_ms         = rule->ti_ms;
            cfg->td_ms         = rule->td_ms;
            cfg->sample_ms     = rule->sample_ms;
            cfg->period_ms     = rule->period_ms;
            cfg->out_mode      = rule->out_mode;
            cfg->relay_hi      = rule->relay_hi;
            cfg->relay_lo      = rule->relay_lo;
            cfg->manual        = rule->manual;
            cfg->manual_output = rule->manual_output;
        }
    }
}

static void storage_settings_to_snapshot(r_app_storage_settings_blob_t const * blob, r_app_snapshot_t * snap)
{
    storage_copy_str(snap->device_name, sizeof(snap->device_name), blob->device_name);
    (void) memcpy(snap->relay_name, blob->relay_name, sizeof(snap->relay_name));
    snap->relay_safe_mask = blob->relay_safe_mask;
    /* Clamp on load: legacy records have 0 in this padding byte and must keep loading as English. */
    snap->language        = (R_APP_LANG_TW == blob->language) ? R_APP_LANG_TW : R_APP_LANG_EN;
    (void) memcpy(snap->relay_pulse_ms, blob->relay_pulse_ms, sizeof(snap->relay_pulse_ms));
    {
        uint32_t pi;

        for (pi = 0U; pi < R_APP_MAX_PID_RULES; pi++)
        {
            r_app_storage_pid_cfg_t const * cfg  = &blob->pid_cfg[pi];
            r_pid_rule_t *                  rule = &snap->pid_rule[pi];

            rule->enabled       = cfg->enabled;
            rule->pv_source     = cfg->pv_source;
            rule->mode          = cfg->mode;
            rule->reverse       = cfg->reverse;
            rule->relay         = (cfg->relay < R_APP_RELAY_COUNT) ? cfg->relay : 0U;
            rule->setpoint      = pid_clamp_counts(cfg->setpoint);
            rule->kp            = cfg->kp;
            rule->ti_ms         = cfg->ti_ms;
            rule->td_ms         = cfg->td_ms;
            rule->sample_ms     = cfg->sample_ms;
            rule->period_ms     = cfg->period_ms;
            rule->out_mode      = cfg->out_mode;
            rule->relay_hi      = pid_clamp_counts(cfg->relay_hi);
            rule->relay_lo      = pid_clamp_counts(cfg->relay_lo);
            rule->manual        = cfg->manual;
            rule->manual_output = pid_clamp_counts(cfg->manual_output);
            /* Runtime state always restarts clean (velocity u(n-1) = 2000, as TP02 first run). */
            rule->autotune         = false;
            rule->state            = (uint8_t) R_PID_STATE_IDLE;
            rule->integral         = 0.0f;
            rule->prev_error       = 0.0f;
            rule->output           = 0.0f;
            rule->sample_accum_ms  = 0U;
            rule->window_accum_ms  = 0U;
            rule->auto_elapsed_ms  = 0U;
            rule->auto_y0          = 0;
            rule->auto_dead_ms     = 0;
            rule->pid_u_prev_i     = 2000;
            rule->pid_prev_e_i     = 0;
            rule->pid_e2_i         = 0;
            rule->relay_on         = false;
            rule->auto_rise_ms     = 0;
        }
    }
}

static void storage_program_from_snapshot(r_app_snapshot_t const * snap, r_app_storage_program_blob_t * blob)
{
    (void) memset(blob, 0, sizeof(*blob));
    (void) memcpy(blob->schedule, snap->schedule, sizeof(blob->schedule));
    blob->prog_count = (snap->prog_count <= R_APP_MAX_PROGRAMS) ? snap->prog_count : (uint8_t) R_APP_MAX_PROGRAMS;
    (void) memcpy(blob->prog, snap->prog, sizeof(blob->prog));
    (void) memcpy(blob->ai_rule, snap->ai_rule, sizeof(blob->ai_rule));
}

static void storage_program_to_snapshot(r_app_storage_program_blob_t const * blob, r_app_snapshot_t * snap)
{
    (void) memcpy(snap->schedule, blob->schedule, sizeof(snap->schedule));
    snap->prog_count = blob->prog_count;
    (void) memcpy(snap->prog, blob->prog, sizeof(snap->prog));
    (void) memcpy(snap->ai_rule, blob->ai_rule, sizeof(snap->ai_rule));
}

/***********************************************************************************************************************
 * Private functions: slot scan / status
 **********************************************************************************************************************/
static void storage_scan_group(uint32_t group)
{
    storage_group_state_t * g = &s_groups[group];
    uint32_t                i;

    for (i = 0U; i < R_APP_STORAGE_SLOT_COUNT; i++)
    {
        g->valid[i]    = false;
        g->slot_seq[i] = 0U;
    }
    g->active_slot = R_APP_STORAGE_SLOT_NONE;
    g->active_seq  = 0U;
    g->active_crc  = 0U;
    g->corrupt_seen = false;

    if (!s_flash_ready)
    {
        return;
    }

    for (i = 0U; i < R_APP_STORAGE_SLOT_COUNT; i++)
    {
        void * rec = storage_work_ptr(group);
        r_app_storage_header_t header;

        (void) memset(rec, 0, storage_group_record_size(group));
        if (!storage_read_record(group, (uint8_t) i, rec))
        {
            g->corrupt_seen = true;
            continue;
        }
        (void) memcpy(&header, rec, sizeof(header));
        if (storage_record_valid(group, rec))
        {
            g->valid[i]    = true;
            g->slot_seq[i] = header.seq;
            if ((R_APP_STORAGE_SLOT_NONE == g->active_slot) || (header.seq > g->active_seq))
            {
                g->active_slot = (uint8_t) i;
                g->active_seq  = header.seq;
                g->active_crc  = header.payload_crc;
            }
        }
        else if (R_APP_STORAGE_MAGIC == header.magic)
        {
            g->corrupt_seen = true;
        }
    }
}

static void storage_format_status(r_app_snapshot_t * snap, char * buf, size_t cap)
{
    int len = 0;

    buf[0] = '\0';
    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_PROGRAM].active_slot)
    {
        len = snprintf(buf, cap, "P:%c#%lu",
                       (0U == s_groups[STORAGE_GROUP_PROGRAM].active_slot) ? 'A' : 'B',
                       (unsigned long) s_groups[STORAGE_GROUP_PROGRAM].active_seq);
    }
    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_SETTINGS].active_slot)
    {
        if (len > 0)
        {
            (void) snprintf(&buf[len], cap - (size_t) len, " S:%c#%lu",
                            (0U == s_groups[STORAGE_GROUP_SETTINGS].active_slot) ? 'A' : 'B',
                            (unsigned long) s_groups[STORAGE_GROUP_SETTINGS].active_seq);
        }
        else
        {
            (void) snprintf(buf, cap, "S:%c#%lu",
                            (0U == s_groups[STORAGE_GROUP_SETTINGS].active_slot) ? 'A' : 'B',
                            (unsigned long) s_groups[STORAGE_GROUP_SETTINGS].active_seq);
        }
    }
    if ('\0' == buf[0])
    {
        (void) snprintf(buf, cap, "Flash ready - no config");
    }
    if (NULL != snap)
    {
        snap->prog_save_slot = s_groups[STORAGE_GROUP_PROGRAM].active_slot;
        snap->prog_save_seq  = s_groups[STORAGE_GROUP_PROGRAM].active_seq;
        snap->prog_save_crc  = s_groups[STORAGE_GROUP_PROGRAM].active_crc;
        snap->settings_save_slot = s_groups[STORAGE_GROUP_SETTINGS].active_slot;
        snap->settings_save_seq  = s_groups[STORAGE_GROUP_SETTINGS].active_seq;
        snap->settings_save_crc  = s_groups[STORAGE_GROUP_SETTINGS].active_crc;
        if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_PROGRAM].active_slot)
        {
            snap->save_slot = s_groups[STORAGE_GROUP_PROGRAM].active_slot;
            snap->save_seq  = s_groups[STORAGE_GROUP_PROGRAM].active_seq;
            snap->save_crc  = s_groups[STORAGE_GROUP_PROGRAM].active_crc;
        }
        else
        {
            snap->save_slot = s_groups[STORAGE_GROUP_SETTINGS].active_slot;
            snap->save_seq  = s_groups[STORAGE_GROUP_SETTINGS].active_seq;
            snap->save_crc  = s_groups[STORAGE_GROUP_SETTINGS].active_crc;
        }
    }
}

/***********************************************************************************************************************
 * Private functions: non-blocking save state machine
 **********************************************************************************************************************/
static r_app_storage_result_t storage_fail_job(r_app_snapshot_t * snap,
                                               r_app_storage_result_t result,
                                               char const * status,
                                               uint32_t * p_target)
{
    uint32_t const group = storage_group_slot_from_job(s_job.job);

    s_groups[group].valid[s_job.slot]    = false;
    s_groups[group].slot_seq[s_job.slot] = 0U;
    if (NULL != p_target)
    {
        *p_target = s_job.target;
    }
    s_job.active = false;
    s_job.phase  = STORAGE_PHASE_IDLE;

    if (NULL != snap)
    {
        snap->save_state = R_APP_SAVE_ERROR;
        storage_set_status(snap, R_APP_SAVE_ERROR, status);
    }
    APP_PRINT("[D2][STOR] save failed: %s (target=%lu)\r\n",
              status, (unsigned long) s_job.target);
    return result;
}

static bool storage_build_job_record(r_app_snapshot_t * snap, uint32_t target)
{
    uint32_t const group = (STORAGE_TARGET_PROGRAM == target) ? STORAGE_GROUP_PROGRAM : STORAGE_GROUP_SETTINGS;
    uint8_t  const slot  = storage_job_next_slot(group);
    uint32_t const next_seq = (0xFFFFFFFFUL == s_groups[group].active_seq) ? 1UL :
                              (s_groups[group].active_seq + 1UL);

    (void) memset(storage_work_ptr(group), 0, storage_group_record_size(group));
    if (STORAGE_TARGET_PROGRAM == target)
    {
        storage_program_from_snapshot(snap, &s_prog_work.blob);
        if (!R_APP_Storage_ValidateProgramBlob(&s_prog_work.blob))
        {
            snap->save_state = R_APP_SAVE_ERROR;
            storage_set_status(snap, R_APP_SAVE_ERROR, "Save invalid Program");
            return false;
        }
        s_job.payload_crc = R_APP_Storage_Crc32((uint8_t const *) &s_prog_work.blob,
                                                (uint32_t) sizeof(s_prog_work.blob));
        storage_fill_header(&s_prog_work.header, next_seq, (uint32_t) sizeof(s_prog_work.blob),
                            s_job.payload_crc, (uint16_t) R_APP_STORAGE_SCHEMA_VERSION);
        s_job.job = STORAGE_JOB_PROGRAM;
    }
    else
    {
        storage_settings_from_snapshot(snap, &s_set_work.blob);
        if (!R_APP_Storage_ValidateSettingsBlob(&s_set_work.blob))
        {
            snap->save_state = R_APP_SAVE_ERROR;
            storage_set_status(snap, R_APP_SAVE_ERROR, "Save invalid Settings");
            return false;
        }
        s_job.payload_crc = R_APP_Storage_Crc32((uint8_t const *) &s_set_work.blob,
                                                (uint32_t) sizeof(s_set_work.blob));
        storage_fill_header(&s_set_work.header, next_seq, (uint32_t) sizeof(s_set_work.blob),
                            s_job.payload_crc, (uint16_t) R_APP_STORAGE_SETTINGS_SCHEMA_VERSION);
        s_job.job = STORAGE_JOB_SETTINGS;
    }

    s_job.active          = true;
    s_job.phase           = STORAGE_PHASE_ERASE;
    s_job.target          = target;
    s_job.slot            = slot;
    s_job.seq             = next_seq;
    s_job.erase_offset    = storage_slot_offset(group, slot);
    s_job.erase_remaining = STORAGE_BLOCKS_FOR(storage_group_record_size(group));
    s_job.write_offset    = 0U;
    s_job.write_total     = storage_group_wire_size(group);

    /* Inactive slot becomes invalid as soon as erase begins; old active slot stays intact. */
    s_groups[group].valid[slot]    = false;
    s_groups[group].slot_seq[slot] = 0U;

    snap->save_state = R_APP_SAVE_PENDING;
    storage_set_status(snap, R_APP_SAVE_PENDING,
                       (STORAGE_TARGET_PROGRAM == target) ? "Saving Program..." : "Saving Settings...");
    APP_PRINT("[D2][STOR] save start: %s slot=%c seq=%lu crc=0x%08lX\r\n",
              (STORAGE_TARGET_PROGRAM == target) ? "Program" : "Settings",
              (0U == slot) ? 'A' : 'B',
              (unsigned long) next_seq,
              (unsigned long) s_job.payload_crc);
    return true;
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/
/*******************************************************************************************************************//**
 * @brief Computes CRC-32 (IEEE 802.3) over data.
 **********************************************************************************************************************/

uint32_t R_APP_Storage_Crc32(uint8_t const * data, uint32_t length)
{
    /* Bitwise-equivalent ARM assembly core (CRC-32/ISO-HDLC, poly 0xEDB88320). */
    return storage_crc32_asm(data, length);
}

/*******************************************************************************************************************//**
 * @brief Validates a program blob fields and ranges (no flash access).
 **********************************************************************************************************************/

bool R_APP_Storage_ValidateProgramBlob(r_app_storage_program_blob_t const * blob)
{
    uint32_t i;

    if (NULL == blob)
    {
        return false;
    }
    if (blob->prog_count > R_APP_MAX_PROGRAMS)
    {
        return false;
    }
    for (i = 0U; i < (uint32_t) blob->prog_count; i++)
    {
        if ((blob->prog[i].name[0] == '\0') || (blob->prog[i].state > PGM_ERROR))
        {
            return false;
        }
    }
    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        r_ai_rule_t const * r = &blob->ai_rule[i];

        if ((r->relay >= R_APP_RELAY_COUNT) ||
            (0U == r->min_count) || (r->min_count > R_APP_AI_RULE_MIN_COUNT_MAX) ||
            (0U == r->pulse_ms) || (r->pulse_ms > R_APP_AI_RULE_PULSE_MAX_MS) ||
            (r->action > R_AI_RULE_ACTION_PULSE) ||
            (r->compare_op >= (uint8_t) R_RULE_CMP_COUNT) ||
            (0U != (r->and_mask & (uint16_t) 0xF000U)))
        {
            return false;
        }
    }
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        uint32_t slot;

        for (slot = 0U; slot < R_APP_MAX_SCHEDULES; slot++)
        {
            r_schedule_t const * sc = &blob->schedule[i][slot];

            if ((sc->on_h > 23U) || (sc->off_h > 23U) || (sc->on_m > 59U) || (sc->off_m > 59U))
            {
                return false;
            }
        }
    }
    return true;
}

/*******************************************************************************************************************//**
 * @brief Validates a settings blob fields and ranges (no flash access).
 **********************************************************************************************************************/

bool R_APP_Storage_ValidateSettingsBlob(r_app_storage_settings_blob_t const * blob)
{
    uint32_t i;

    if ((NULL == blob) || (blob->device_name[0] == '\0'))
    {
        return false;
    }
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        if (blob->relay_name[i][0] == '\0')
        {
            return false;
        }
        if ((0U == blob->relay_pulse_ms[i]) || (blob->relay_pulse_ms[i] > R_APP_AI_RULE_PULSE_MAX_MS))
        {
            return false;
        }
    }
    for (i = 0U; i < R_APP_MAX_PID_RULES; i++)
    {
        if ((blob->pid_cfg[i].mode > 2U) || (blob->pid_cfg[i].pv_source > 2U) ||
            (blob->pid_cfg[i].out_mode > 1U))
        {
            return false;
        }
    }
    return true;
}

/*******************************************************************************************************************//**
 * @brief Opens Data Flash, scans the A/B slots and publishes storage status into the snapshot.
 **********************************************************************************************************************/

void R_APP_Storage_Init(r_app_snapshot_t * snap)
{
    s_flash_ready = R_STORAGE_FLASH_Open();
    (void) memset(&s_job, 0, sizeof(s_job));

    if (NULL != snap)
    {
        snap->storage_mock = false;
        if (!s_flash_ready)
        {
            snap->storage_ready     = false;
            snap->save_state        = R_APP_SAVE_ERROR;
            snap->save_slot         = R_APP_STORAGE_SLOT_NONE;
            snap->save_seq          = 0U;
            snap->save_crc          = 0U;
            snap->prog_save_slot    = R_APP_STORAGE_SLOT_NONE;
            snap->settings_save_slot = R_APP_STORAGE_SLOT_NONE;
            storage_set_status(snap, R_APP_SAVE_ERROR, "Flash init failed");
            APP_PRINT("[D2][STOR] init failed: Data Flash backend unavailable\r\n");
            return;
        }
        snap->storage_ready = true;
    }
    if (!s_flash_ready)
    {
        return;
    }

    storage_scan_group(STORAGE_GROUP_PROGRAM);
    storage_scan_group(STORAGE_GROUP_SETTINGS);

    if (NULL != snap)
    {
        snap->save_state = R_APP_SAVE_IDLE;
        storage_format_status(snap, snap->save_status, sizeof(snap->save_status));
    }
    APP_PRINT("[D2][STOR] init: Program=%s#%lu Settings=%s#%lu status=%s\r\n",
              (R_APP_STORAGE_SLOT_NONE == s_groups[STORAGE_GROUP_PROGRAM].active_slot) ? "-" :
              ((0U == s_groups[STORAGE_GROUP_PROGRAM].active_slot) ? "A" : "B"),
              (unsigned long) s_groups[STORAGE_GROUP_PROGRAM].active_seq,
              (R_APP_STORAGE_SLOT_NONE == s_groups[STORAGE_GROUP_SETTINGS].active_slot) ? "-" :
              ((0U == s_groups[STORAGE_GROUP_SETTINGS].active_slot) ? "A" : "B"),
              (unsigned long) s_groups[STORAGE_GROUP_SETTINGS].active_seq,
              (NULL != snap) ? snap->save_status : "-");
}

/*******************************************************************************************************************//**
 * @brief Starts a non-blocking save job for the target record group.
 **********************************************************************************************************************/

r_app_storage_result_t R_APP_Storage_StartSave(r_app_snapshot_t * snap, uint32_t target)
{
    if ((NULL == snap) || (!snap->storage_ready) || (!s_flash_ready))
    {
        return R_APP_STORAGE_IO_ERROR;
    }
    if (s_job.active)
    {
        return R_APP_STORAGE_BUSY;
    }
    if ((STORAGE_TARGET_PROGRAM != target) && (STORAGE_TARGET_SETTINGS != target))
    {
        return R_APP_STORAGE_INVALID;
    }
    if (!storage_build_job_record(snap, target))
    {
        return R_APP_STORAGE_INVALID;
    }
    return R_APP_STORAGE_OK;
}

/*******************************************************************************************************************//**
 * @brief Advances the active save job by one block (erase/write/verify).
 **********************************************************************************************************************/

r_app_storage_result_t R_APP_Storage_Process(r_app_snapshot_t * snap, uint32_t * p_target)
{
    uint32_t const group = storage_group_slot_from_job(s_job.job);
    uint8_t  const * rec;

    if (!s_job.active)
    {
        return R_APP_STORAGE_IDLE;
    }

    rec = (uint8_t const *) storage_work_ptr(group);

    switch (s_job.phase)
    {
        case STORAGE_PHASE_ERASE:
        {
            if (!R_STORAGE_FLASH_EraseBlock(s_job.erase_offset))
            {
                return storage_fail_job(snap, R_APP_STORAGE_IO_ERROR, "Save failed: erase error", p_target);
            }
            s_job.erase_offset += R_STORAGE_FLASH_BLOCK_SIZE;
            s_job.erase_remaining--;
            if (0U == s_job.erase_remaining)
            {
                s_job.phase        = STORAGE_PHASE_WRITE;
                s_job.write_offset = 0U;
            }
            return R_APP_STORAGE_BUSY;
        }

        case STORAGE_PHASE_WRITE:
        {
            uint32_t const remaining = s_job.write_total - s_job.write_offset;
            uint32_t const chunk = (remaining > R_STORAGE_FLASH_BLOCK_SIZE) ?
                                   R_STORAGE_FLASH_BLOCK_SIZE : remaining;
            uint32_t const offset = storage_slot_offset(group, s_job.slot) + s_job.write_offset;

            if (!R_STORAGE_FLASH_WriteChunk(offset, &rec[s_job.write_offset], chunk))
            {
                return storage_fail_job(snap, R_APP_STORAGE_IO_ERROR, "Save failed: write error", p_target);
            }
            s_job.write_offset += chunk;
            if (s_job.write_offset >= s_job.write_total)
            {
                s_job.phase = STORAGE_PHASE_VERIFY;
            }
            return R_APP_STORAGE_BUSY;
        }

        case STORAGE_PHASE_VERIFY:
        default:
        {
            void *   verify = storage_verify_ptr(group);
            uint32_t const rec_len = storage_group_record_size(group);
            bool     ok;

            (void) memset(verify, 0, rec_len);
            ok = storage_read_record(group, s_job.slot, verify);
            if (ok)
            {
                r_app_storage_header_t const * verify_h = (r_app_storage_header_t const *) verify;
                ok = storage_record_valid(group, verify) &&
                     (verify_h->seq == s_job.seq) &&
                     (verify_h->payload_crc == s_job.payload_crc) &&
                     (0 == memcmp(verify, rec, (size_t) rec_len));
            }
            if (!ok)
            {
                return storage_fail_job(snap, R_APP_STORAGE_INVALID, "Save failed: verify error", p_target);
            }

            s_groups[group].valid[s_job.slot]    = true;
            s_groups[group].slot_seq[s_job.slot] = s_job.seq;
            s_groups[group].active_slot          = s_job.slot;
            s_groups[group].active_seq           = s_job.seq;
            s_groups[group].active_crc           = s_job.payload_crc;

            if (NULL != p_target)
            {
                *p_target = s_job.target;
            }
            if (NULL != snap)
            {
                snap->prog_save_slot     = s_groups[STORAGE_GROUP_PROGRAM].active_slot;
                snap->prog_save_seq      = s_groups[STORAGE_GROUP_PROGRAM].active_seq;
                snap->prog_save_crc      = s_groups[STORAGE_GROUP_PROGRAM].active_crc;
                snap->settings_save_slot = s_groups[STORAGE_GROUP_SETTINGS].active_slot;
                snap->settings_save_seq  = s_groups[STORAGE_GROUP_SETTINGS].active_seq;
                snap->settings_save_crc  = s_groups[STORAGE_GROUP_SETTINGS].active_crc;
                snap->save_slot          = s_job.slot;
                snap->save_seq           = s_job.seq;
                snap->save_crc           = s_job.payload_crc;
                snap->save_state         = R_APP_SAVE_OK;
                storage_set_status(snap, R_APP_SAVE_OK,
                                   (STORAGE_TARGET_PROGRAM == s_job.target) ?
                                   ((0U == s_job.slot) ? "Saved Program slot A" : "Saved Program slot B") :
                                   ((0U == s_job.slot) ? "Saved Settings slot A" : "Saved Settings slot B"));
            }
            APP_PRINT("[D2][STOR] save ok: %s slot=%c seq=%lu crc=0x%08lX\r\n",
                      (STORAGE_TARGET_PROGRAM == s_job.target) ? "Program" : "Settings",
                      (0U == s_job.slot) ? 'A' : 'B',
                      (unsigned long) s_job.seq,
                      (unsigned long) s_job.payload_crc);
            s_job.active = false;
            s_job.phase  = STORAGE_PHASE_IDLE;
            return R_APP_STORAGE_OK;
        }
    }
}

/*******************************************************************************************************************//**
 * @brief Returns true while a save job is active.
 **********************************************************************************************************************/

bool R_APP_Storage_IsBusy(void)
{
    return s_job.active;
}

/*******************************************************************************************************************//**
 * @brief Loads the highest valid Program/Settings records into the snapshot.
 **********************************************************************************************************************/

r_app_storage_result_t R_APP_Storage_Load(r_app_snapshot_t * snap)
{
    bool loaded_any = false;
    char status[32];

    if ((NULL == snap) || (!snap->storage_ready) || (!s_flash_ready))
    {
        return R_APP_STORAGE_IO_ERROR;
    }
    if (s_job.active)
    {
        return R_APP_STORAGE_BUSY;
    }

    storage_scan_group(STORAGE_GROUP_PROGRAM);
    storage_scan_group(STORAGE_GROUP_SETTINGS);

    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_SETTINGS].active_slot)
    {
        uint8_t const slot = s_groups[STORAGE_GROUP_SETTINGS].active_slot;

        (void) memset(&s_set_work, 0, sizeof(s_set_work));
        if (storage_read_record(STORAGE_GROUP_SETTINGS, slot, &s_set_work) &&
            storage_settings_record_valid(&s_set_work))
        {
            storage_settings_to_snapshot(&s_set_work.blob, snap);
            loaded_any = true;
        }
    }
    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_PROGRAM].active_slot)
    {
        uint8_t const slot = s_groups[STORAGE_GROUP_PROGRAM].active_slot;

        (void) memset(&s_prog_work, 0, sizeof(s_prog_work));
        if (storage_read_record(STORAGE_GROUP_PROGRAM, slot, &s_prog_work) &&
            storage_program_record_valid(&s_prog_work))
        {
            storage_program_to_snapshot(&s_prog_work.blob, snap);
            loaded_any = true;
        }
    }

    if (!loaded_any)
    {
        bool const corrupt = s_groups[STORAGE_GROUP_PROGRAM].corrupt_seen ||
                             s_groups[STORAGE_GROUP_SETTINGS].corrupt_seen;
        snap->save_state = R_APP_SAVE_ERROR;
        storage_set_status(snap, R_APP_SAVE_ERROR, corrupt ? "Stored config corrupt" : "No saved config");
        APP_PRINT("[D2][STOR] load: no valid record (corrupt=%u)\r\n", (unsigned int) corrupt);
        return corrupt ? R_APP_STORAGE_INVALID : R_APP_STORAGE_EMPTY;
    }

    (void) snprintf(status, sizeof(status), "Loaded");
    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_PROGRAM].active_slot)
    {
        size_t const pos = strlen(status);
        (void) snprintf(&status[pos], sizeof(status) - pos, " P:%c",
                        (0U == s_groups[STORAGE_GROUP_PROGRAM].active_slot) ? 'A' : 'B');
    }
    if (R_APP_STORAGE_SLOT_NONE != s_groups[STORAGE_GROUP_SETTINGS].active_slot)
    {
        size_t const pos = strlen(status);
        (void) snprintf(&status[pos], sizeof(status) - pos, " S:%c",
                        (0U == s_groups[STORAGE_GROUP_SETTINGS].active_slot) ? 'A' : 'B');
    }
    snap->save_state = R_APP_SAVE_OK;
    storage_set_status(snap, R_APP_SAVE_OK, status);
    storage_format_status(snap, status, sizeof(status)); /* publish group slot/seq/crc fields */
    APP_PRINT("[D2][STOR] load ok: %s\r\n", snap->save_status);
    return R_APP_STORAGE_OK;
}

/*******************************************************************************************************************//**
 * @brief Boot-time restore of saved records (compiled defaults when none is valid).
 **********************************************************************************************************************/

r_app_storage_result_t R_APP_Storage_BootLoad(r_app_snapshot_t * snap)
{
    r_app_storage_result_t res;

    if ((NULL == snap) || (!snap->storage_ready))
    {
        return R_APP_STORAGE_IO_ERROR;
    }
    res = R_APP_Storage_Load(snap);
    if (R_APP_STORAGE_EMPTY == res)
    {
        snap->save_state = R_APP_SAVE_IDLE;
        storage_set_status(snap, R_APP_SAVE_IDLE, "Flash ready - no config");
    }
    return res;
}

/*******************************************************************************************************************//**
 * @brief Erases all Program/Settings slots (both groups, A and B).
 **********************************************************************************************************************/

r_app_storage_result_t R_APP_Storage_FactoryClear(r_app_snapshot_t * snap)
{
    if ((!s_flash_ready) || (!R_STORAGE_FLASH_IsReady()))
    {
        return R_APP_STORAGE_IO_ERROR;
    }
    s_job.active = false;
    s_job.phase  = STORAGE_PHASE_IDLE;

    if ((!R_STORAGE_FLASH_Erase(R_APP_STORAGE_PROGRAM_SLOT_A_OFFSET, R_APP_STORAGE_PROGRAM_SLOT_SIZE)) ||
        (!R_STORAGE_FLASH_Erase(R_APP_STORAGE_PROGRAM_SLOT_B_OFFSET, R_APP_STORAGE_PROGRAM_SLOT_SIZE)) ||
        (!R_STORAGE_FLASH_Erase(R_APP_STORAGE_SETTINGS_SLOT_A_OFFSET, R_APP_STORAGE_SETTINGS_SLOT_SIZE)) ||
        (!R_STORAGE_FLASH_Erase(R_APP_STORAGE_SETTINGS_SLOT_B_OFFSET, R_APP_STORAGE_SETTINGS_SLOT_SIZE)))
    {
        if (NULL != snap)
        {
            snap->save_state = R_APP_SAVE_ERROR;
            storage_set_status(snap, R_APP_SAVE_ERROR, "Factory clear failed");
        }
        APP_PRINT("[D2][STOR] factory clear failed: flash erase error\r\n");
        return R_APP_STORAGE_IO_ERROR;
    }

    (void) memset(s_groups, 0, sizeof(s_groups));
    for (uint32_t i = 0U; i < STORAGE_GROUP_COUNT; i++)
    {
        s_groups[i].active_slot = R_APP_STORAGE_SLOT_NONE;
    }
    if (NULL != snap)
    {
        snap->prog_save_slot     = R_APP_STORAGE_SLOT_NONE;
        snap->prog_save_seq      = 0U;
        snap->prog_save_crc      = 0U;
        snap->settings_save_slot = R_APP_STORAGE_SLOT_NONE;
        snap->settings_save_seq  = 0U;
        snap->settings_save_crc  = 0U;
        snap->save_slot          = R_APP_STORAGE_SLOT_NONE;
        snap->save_seq           = 0U;
        snap->save_crc           = 0U;
        snap->save_state         = R_APP_SAVE_IDLE;
        storage_set_status(snap, R_APP_SAVE_IDLE, "Storage cleared");
    }
    APP_PRINT("[D2][STOR] factory clear: Program/Settings A/B slots erased\r\n");
    return R_APP_STORAGE_OK;
}
