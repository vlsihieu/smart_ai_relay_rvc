/*******************************************************************************************************************//**
 * @file r_app_engine.h
 * @brief Application logic behind the UI: relay arbitration, programs, weekly schedules and AI-program coupling.
 *
 * @details
 *  - The engine owns the relay arbiter (priority: SAFETY > MANUAL > RULE > SCHEDULE). A manual ON latches the channel
 *    until the user turns it OFF; a manual OFF while a program / schedule still requests the channel is kept as an
 *    override only for as long as that automatic request lasts (it is released when the program stops or the
 *    schedule window ends).
 *  - SAFETY mode (R_APP_Engine_SafetySet) forces every channel to its configured safe state (relay_safe_mask), clears
 *    manual latches and stops the running program. Releasing it hands control back to MANUAL / RULE / SCHEDULE.
 *    The same safe-state mask is written by the runtime before a restart / factory reset.
 *  - R_APP_Engine_RelayPulse energises a channel that is currently OFF through R_RELAY_SVC_PulseChannel(); the relay
 *    service auto-releases it in R_RELAY_SVC_Process() without involving the arbiter mask.
 *  - The effective mask is written to R_RELAY_SVC with a minimal update_mask; the runtime reads the physical output
 *    state back from R_RELAY_SVC_Process().
 *  - Programs and weekly schedules live in RAM inside r_app_snapshot_t (Flash persistence is phase 6).
 *  - All functions run in the main-loop context (runtime command handler / 5 ms tick), never inside an LVGL callback.
 **********************************************************************************************************************/

#ifndef R_APP_ENGINE_H_
#define R_APP_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>
#include "r_app_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** Fields of one weekly schedule slot, used by R_APP_Engine_ScheduleSet(). */
typedef enum e_r_app_sched_field
{
    R_APP_SCHED_FIELD_DAYS = 0, /**< days_mask (bit0 = Monday .. bit6 = Sunday). */
    R_APP_SCHED_FIELD_ON_H,     /**< ON hour   [0..23]. */
    R_APP_SCHED_FIELD_ON_M,     /**< ON minute [0..59]. */
    R_APP_SCHED_FIELD_OFF_H,    /**< OFF hour   [0..23]. */
    R_APP_SCHED_FIELD_OFF_M,    /**< OFF minute [0..59]. */
    R_APP_SCHED_FIELD_ENABLED,  /**< 0 = disabled, non-zero = enabled. */
    R_APP_SCHED_FIELD_COUNT
} r_app_sched_field_t;

/** Fields of one editable PLC/AI rule, used by R_APP_Engine_AiRuleSetField(). */
typedef enum e_r_app_ai_rule_field
{
    R_APP_AI_RULE_FIELD_ENABLED = 0, /**< 0 = disabled, non-zero = enabled. */
    R_APP_AI_RULE_FIELD_MATCH_ID,    /**< AI ID/ANY or R_APP_RULE_TARGET_* selector. */
    R_APP_AI_RULE_FIELD_MIN_COUNT,   /**< Required matching detections / counter threshold [1..32]. */
    R_APP_AI_RULE_FIELD_RELAY,       /**< Relay channel 0..7. */
    R_APP_AI_RULE_FIELD_ACTION,      /**< 0 = follow, 1 = pulse on rising edge. */
    R_APP_AI_RULE_FIELD_PULSE_MS,    /**< Pulse duration / timer window in ms. */
    R_APP_AI_RULE_FIELD_COMPARE_OP,  /**< r_rule_cmp_t comparator (D1-PLC-002). */
    R_APP_AI_RULE_FIELD_COMPARE_VALUE, /**< Comparator threshold [0..255]. */
    R_APP_AI_RULE_FIELD_RETENTIVE,   /**< Retentive timer/counter mode flag. */
    R_APP_AI_RULE_FIELD_AND_MASK,    /**< 12-bit AND input mask (bit0=X1..bit11=X12). */
    R_APP_AI_RULE_FIELD_COUNT
} r_app_ai_rule_field_t;

/** Result of a user/engine operation. */
typedef enum e_r_app_op_result
{
    R_APP_OP_OK = 0,     /**< Operation completed. */
    R_APP_OP_INVALID,    /**< Invalid index / state (e.g. stop a program that is not running). */
    R_APP_OP_DISABLED,   /**< Program is disabled. */
    R_APP_OP_AI_OFFLINE, /**< Program needs the AI module and the AI module is not connected. */
    R_APP_OP_HW_FAIL     /**< Relay service rejected the new output mask. */
} r_app_op_result_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

void              R_APP_Engine_Init(r_app_snapshot_t * snap);
void              R_APP_Engine_Tick(r_app_snapshot_t * snap, bool clock_changed, uint32_t elapsed_ms);

r_app_op_result_t R_APP_Engine_RelayManual(r_app_snapshot_t * snap, uint8_t channel, bool on);
r_app_op_result_t R_APP_Engine_RelayPulse(r_app_snapshot_t * snap, uint8_t channel, uint32_t duration_ms);
r_app_op_result_t R_APP_Engine_RelaySafeSet(r_app_snapshot_t * snap, uint8_t channel, bool safe_on);
r_app_op_result_t R_APP_Engine_SafetySet(r_app_snapshot_t * snap, bool active);

r_app_op_result_t R_APP_Engine_ProgramStart(r_app_snapshot_t * snap, uint8_t index, bool ai_ready);
r_app_op_result_t R_APP_Engine_ProgramStop(r_app_snapshot_t * snap, uint8_t index, char const * reason);
void              R_APP_Engine_ProgramToggleEnable(r_app_snapshot_t * snap, uint8_t index);
void              R_APP_Engine_StopAiPrograms(r_app_snapshot_t * snap, char const * reason);

void              R_APP_Engine_ScheduleSet(r_app_snapshot_t * snap,
                                           uint8_t relay,
                                           uint8_t slot,
                                           r_app_sched_field_t field,
                                           uint8_t value);

/** Update one field of an editable AI/PLC rule and re-evaluate rules on the next engine tick. */
void              R_APP_Engine_AiRuleSetField(r_app_snapshot_t * snap,
                                              uint8_t rule_index,
                                              r_app_ai_rule_field_t field,
                                              uint32_t value);

/** D1-PLC-002: clear rule runtime timer/counter/edge state after loading a stored config (keeps snapshot rules). */
void              R_APP_Engine_RuleRuntimeReset(void);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_ENGINE_H_ */
