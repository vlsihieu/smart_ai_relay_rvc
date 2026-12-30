/*******************************************************************************************************************//**
 * @file r_app_engine.c
 * @brief Relay arbitration, program control and weekly schedule evaluation for the Smart AI Relay application.
 *
 * @details
 *  Relay request masks per source (priority order, lowest value wins):
 *    0. R_SRC_SAFETY   - safe mode / fault: every channel is forced to its configured safe state
 *                        (snapshot.relay_safe_mask) while safety_active is true.
 *    1. R_SRC_MANUAL   - Relay Control screen / Relay Details (latched until released by the user).
 *    2. R_SRC_RULE     - Running program OR active AI rule condition (OR-ed together).
 *    3. R_SRC_SCHEDULE - Weekly schedule window evaluated once per minute from the DS1307 clock.
 *  Pulses bypass the arbiter mask (only allowed on an OFF channel outside safe mode) and are timed by
 *  R_RELAY_SVC_Process().
 *  Programs and schedules are stored in RAM only; Flash persistence is planned for phase 6.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "r_app_engine.h"
#include "r_app_genie.h"
#include "r_app_pid_asm.h"

/* The assembly core (pid_evaluate_core) accesses r_pid_rule_t by hardcoded field offsets;
 * these asserts fail the build loudly if the model layout ever drifts from the .S contract. */
_Static_assert(offsetof(r_pid_rule_t, enabled) == 0U, "pid asm offset: enabled");
_Static_assert(offsetof(r_pid_rule_t, pv_source) == 1U, "pid asm offset: pv_source");
_Static_assert(offsetof(r_pid_rule_t, mode) == 2U, "pid asm offset: mode");
_Static_assert(offsetof(r_pid_rule_t, reverse) == 3U, "pid asm offset: reverse");
_Static_assert(offsetof(r_pid_rule_t, relay) == 4U, "pid asm offset: relay");
_Static_assert(offsetof(r_pid_rule_t, setpoint) == 8U, "pid asm offset: setpoint");
_Static_assert(offsetof(r_pid_rule_t, kp) == 12U, "pid asm offset: kp");
_Static_assert(offsetof(r_pid_rule_t, ti_ms) == 16U, "pid asm offset: ti_ms");
_Static_assert(offsetof(r_pid_rule_t, td_ms) == 20U, "pid asm offset: td_ms");
_Static_assert(offsetof(r_pid_rule_t, sample_ms) == 24U, "pid asm offset: sample_ms");
_Static_assert(offsetof(r_pid_rule_t, period_ms) == 28U, "pid asm offset: period_ms");
_Static_assert(offsetof(r_pid_rule_t, autotune) == 32U, "pid asm offset: autotune");
_Static_assert(offsetof(r_pid_rule_t, state) == 33U, "pid asm offset: state");
_Static_assert(offsetof(r_pid_rule_t, integral) == 36U, "pid asm offset: integral");
_Static_assert(offsetof(r_pid_rule_t, prev_error) == 40U, "pid asm offset: prev_error");
_Static_assert(offsetof(r_pid_rule_t, output) == 44U, "pid asm offset: output");
_Static_assert(offsetof(r_pid_rule_t, sample_accum_ms) == 48U, "pid asm offset: sample_accum_ms");
_Static_assert(offsetof(r_pid_rule_t, window_accum_ms) == 52U, "pid_accum offset: window_accum_ms");
_Static_assert(offsetof(r_pid_rule_t, auto_elapsed_ms) == 56U, "pid asm offset: auto_elapsed_ms");
_Static_assert(offsetof(r_pid_rule_t, auto_y0) == 60U, "pid asm offset: auto_y0");
_Static_assert(offsetof(r_pid_rule_t, auto_dead_ms) == 64U, "pid asm offset: auto_dead_ms");
_Static_assert(offsetof(r_pid_rule_t, pid_u_prev_i) == 68U, "pid asm offset: pid_u_prev_i");
_Static_assert(offsetof(r_pid_rule_t, pid_prev_e_i) == 72U, "pid asm offset: pid_prev_e_i");
_Static_assert(offsetof(r_pid_rule_t, pid_e2_i) == 76U, "pid asm offset: pid_e2_i");
_Static_assert(offsetof(r_pid_rule_t, out_mode) == 80U, "pid asm offset: out_mode");
_Static_assert(offsetof(r_pid_rule_t, relay_hi) == 84U, "pid asm offset: relay_hi");
_Static_assert(offsetof(r_pid_rule_t, relay_lo) == 88U, "pid asm offset: relay_lo");
_Static_assert(offsetof(r_pid_rule_t, manual) == 92U, "pid asm offset: manual");
_Static_assert(offsetof(r_pid_rule_t, manual_output) == 96U, "pid asm offset: manual_output");
_Static_assert(offsetof(r_pid_rule_t, relay_on) == 100U, "pid asm offset: relay_on");
_Static_assert(offsetof(r_pid_rule_t, auto_rise_ms) == 104U, "pid asm offset: auto_rise_ms");
_Static_assert(sizeof(r_pid_rule_t) == 108U, "pid asm offset: sizeof(r_pid_rule_t)");
_Static_assert((int) R_PID_STATE_AUTO_WAIT5 == 1, "pid asm state value: WAIT5");
_Static_assert((int) R_PID_STATE_AUTO_WAIT50 == 2, "pid asm state value: WAIT50");
_Static_assert(offsetof(r_app_snapshot_t, ai_count) == 4724U, "pid asm offset: snap.ai_count");
_Static_assert(offsetof(r_app_snapshot_t, ai) == 3108U, "pid asm offset: snap.ai");
_Static_assert(offsetof(r_ai_info_t, product_count) == 400U, "pid asm offset: ai.product_count");
#include "r_app_selftest.h"
#include "r_relay_service.h"
#include "common_utils.h"
#include "bsp_api.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

static uint8_t s_req[R_SRC_COUNT];        /**< Requested ON masks per automatic source (RULE, SCHEDULE). */
static uint8_t s_prog_mask;               /**< Relays requested ON by the running program. */
static uint8_t s_ai_rule_mask;            /**< Relays requested ON by active AI follow rules. */
static uint8_t s_pid_relay_mask;          /**< Relays requested ON by PID rules (time-proportion duty). */
static uint8_t s_ladder_relay_mask;       /**< Relays requested ON by GENIE ladder Q outputs. */
static bool    s_ladder_m[15U];           /**< Ladder auxiliary M coil states (M1..MF), engine-owned scan state. */
static uint8_t s_ai_rule_cond;            /**< Bit n = AI rule n condition was true on the previous tick. */
static uint8_t s_manual_on;               /**< Channels latched ON by the user (manual request). */
static uint8_t s_manual_off;              /**< Channels forced OFF by the user while an automatic source requests them. */
static uint8_t s_applied_mask;            /**< Last mask successfully written to R_RELAY_SVC. */
static bool    s_applied_valid;           /**< False until the first successful R_RELAY_SVC_SetMask(). */
static uint8_t s_sched_mask;              /**< Schedule-derived ON mask currently applied. */
static bool    s_safety_active;           /**< SAFETY mode forcing relay_safe_mask on every channel. */
static bool    s_prev_safety_active;      /**< Safety state at the last successful engine_apply() (forces full update). */
static bool    s_apply_pending;           /**< Last relay mask write failed; retry on the next tick. */
static uint32_t s_rule_timer_phase[R_APP_MAX_AI_RULES]; /**< Phase (ms) inside timer rule period. */
static uint8_t  s_rule_counter[R_APP_MAX_AI_RULES];     /**< Edge counter state for counter rules. */
static bool     s_ret_dirty;        /**< Retentive timer/counter state changed and needs backup-store write. */
static bool     s_ret_immediate;    /**< Counter/formula change: persist at end of current tick. */
static uint32_t s_ret_save_accum_ms;/**< Throttle accumulator for retentive timer writes. */
static r_src_t s_last_src[R_APP_RELAY_COUNT]; /**< Last non-safety controlling source per channel (display when idle). */

/* Retentive battery-backup store (RA6M5 VBTBKR, powered by VBATT/CR2032): layout 52 bytes. */
#define R_APP_RET_MAGIC          (0x31525452UL) /* 'RTR1' */
#define R_APP_RET_VERSION        (1U)
#define R_APP_RET_BUF_SIZE       (52U)
#define R_APP_RET_OFF_MAGIC      (0U)
#define R_APP_RET_OFF_VERSION    (4U)
#define R_APP_RET_OFF_COUNTERS   (8U)
#define R_APP_RET_OFF_TIMERS     (16U)
#define R_APP_RET_OFF_CHECKSUM   (48U)
#define R_APP_RET_SAVE_PERIOD_MS (100U)

static uint32_t const s_rule_timer_periods[R_APP_RULE_TIMER_COUNT] =
{
    1000U, 2000U, 5000U, 10000U, 30000U, 60000U
};

static char const * const s_day_names[7] =
{
    "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"
};

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void engine_copy_str(char * dst, size_t cap, char const * src)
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

static void engine_format_clock(r_app_snapshot_t const * snap, char * buf, size_t cap)
{
    if (!snap->rtc_valid)
    {
        engine_copy_str(buf, cap, "--:--");
        return;
    }

    (void) snprintf(buf, cap, "%02u:%02u", (unsigned int) snap->hour, (unsigned int) snap->minute);
}

static void engine_format_pulse(uint32_t duration_ms, char * buf, size_t cap)
{
    if ((duration_ms >= 1000U) && (0U == (duration_ms % 1000U)))
    {
        (void) snprintf(buf, cap, "%u s", (unsigned int) (duration_ms / 1000U));
    }
    else
    {
        (void) snprintf(buf, cap, "%u ms", (unsigned int) duration_ms);
    }
}

static void engine_record_event(r_app_snapshot_t * snap, char const * text)
{
    char clock_buf[8];

    engine_format_clock(snap, clock_buf, sizeof(clock_buf));
    engine_copy_str(snap->last_event, sizeof(snap->last_event), text);
    engine_copy_str(snap->last_event_time, sizeof(snap->last_event_time), clock_buf);
}

static bool engine_apply(r_app_snapshot_t * snap);
static void engine_note_relay(r_app_snapshot_t * snap, uint8_t channel, bool on, char const * prefix);

/* Keep the combined RULE request in sync with the running program and active AI follow rules. */
static uint32_t engine_ret_checksum(uint8_t const * data, uint32_t length)
{
    uint32_t h = 2166136261UL;
    uint32_t i;

    for (i = 0U; i < length; i++)
    {
        h ^= (uint32_t) data[i];
        h *= 16777619UL;
    }
    return h;
}

static void engine_ret_enable(void)
{
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_OM_LPC_BATT);
    R_SYSTEM->VBTBER_b.VBAE = 1U;
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_OM_LPC_BATT);
}

static void engine_ret_put_u32(uint8_t * dst, uint32_t v)
{
    dst[0] = (uint8_t) (v & 0xFFUL);
    dst[1] = (uint8_t) ((v >> 8U) & 0xFFUL);
    dst[2] = (uint8_t) ((v >> 16U) & 0xFFUL);
    dst[3] = (uint8_t) ((v >> 24U) & 0xFFUL);
}

static uint32_t engine_ret_get_u32(uint8_t const * src)
{
    return (uint32_t) src[0] | ((uint32_t) src[1] << 8U) |
           ((uint32_t) src[2] << 16U) | ((uint32_t) src[3] << 24U);
}

static void engine_ret_save(void)
{
    uint8_t  buf[R_APP_RET_BUF_SIZE];
    uint32_t i;
    uint32_t sum;

    engine_ret_enable();
    (void) memset(buf, 0, sizeof(buf));
    engine_ret_put_u32(&buf[R_APP_RET_OFF_MAGIC], R_APP_RET_MAGIC);
    buf[R_APP_RET_OFF_VERSION] = (uint8_t) R_APP_RET_VERSION;
    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        buf[R_APP_RET_OFF_COUNTERS + i] = s_rule_counter[i];
        engine_ret_put_u32(&buf[R_APP_RET_OFF_TIMERS + (i * 4U)], s_rule_timer_phase[i]);
    }
    sum = engine_ret_checksum(buf, R_APP_RET_OFF_CHECKSUM);
    engine_ret_put_u32(&buf[R_APP_RET_OFF_CHECKSUM], sum);

    /* Invalidate magic first, write payload/checksum, commit magic last to reduce torn-write risk. */
    for (i = 0U; i < R_APP_RET_BUF_SIZE; i++)
    {
        R_SYSTEM->VBTBKR[i] = (i < R_APP_RET_OFF_VERSION) ? 0U : buf[i];
    }
    for (i = 0U; i < R_APP_RET_OFF_VERSION; i++)
    {
        R_SYSTEM->VBTBKR[i] = buf[i];
    }
    s_ret_dirty      = false;
    s_ret_immediate  = false;
    s_ret_save_accum_ms = 0U;
}

static bool engine_ret_load(void)
{
    uint8_t  buf[R_APP_RET_BUF_SIZE];
    uint32_t i;
    uint32_t sum;

    engine_ret_enable();
    for (i = 0U; i < R_APP_RET_BUF_SIZE; i++)
    {
        buf[i] = R_SYSTEM->VBTBKR[i];
    }
    if ((R_APP_RET_MAGIC != engine_ret_get_u32(&buf[R_APP_RET_OFF_MAGIC])) ||
        (R_APP_RET_VERSION != (uint32_t) buf[R_APP_RET_OFF_VERSION]))
    {
        return false;
    }
    sum = engine_ret_checksum(buf, R_APP_RET_OFF_CHECKSUM);
    if (sum != engine_ret_get_u32(&buf[R_APP_RET_OFF_CHECKSUM]))
    {
        return false;
    }
    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        s_rule_counter[i]     = buf[R_APP_RET_OFF_COUNTERS + i];
        s_rule_timer_phase[i] = engine_ret_get_u32(&buf[R_APP_RET_OFF_TIMERS + (i * 4U)]);
    }
    return true;
}

static void engine_ret_mark(bool immediate)
{
    s_ret_dirty = true;
    if (immediate)
    {
        s_ret_immediate = true;
    }
}

static void engine_refresh_rule_req(void)
{
    s_req[R_SRC_RULE] = (uint8_t) (s_prog_mask | s_ai_rule_mask | s_pid_relay_mask | s_ladder_relay_mask);
}

/* D1-PLC-002: compare measured value against threshold using the rule comparator. */
static bool engine_compare_value(uint32_t value, uint8_t op, uint8_t threshold)
{
    uint32_t const th = (uint32_t) threshold;

    switch ((r_rule_cmp_t) op)
    {
        case R_RULE_CMP_GT: return (value > th);
        case R_RULE_CMP_LT: return ((value > 0U) && (value < th));
        case R_RULE_CMP_EQ: return (value == th);
        case R_RULE_CMP_GE: return (value >= th);
        case R_RULE_CMP_LE: return (value <= th);
        case R_RULE_CMP_NONE:
        case R_RULE_CMP_COUNT:
        default:            return false;
    }
}

/* D1-PLC-002: all inputs selected in and_mask must be ON (input service must be ready). */
static bool engine_and_inputs_ok(r_app_snapshot_t const * snap, r_ai_rule_t const * rule)
{
    if (0U == rule->and_mask)
    {
        return true;
    }
    if (!snap->input_ready)
    {
        return false;
    }
    return ((snap->input_mask & rule->and_mask) == rule->and_mask);
}

/* True when one PLC/AI rule condition is active for this tick.
 * Target selector (rule->match_id): AI ID/ANY, X1..X12 level/rising/falling/off, periodic/retentive timer,
 * retentive/non-retentive edge counter. D1-PLC-002 adds and_mask, compare_op/value and retentive mode. */
static bool engine_rule_condition(r_app_snapshot_t const * snap,
                                  r_ai_rule_t const * rule,
                                  uint32_t index,
                                  uint32_t elapsed_ms)
{
    uint16_t const target = rule->match_id;
    uint32_t const need   = (rule->min_count > 0U) ? (uint32_t) rule->min_count : 1U;
    bool           and_ok;
    bool           base;

    if ((NULL == snap) || (NULL == rule) || (index >= R_APP_MAX_AI_RULES))
    {
        return false;
    }

    /* Disabled rule also clears retentive timer/counter state so re-enabling starts fresh. */
    if (!rule->enabled)
    {
        if ((0U != s_rule_timer_phase[index]) || (0U != s_rule_counter[index]))
        {
            s_rule_timer_phase[index] = 0U;
            s_rule_counter[index]     = 0U;
            if (rule->retentive)
            {
                engine_ret_mark(true);
            }
        }
        return false;
    }

    and_ok = engine_and_inputs_ok(snap, rule);

    /* Cumulative AI product counting: compare the all-time BLOCK total (product_count). */
    if (R_APP_RULE_TARGET_AI_COUNT == target)
    {
        r_ai_info_t const * ai;
        uint32_t            measured;
        uint8_t const       cmp = rule->compare_op;

        if (0U == snap->ai_count)
        {
            return false;
        }
        ai = &snap->ai[0];
        if ((!ai->enabled) || (AI_CONNECTED != ai->state))
        {
            return false;
        }
        measured = ai->product_count;
        if (R_RULE_CMP_NONE != (r_rule_cmp_t) cmp)
        {
            base = engine_compare_value(measured, cmp, rule->compare_value);
        }
        else
        {
            base = (measured >= need);
        }
        return base && and_ok;
    }

    /* AI detection triggers (ID 0..255 or ANY). */
    if ((R_APP_AI_RULE_ID_ANY == target) || (target <= 255U))
    {
        r_ai_info_t const * ai;
        uint32_t            measured;
        uint8_t const       cmp = rule->compare_op;

        if (0U == snap->ai_count)
        {
            return false;
        }
        ai = &snap->ai[0];
        if ((!ai->enabled) || (AI_CONNECTED != ai->state))
        {
            return false;
        }
        measured = (R_APP_AI_RULE_ID_ANY == target) ? (uint32_t) ai->detect_count :
                   (uint32_t) ai->detect_id_count[target];
        if (R_RULE_CMP_NONE != (r_rule_cmp_t) cmp)
        {
            base = engine_compare_value(measured, cmp, rule->compare_value);
        }
        else
        {
            base = (measured >= need);
        }
        return base && and_ok;
    }

    /* Digital input level / edge / inverted level (X1..X12). */
    if ((target >= R_APP_RULE_TARGET_INPUT_LEVEL) &&
        (target < (uint16_t) (R_APP_RULE_TARGET_INPUT_OFF + R_APP_RULE_INPUT_COUNT)))
    {
        uint16_t const ch = (uint16_t) (target & 0x00FFU);
        uint16_t const bit = (uint16_t) (1U << ch);

        if ((!snap->input_ready) || (ch >= R_APP_RULE_INPUT_COUNT))
        {
            return false;
        }
        if (target < R_APP_RULE_TARGET_INPUT_RISING)
        {
            base = (0U != (snap->input_mask & bit));
        }
        else if (target < R_APP_RULE_TARGET_INPUT_FALLING)
        {
            base = (0U != (snap->input_rising & bit));
        }
        else if (target < R_APP_RULE_TARGET_INPUT_OFF)
        {
            base = (0U != (snap->input_falling & bit));
        }
        else
        {
            base = (0U == (snap->input_mask & bit));
        }
        return base && and_ok;
    }

    /* Timer: periodic window (default) or retentive on-delay (latches after pulse_ms until rule disabled). */
    if ((target >= R_APP_RULE_TARGET_TIMER) &&
        (target < (uint16_t) (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT)))
    {
        uint32_t const period = s_rule_timer_periods[target - R_APP_RULE_TARGET_TIMER];
        uint32_t       phase  = s_rule_timer_phase[index];
        uint32_t       on_ms  = rule->pulse_ms;

        if (0U != elapsed_ms)
        {
            if (rule->retentive)
            {
                if (elapsed_ms > (0xFFFFFFFFUL - phase))
                {
                    phase = 0xFFFFFFFFUL;
                }
                else
                {
                    phase += elapsed_ms;
                }
            }
            else
            {
                phase += elapsed_ms;
                if (phase >= period)
                {
                    phase %= period;
                }
            }
            s_rule_timer_phase[index] = phase;
            if (rule->retentive)
            {
                engine_ret_mark(false);
            }
        }
        if (0U == on_ms)
        {
            on_ms = 1U;
        }
        if ((!rule->retentive) && (on_ms > period))
        {
            on_ms = period;
        }

        if (R_RULE_CMP_NONE != (r_rule_cmp_t) rule->compare_op)
        {
            base = engine_compare_value(phase / 1000U, rule->compare_op, rule->compare_value);
        }
        else if (rule->retentive)
        {
            base = (phase >= on_ms);
        }
        else
        {
            base = (phase < on_ms);
        }
        return base && and_ok;
    }

    /* Edge counter: non-retentive resets on trigger; retentive holds count (reset by disabling rule). */
    if ((target >= R_APP_RULE_TARGET_COUNTER) &&
        (target < (uint16_t) (R_APP_RULE_TARGET_COUNTER + R_APP_RULE_INPUT_COUNT)))
    {
        uint16_t const ch  = (uint16_t) (target - R_APP_RULE_TARGET_COUNTER);
        uint16_t const bit = (uint16_t) (1U << ch);
        bool           result;

        if ((!snap->input_ready) || (ch >= R_APP_RULE_INPUT_COUNT))
        {
            return false;
        }
        if ((0U != (snap->input_rising & bit)) && (s_rule_counter[index] < 255U))
        {
            s_rule_counter[index]++;
            if (rule->retentive)
            {
                engine_ret_mark(true);
            }
        }
        if (R_RULE_CMP_NONE != (r_rule_cmp_t) rule->compare_op)
        {
            base = engine_compare_value((uint32_t) s_rule_counter[index], rule->compare_op, rule->compare_value);
        }
        else
        {
            base = ((uint32_t) s_rule_counter[index] >= need);
        }
        result = base && and_ok;
        if (result && (!rule->retentive))
        {
            s_rule_counter[index] = 0U;
        }
        return result;
    }

    return false;
}

/* Evaluate all PLC/AI rules against the latest snapshot:
 *  - FOLLOW rules contribute to the RULE request mask while their condition is true.
 *  - PULSE rules issue one timed pulse on each false -> true transition (never in safe mode).
 *  - ai_rule_active_mask is refreshed for live display on the AI Rules screen. */
static void engine_evaluate_ai_rules(r_app_snapshot_t * snap, uint32_t elapsed_ms)
{
    uint8_t  cond_mask  = 0U;
    uint8_t  follow_mask = 0U;
    uint8_t  const old_follow = s_ai_rule_mask;
    uint8_t  rising;
    uint32_t i;

    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        r_ai_rule_t const * rule = &snap->ai_rule[i];
        uint8_t const       bit  = (uint8_t) (1U << i);

        if (engine_rule_condition(snap, rule, i, elapsed_ms))
        {
            cond_mask |= bit;
            if ((R_AI_RULE_ACTION_FOLLOW == rule->action) && (rule->relay < R_APP_RELAY_COUNT))
            {
                follow_mask |= (uint8_t) (1U << rule->relay);
            }
        }
    }

    rising = (uint8_t) (cond_mask & (uint8_t) (~s_ai_rule_cond));

    s_ai_rule_mask = follow_mask;
    engine_refresh_rule_req();
    snap->ai_rule_active_mask = cond_mask;
    snap->ai_rule_relay_mask  = follow_mask;
    s_ai_rule_cond            = cond_mask;

    if (follow_mask != old_follow)
    {
        uint8_t const diff = (uint8_t) (follow_mask ^ old_follow);
        bool const    applied = engine_apply(snap);

        if (applied && (!s_safety_active))
        {
            for (i = 0U; i < R_APP_RELAY_COUNT; i++)
            {
                uint8_t const bit = (uint8_t) (1U << i);

                if (0U != (diff & bit))
                {
                    bool const on = (0U != (follow_mask & bit));
                    char       event[R_APP_EVENT_LEN];

                    engine_note_relay(snap, (uint8_t) i, on, "AI Rule");
                    (void) snprintf(event, sizeof(event), "AI Rule: R%u %s",
                                    (unsigned int) (i + 1U), on ? "ON" : "OFF");
                    engine_record_event(snap, event);
                    APP_PRINT("[APP] %s\r\n", event);
                }
            }
        }
    }

    /* Rising-edge pulse actions are ignored while safe mode owns the outputs. */
    if (!s_safety_active)
    {
        for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
        {
            uint8_t const       bit = (uint8_t) (1U << i);
            r_ai_rule_t const * rule = &snap->ai_rule[i];

            if ((0U == (rising & bit)) || (R_AI_RULE_ACTION_PULSE != rule->action) ||
                (rule->relay >= R_APP_RELAY_COUNT))
            {
                continue;
            }

            {
                uint8_t const ch   = rule->relay;
                uint8_t const chb  = (uint8_t) (1U << ch);
                uint32_t      dur  = rule->pulse_ms;
                fsp_err_t     err;

                if ((0U != (s_applied_mask & chb)) || (0U != (snap->relay_pulse_mask & chb)))
                {
                    continue;
                }
                if (0U == dur)
                {
                    dur = 500U;
                }
                else if (dur > R_RELAY_SVC_MAX_PULSE_DURATION_MS)
                {
                    dur = R_RELAY_SVC_MAX_PULSE_DURATION_MS;
                }

                err = R_RELAY_SVC_PulseChannel((r_relay_id_t) ch, dur);
                if (FSP_SUCCESS == err)
                {
                    char dur_text[16];
                    char event[R_APP_EVENT_LEN];

                    engine_format_pulse(dur, dur_text, sizeof(dur_text));
                    engine_note_relay(snap, ch, true, "AI Rule");
                    (void) snprintf(event, sizeof(event), "AI Rule: R%u pulse %s",
                                    (unsigned int) (ch + 1U), dur_text);
                    engine_record_event(snap, event);
                    APP_PRINT("[APP] %s\r\n", event);
                }
            }
        }
    }
}

/*******************************************************************************************************************//**
 * @brief PID rule evaluation (TP02 F13-style): sample-gated positional PID with relay time-proportion output.
 *
 *  Auto-tuning follows the TP02 reaction-curve identification: full output until the PV crosses
 *  5% of the initial step (dead time L, scaled by the TP02 modification formulas) and then 50%
 *  (rising time dT), after which gains are computed as Kp = C*dT/L with C = 2.22 (P), 2.0 (PI)
 *  or 2.67 (PID) from the TP02 constants 569/512/683, Ti/Td per Ziegler-Nichols reaction-curve
 *  values. PV/setpoint/output use TP02-like 0..4000 counts; output drives the relay by
 *  time-proportion over the rule window through the normal R_SRC_RULE arbitration.
 **********************************************************************************************************************/
static int32_t engine_pid_read_pv(r_app_snapshot_t const * snap)
{
    /* Phase 1: AI product count is the only wired PV source (GENIE_G/ADC reserved).
     * Read+clamp runs in the assembly core (pid_read_pv_asm); offsets locked by the asserts above. */
    return pid_read_pv_asm(snap);
}

static bool engine_ladder_contact_state(uint8_t ty_ch, uint8_t num_ch)
{
    bool    on = false;
    bool    nc = false;
    uint8_t uch;
    uint32_t num = 0U;
    int32_t  ty  = -1;

    if ((uint8_t) ' ' == ty_ch)
    {
        return false; /* open element */
    }
    if ((uint8_t) '-' == ty_ch)
    {
        return true; /* short element (wire) */
    }

    uch = ty_ch;
    if ((uch >= (uint8_t) 'a') && (uch <= (uint8_t) 'z'))
    {
        nc  = true;
        uch = (uint8_t) (uch - (uint8_t) 'a' + (uint8_t) 'A');
    }

    switch (uch)
    {
        case (uint8_t) 'T': ty = 0; break;
        case (uint8_t) 'C': ty = 1; break;
        case (uint8_t) 'R': ty = 2; break;
        case (uint8_t) 'G': ty = 3; break;
        case (uint8_t) 'I': ty = 4; break;
        case (uint8_t) 'Q': ty = 5; break;
        case (uint8_t) 'M': ty = 6; break;
        default: break;
    }

    if ((num_ch >= (uint8_t) '1') && (num_ch <= (uint8_t) '9'))
    {
        num = (uint32_t) (num_ch - (uint8_t) '0');
    }
    else if ((num_ch >= (uint8_t) 'A') && (num_ch <= (uint8_t) 'F'))
    {
        num = (uint32_t) (num_ch - (uint8_t) 'A' + 10U);
    }

    if ((ty < 0) || (0U == num))
    {
        return false;
    }

    if (6 == ty)
    {
        on = (num <= 15U) ? s_ladder_m[num - 1U] : false;
    }
    else
    {
        on = R_APP_Genie_GetCoilState((uint32_t) ty, num);
    }

    return nc ? (!on) : on;
}

/* GENIE ladder evaluation (phase-1 semantics): each written page computes row ANDs OR-ed
 * together (the V digit link encoding is documented as future work in GENIE_FUN_X9);
 * Q outputs drive relays through the RULE source, M outputs latch auxiliary coils. */
static void engine_evaluate_ladder(r_app_snapshot_t * snap)
{
    uint8_t  mask = 0U;
    uint32_t page;

    for (page = 1U; page <= 15U; page++)
    {
        uint8_t elem[R_APP_GENIE_LADDER_ELEM_LEN];
        bool    page_result = false;
        uint32_t row;

        if (!R_APP_Genie_GetLadderPage(page, elem))
        {
            continue;
        }

        for (row = 0U; row < 3U; row++)
        {
            bool     rres = true;
            uint32_t col;

            for (col = 0U; col < 4U; col++)
            {
                uint32_t const pos = row * 9U + col * 2U;

                if (!engine_ladder_contact_state(elem[pos], elem[pos + 1U]))
                {
                    rres = false;
                }
            }
            if (rres)
            {
                page_result = true;
            }
        }

        {
            uint32_t out_i;

            for (out_i = 0U; out_i < 4U; out_i++)
            {
                uint8_t const ty_ch = elem[27U + out_i * 2U];
                uint8_t const nm_ch = elem[27U + out_i * 2U + 1U];
                uint32_t      num   = 0U;

                if ((nm_ch >= (uint8_t) '1') && (nm_ch <= (uint8_t) '9'))
                {
                    num = (uint32_t) (nm_ch - (uint8_t) '0');
                }
                else if ((nm_ch >= (uint8_t) 'A') && (nm_ch <= (uint8_t) 'F'))
                {
                    num = (uint32_t) (nm_ch - (uint8_t) 'A' + 10U);
                }

                if (0U == num)
                {
                    continue;
                }
                if (((uint8_t) 'Q' == ty_ch) || ((uint8_t) 'q' == ty_ch))
                {
                    if (page_result && (num <= (uint32_t) R_APP_RELAY_COUNT))
                    {
                        mask |= (uint8_t) (1U << (num - 1U));
                    }
                }
                else if (((uint8_t) 'M' == ty_ch) || ((uint8_t) 'm' == ty_ch))
                {
                    if (num <= 15U)
                    {
                        s_ladder_m[num - 1U] = page_result;
                    }
                }
            }
        }
    }

    if (mask != s_ladder_relay_mask)
    {
        s_ladder_relay_mask = mask;
        engine_refresh_rule_req();
        (void) engine_apply(snap);
    }
}

static void engine_evaluate_pid(r_app_snapshot_t * snap, uint32_t elapsed_ms)
{
    uint8_t  mask   = 0U;
    uint8_t  active = 0U;
    uint32_t events = 0U;
    uint32_t i;

    /* TP02-style evaluation (state machine, auto-tune, PID step, duty/hysteresis output)
     * runs in the ARM assembly core; this wrapper feeds it the PV, reports the autotune
     * transition events and applies the resulting relay mask via the RULE arbitration. */
    /* Per-source PV table for the assembly core: [0]=AI count, [1]=GENIE analog, [2]=ADC. */
    int32_t const pv_tab[3] = { engine_pid_read_pv(snap), R_APP_Genie_GetAnalogValue(),
                                snap->adc_pv_valid ? snap->adc_pv_counts : 0 };

    pid_evaluate_core(snap->pid_rule, R_APP_MAX_PID_RULES, pv_tab, elapsed_ms, &mask, &active, &events);
    snap->pid_active_mask = active;
    snap->pid_relay_mask  = mask;

    for (i = 0U; i < R_APP_MAX_PID_RULES; i++)
    {
        uint32_t const       ev = (events >> (i * 3U)) & 0x7U;
        r_pid_rule_t const * r  = &snap->pid_rule[i];

        if (1U == ev)
        {
            APP_PRINT("[PID] autotune start R%u sp=%d y0=%d\r\n",
                      (unsigned int) (r->relay + 1U), (int) pid_clamp_counts(r->setpoint), (int) r->auto_y0);
        }
        else if (2U == ev)
        {
            APP_PRINT("[PID] autotune done R%u L=%dms dT=%dms Kp=%.3f Ti=%.0fms Td=%.0fms\r\n",
                      (unsigned int) (r->relay + 1U), (int) r->auto_dead_ms, (int) r->auto_rise_ms,
                      (double) r->kp, (double) r->ti_ms, (double) r->td_ms);
        }
        else if (3U == ev)
        {
            APP_PRINT("[PID] autotune R%u aborted: bad identification (L=%d dT=%d)\r\n",
                      (unsigned int) (r->relay + 1U), (int) r->auto_dead_ms, (int) r->auto_rise_ms);
        }
        else if (4U == ev)
        {
            int32_t const e0 = pid_auto_e0(pid_clamp_counts(r->setpoint),
                                           pv_tab[(r->pv_source <= 2U) ? r->pv_source : 0U],
                                           r->reverse ? 1 : 0);
            APP_PRINT("[PID] autotune R%u aborted: step too small (e0=%.1f)\r\n",
                      (unsigned int) (r->relay + 1U), (double) e0);
        }
    }

    if (mask != s_pid_relay_mask)
    {
        s_pid_relay_mask = mask;
        engine_refresh_rule_req();
        (void) engine_apply(snap);
    }
}

/* Compute the effective relay mask and push it to the relay service if it changed.
 * Priority per channel: SAFETY > MANUAL (ON latch or OFF override) > RULE (program/AI rule) > SCHEDULE.
 * While SAFETY mode is active every channel is driven to its configured safe state (relay_safe_mask).
 * A manual OFF override is held only while an automatic source still requests the channel; it is released
 * automatically once the program stops or the schedule window ends. Returns true when the output mask is valid. */
static bool engine_apply(r_app_snapshot_t * snap)
{
    uint8_t  effective = 0U;
    uint8_t  src_for[R_APP_RELAY_COUNT];
    uint32_t ch;
    bool     ok = true;
    uint8_t const safety_mask = snap->relay_safe_mask;
    uint8_t const rule        = s_req[R_SRC_RULE];
    uint8_t const sched       = s_req[R_SRC_SCHEDULE];
    uint8_t const auto_want   = (uint8_t) (rule | sched);
    bool const    force_all   = (!s_applied_valid) || (s_safety_active != s_prev_safety_active);

    if (!s_safety_active)
    {
        /* Release OFF overrides that no longer oppose an automatic request. */
        s_manual_off &= auto_want;
    }

    for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
    {
        uint8_t const bit = (uint8_t) (1U << ch);
        r_src_t       src = R_SRC_MANUAL;
        bool          on  = false;

        if (s_safety_active)
        {
            on  = (0U != (safety_mask & bit));
            src = R_SRC_SAFETY;
        }
        else if (0U != (((uint8_t) (s_manual_on | s_manual_off)) & bit))
        {
            on  = (0U != (s_manual_on & bit));
            src = R_SRC_MANUAL;
        }
        else if (0U != (rule & bit))
        {
            on  = true;
            src = R_SRC_RULE;
        }
        else if (0U != (sched & bit))
        {
            on  = true;
            src = R_SRC_SCHEDULE;
        }
        else
        {
            /* Idle channel: keep the last non-safety controlling source for display. */
            src = s_last_src[ch];
        }

        if (!s_safety_active)
        {
            s_last_src[ch] = src;
        }

        if (on)
        {
            effective |= bit;
        }
        src_for[ch] = (uint8_t) src;
    }

    {
        uint32_t const diff        = (uint32_t) (effective ^ s_applied_mask);
        uint32_t const update_mask = force_all ? 0xFFUL : diff;

        if (0U != update_mask)
        {
            fsp_err_t const err = R_RELAY_SVC_SetMask((uint32_t) effective, update_mask);

            if (FSP_SUCCESS == err)
            {
                s_applied_mask       = effective;
                s_applied_valid      = true;
                s_prev_safety_active = s_safety_active;
            }
            else
            {
                ok = false;
            }
        }
        else if (s_applied_valid)
        {
            s_prev_safety_active = s_safety_active;
        }
    }

    for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
    {
        snap->relay_src[ch] = (r_src_t) src_for[ch];
    }
    snap->safety_active = s_safety_active;
    s_apply_pending     = !ok;

    return ok;
}

static void engine_note_relay(r_app_snapshot_t * snap, uint8_t channel, bool on, char const * prefix)
{
    char clock_buf[8];

    engine_format_clock(snap, clock_buf, sizeof(clock_buf));
    (void) snprintf(snap->relay_last_action[channel],
                    sizeof(snap->relay_last_action[channel]),
                    "%s -> %s",
                    prefix,
                    on ? "ON" : "OFF");
    engine_copy_str(snap->relay_last_time[channel], sizeof(snap->relay_last_time[channel]), clock_buf);
}

static void engine_seed_schedule(r_app_snapshot_t * snap,
                                 uint8_t relay,
                                 uint8_t slot,
                                 uint8_t days_mask,
                                 uint8_t on_h,
                                 uint8_t on_m,
                                 uint8_t off_h,
                                 uint8_t off_m,
                                 bool enabled)
{
    r_schedule_t * sc = &snap->schedule[relay][slot];

    sc->days_mask = days_mask;
    sc->on_h      = on_h;
    sc->on_m      = on_m;
    sc->off_h     = off_h;
    sc->off_m     = off_m;
    sc->enabled   = enabled;
}

static void engine_seed_program(r_app_snapshot_t * snap,
                                uint8_t index,
                                char const * name,
                                r_pgm_state_t state,
                                bool uses_ai,
                                bool enabled,
                                uint8_t relay_mask,
                                uint8_t rule_count,
                                char const * schedule_text)
{
    r_program_info_t * p = &snap->prog[index];

    (void) memset(p, 0, sizeof(*p));
    engine_copy_str(p->name, sizeof(p->name), name);
    p->state       = state;
    p->uses_ai     = uses_ai;
    p->enabled     = enabled;
    p->relay_mask  = relay_mask;
    p->rule_count  = rule_count;
    engine_copy_str(p->schedule_text, sizeof(p->schedule_text), schedule_text);
    engine_copy_str(p->last_run_text, sizeof(p->last_run_text), "Never");
}

static void engine_seed_ai_rule(r_app_snapshot_t * snap,
                                uint8_t index,
                                bool enabled,
                                uint16_t match_id,
                                uint8_t min_count,
                                uint8_t relay,
                                r_ai_rule_action_t action,
                                uint32_t pulse_ms)
{
    r_ai_rule_t * rule = &snap->ai_rule[index];

    rule->enabled       = enabled;
    rule->match_id      = match_id;
    rule->min_count     = min_count;
    rule->relay         = relay;
    rule->action        = action;
    rule->pulse_ms      = pulse_ms;
    rule->and_mask      = 0U;
    rule->compare_op    = (uint8_t) R_RULE_CMP_NONE;
    rule->compare_value = 0U;
    rule->retentive     = false;
}

/* True when the schedule slot is active at the given weekday (0 = Monday) and minute of day. Overnight windows
 * (on_min > off_min) start on a selected day and spill over into the following day until off_min. */
static bool engine_schedule_in_window(r_schedule_t const * sc, uint32_t weekday, uint32_t now)
{
    uint32_t on_min;
    uint32_t off_min;
    bool     today_on;

    if ((NULL == sc) || (!sc->enabled))
    {
        return false;
    }

    on_min  = ((uint32_t) sc->on_h * 60U) + (uint32_t) sc->on_m;
    off_min = ((uint32_t) sc->off_h * 60U) + (uint32_t) sc->off_m;

    if (on_min == off_min)
    {
        return false;
    }

    today_on = (0U != (sc->days_mask & (uint8_t) (1U << weekday)));
    if (on_min < off_min)
    {
        return today_on && (now >= on_min) && (now < off_min);
    }

    /* Window crosses midnight, e.g. 18:00 -> 06:00. */
    {
        uint32_t const prev_day    = (weekday + 6U) % 7U;
        bool const     started_now = today_on && (now >= on_min);
        bool const     carried     = (0U != (sc->days_mask & (uint8_t) (1U << prev_day))) && (now < off_min);

        return started_now || carried;
    }
}

/* Recompute "next schedule action" per relay by scanning today-1 .. today+7 (covers overnight spill-over and a
 * weekly-only schedule whose only event today already passed). */
static void engine_update_next_actions(r_app_snapshot_t * snap)
{
    uint32_t r;

    for (r = 0U; r < R_APP_RELAY_COUNT; r++)
    {
        int32_t  best        = INT32_MAX;
        uint32_t best_day    = 0U;
        uint32_t best_minute = 0U;
        bool     best_on     = false;
        bool     found       = false;
        int32_t  day_off;
        uint32_t slot;

        if (!snap->rtc_valid)
        {
            engine_copy_str(snap->relay_next_action[r], sizeof(snap->relay_next_action[r]), "RTC not set");
            continue;
        }

        {
            int32_t const now = (int32_t) (((uint32_t) snap->hour * 60U) + (uint32_t) snap->minute);

            for (day_off = -1; day_off <= 7; day_off++)
            {
                uint32_t const wd = (uint32_t) (((((int32_t) snap->weekday + day_off) % 7) + 7) % 7);

                for (slot = 0U; slot < R_APP_MAX_SCHEDULES; slot++)
                {
                    r_schedule_t const * sc = &snap->schedule[r][slot];
                    uint32_t             on_min;
                    uint32_t             off_min;
                    int32_t              cand;
                    int32_t              off_day_off;
                    uint32_t             off_wd;

                    if ((!sc->enabled) || (0U == (sc->days_mask & (uint8_t) (1U << wd))))
                    {
                        continue;
                    }

                    on_min  = ((uint32_t) sc->on_h * 60U) + (uint32_t) sc->on_m;
                    off_min = ((uint32_t) sc->off_h * 60U) + (uint32_t) sc->off_m;

                    if (on_min == off_min)
                    {
                        continue;
                    }

                    /* ON event on the selected start day. */
                    cand = (day_off * 1440) + (int32_t) on_min;
                    if ((cand > now) && (cand < best))
                    {
                        best        = cand;
                        best_day    = wd;
                        best_minute = on_min;
                        best_on     = true;
                        found       = true;
                    }

                    /* OFF event: same day, or the following day when the window crosses midnight. */
                    if (on_min < off_min)
                    {
                        off_day_off = day_off;
                        off_wd      = wd;
                    }
                    else
                    {
                        off_day_off = day_off + 1;
                        off_wd      = (wd + 1U) % 7U;
                    }
                    cand = (off_day_off * 1440) + (int32_t) off_min;
                    if ((cand > now) && (cand < best))
                    {
                        best        = cand;
                        best_day    = off_wd;
                        best_minute = off_min;
                        best_on     = false;
                        found       = true;
                    }
                }
            }
        }

        if (found)
        {
            (void) snprintf(snap->relay_next_action[r],
                            sizeof(snap->relay_next_action[r]),
                            "%s %s %02u:%02u",
                            s_day_names[best_day],
                            best_on ? "ON" : "OFF",
                            (unsigned int) (best_minute / 60U),
                            (unsigned int) (best_minute % 60U));
        }
        else
        {
            engine_copy_str(snap->relay_next_action[r], sizeof(snap->relay_next_action[r]), "No schedule");
        }
    }
}

/* Evaluate the weekly schedule window for the current RTC minute and update the SCHEDULE request mask. */
static void engine_evaluate_schedule(r_app_snapshot_t * snap)
{
    uint8_t  want = 0U;
    uint32_t r;

    if (snap->rtc_valid)
    {
        uint32_t const now = ((uint32_t) snap->hour * 60U) + (uint32_t) snap->minute;

        for (r = 0U; r < R_APP_RELAY_COUNT; r++)
        {
            uint32_t slot;

            for (slot = 0U; slot < R_APP_MAX_SCHEDULES; slot++)
            {
                if (engine_schedule_in_window(&snap->schedule[r][slot], (uint32_t) snap->weekday, now))
                {
                    want |= (uint8_t) (1U << r);
                    break;
                }
            }
        }
    }

    if (want != s_sched_mask)
    {
        uint8_t const diff = (uint8_t) (want ^ s_sched_mask);
        char          clock_buf[8];
        uint32_t      ch;

        s_sched_mask             = want;
        s_req[R_SRC_SCHEDULE]    = want;
        (void) engine_apply(snap);
        engine_format_clock(snap, clock_buf, sizeof(clock_buf));

        /* While safe mode is active the outputs are forced to their safe state; keep the schedule mask
         * up to date silently so releasing safe mode restores the right window. */
        if (!s_safety_active)
        {
            for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
            {
                uint8_t const bit = (uint8_t) (1U << ch);

                if (0U != (diff & bit))
                {
                    bool const on = (0U != (want & bit));

                    engine_note_relay(snap, (uint8_t) ch, on, "Schedule");
                    (void) snprintf(snap->last_event,
                                    sizeof(snap->last_event),
                                    "Schedule: R%u %s",
                                    (unsigned int) (ch + 1U),
                                    on ? "ON" : "OFF");
                    engine_copy_str(snap->last_event_time, sizeof(snap->last_event_time), clock_buf);
                    APP_PRINT("[APP] Schedule: R%u -> %s\r\n", (unsigned int) (ch + 1U), on ? "ON" : "OFF");
                }
            }
        }
    }
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes engine runtime state (rules, timers, schedules) from the snapshot.
 **********************************************************************************************************************/

void R_APP_Engine_Init(r_app_snapshot_t * snap)
{
    uint32_t r;
    uint32_t slot;

    (void) memset(s_req, 0, sizeof(s_req));
    s_prog_mask          = 0U;
    s_ai_rule_mask       = 0U;
    s_ai_rule_cond       = 0U;
    s_manual_on          = 0U;
    s_manual_off         = 0U;
    s_applied_mask       = 0U;
    s_applied_valid      = false;
    s_sched_mask         = 0U;
    s_safety_active      = false;
    s_prev_safety_active = false;
    s_apply_pending      = false;
    (void) memset(s_rule_timer_phase, 0, sizeof(s_rule_timer_phase));
    (void) memset(s_rule_counter, 0, sizeof(s_rule_counter));
    s_ret_dirty          = false;
    s_ret_immediate      = false;
    s_ret_save_accum_ms  = 0U;
    (void) engine_ret_load(); /* D1-SM-007: restore retentive timer/counter state from VBATT backup registers. */

    if (NULL == snap)
    {
        return;
    }

    for (r = 0U; r < R_APP_RELAY_COUNT; r++)
    {
        s_last_src[r]       = R_SRC_MANUAL;
        snap->relay_src[r]  = R_SRC_MANUAL;
    }
    snap->safety_active = false;

    /* Weekly schedules: first slot of the first relays pre-populated like the NOTE sample, all slots editable. */
    for (r = 0U; r < R_APP_RELAY_COUNT; r++)
    {
        for (slot = 0U; slot < R_APP_MAX_SCHEDULES; slot++)
        {
            engine_seed_schedule(snap, (uint8_t) r, (uint8_t) slot, 0x1FU, 8U, 0U, 17U, 0U, false);
        }
        engine_copy_str(snap->relay_next_action[r], sizeof(snap->relay_next_action[r]), "RTC not set");
    }

    engine_seed_schedule(snap, 0U, 0U, 0x1FU, 8U, 0U, 18U, 0U, true);   /* R1 Door Lock   Mon-Fri 08:00-18:00 */
    engine_seed_schedule(snap, 1U, 0U, 0x7FU, 18U, 0U, 6U, 0U, true);   /* R2 Alarm Siren every day 18:00-06:00 */
    engine_seed_schedule(snap, 2U, 0U, 0x1FU, 7U, 30U, 17U, 30U, true); /* R3 Reject      Mon-Fri 07:30-17:30 */
    engine_seed_schedule(snap, 3U, 0U, 0x7FU, 20U, 0U, 23U, 0U, false); /* R4 Work Light  every day 20:00-23:00 */
    engine_seed_schedule(snap, 4U, 0U, 0x1FU, 9U, 0U, 17U, 0U, false);  /* R5 Fan 1        Mon-Fri 09:00-17:00 */
    engine_seed_schedule(snap, 5U, 0U, 0x3FU, 7U, 30U, 17U, 30U, false); /* R6 Conveyor    Mon-Sat 07:30-17:30 */
    engine_seed_schedule(snap, 6U, 0U, 0x7FU, 6U, 0U, 18U, 0U, false);  /* R7 Valve A     every day 06:00-18:00 */
    engine_seed_schedule(snap, 7U, 0U, 0x1FU, 8U, 0U, 17U, 0U, false);  /* R8 Spare       Mon-Fri 08:00-17:00 */

    /* Sample programs (NOTE pages 3-5). None is running at boot; only one program may run at a time. */
    (void) memset(snap->prog, 0, sizeof(snap->prog));
    engine_seed_program(snap, 0U, "Office Mode", PGM_READY, true, true, 0x07U, 4U, "Mon-Fri 08:00-18:00");
    engine_seed_program(snap, 1U, "Home Security", PGM_READY, true, true, 0x03U, 3U, "Every day 18:00-06:00");
    engine_seed_program(snap, 2U, "Night Mode", PGM_READY, false, true, 0x18U, 2U, "Every day 22:00-06:00");
    engine_seed_program(snap, 3U, "Machine Access", PGM_DISABLED, true, false, 0x24U, 5U, "Mon-Sat 07:30-17:30");
    snap->prog_count    = 4U;
    snap->prog_selected = 0U;
    snap->prog_running  = 0U;

    /* AI rules (NOTE page 15 examples): known person unlocks Door Lock for 3 s; unknown person turns Alarm Siren on
     * while visible. Two more disabled templates are editable on the TFT AI Rules screen. */
    (void) memset(snap->ai_rule, 0, sizeof(snap->ai_rule));
    engine_seed_ai_rule(snap, 0U, true, 1U, 1U, 0U, R_AI_RULE_ACTION_PULSE, 3000U); /* ID 1 -> R1 pulse 3 s */
    engine_seed_ai_rule(snap, 1U, true, 0U, 1U, 1U, R_AI_RULE_ACTION_FOLLOW, 500U); /* Unknown -> R2 follow */
    engine_seed_ai_rule(snap, 2U, false, 2U, 1U, 2U, R_AI_RULE_ACTION_PULSE, 500U); /* ID 2 -> R3 pulse 500 ms */
    engine_seed_ai_rule(snap, 3U, false, R_APP_AI_RULE_ID_ANY, 2U, 3U, R_AI_RULE_ACTION_FOLLOW, 500U);
    engine_seed_ai_rule(snap, 4U, false, 3U, 1U, 4U, R_AI_RULE_ACTION_FOLLOW, 500U);
    engine_seed_ai_rule(snap, 5U, false, R_APP_AI_RULE_ID_ANY, 1U, 5U, R_AI_RULE_ACTION_PULSE, 500U);
    engine_seed_ai_rule(snap, 6U, false, 0U, 2U, 6U, R_AI_RULE_ACTION_FOLLOW, 500U);
    engine_seed_ai_rule(snap, 7U, false, R_APP_AI_RULE_ID_ANY, 1U, 7U, R_AI_RULE_ACTION_FOLLOW, 500U);
    snap->ai_rule_active_mask = 0U;
    snap->ai_rule_relay_mask  = 0U;
}

/*******************************************************************************************************************//**
 * @brief Evaluates AI rules, weekly schedules and retentive persistence for one elapsed period.
 **********************************************************************************************************************/

void R_APP_Engine_Tick(r_app_snapshot_t * snap, bool clock_changed, uint32_t elapsed_ms)
{
    if (NULL == snap)
    {
        return;
    }

    /* Retry a relay mask write that failed earlier (e.g. anti-chatter dwell still active). */
    if (s_apply_pending)
    {
        (void) engine_apply(snap);
    }

    /* PLC/AI rule engine: AI detections, inputs, timers and counters before schedules. */
    engine_evaluate_ai_rules(snap, elapsed_ms);
    engine_evaluate_pid(snap, elapsed_ms);
    engine_evaluate_ladder(snap);
    engine_evaluate_schedule(snap);

    if (clock_changed)
    {
        engine_update_next_actions(snap);
    }

    /* Persist retentive state: immediate for counter/field changes, throttled (100 ms) for timer phase. */
    if (s_ret_dirty)
    {
        if (elapsed_ms > 0U)
        {
            s_ret_save_accum_ms += elapsed_ms;
        }
        if (s_ret_immediate || (0U == elapsed_ms) || (s_ret_save_accum_ms >= R_APP_RET_SAVE_PERIOD_MS))
        {
            engine_ret_save();
        }
    }
}

/*******************************************************************************************************************//**
 * @brief Applies a manual relay on/off request honouring the safety interlock.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_RelayManual(r_app_snapshot_t * snap, uint8_t channel, bool on)
{
    uint8_t bit;
    bool    applied;

    if ((NULL == snap) || (channel >= R_APP_RELAY_COUNT))
    {
        return R_APP_OP_INVALID;
    }

    /* SAFETY has priority over MANUAL: the user must exit safe mode before toggling a relay. */
    if (s_safety_active)
    {
        return R_APP_OP_INVALID;
    }

    bit = (uint8_t) (1U << channel);

    if (on)
    {
        s_manual_on  |= bit;
        s_manual_off &= (uint8_t) (~bit);
    }
    else
    {
        uint8_t const auto_want = (uint8_t) (s_req[R_SRC_RULE] | s_req[R_SRC_SCHEDULE]);

        s_manual_on &= (uint8_t) (~bit);

        /* Turning a relay OFF while a program / schedule still requests it creates an OFF override that is
         * released automatically when the automatic request disappears. */
        if (0U != (auto_want & bit))
        {
            s_manual_off |= bit;
        }
        else
        {
            s_manual_off &= (uint8_t) (~bit);
        }
    }

    applied = engine_apply(snap);

    if (applied)
    {
        /* An explicit manual OFF also cancels a running pulse when the channel is otherwise commanded OFF. */
        if ((!on) && (0U != (snap->relay_pulse_mask & bit)) && (0U == (s_applied_mask & bit)))
        {
            (void) R_RELAY_SVC_SetChannel((r_relay_id_t) channel, false);
        }
        engine_note_relay(snap, channel, on, "Manual");
    }

    return applied ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
}

/*******************************************************************************************************************//**
 * @brief Starts (or retriggers) a timed relay pulse through the engine arbiter.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_RelayPulse(r_app_snapshot_t * snap, uint8_t channel, uint32_t duration_ms)
{
    uint8_t  bit;
    fsp_err_t err;
    char     dur[16];
    char     prefix[24];
    char     event[R_APP_EVENT_LEN];

    if ((NULL == snap) || (channel >= R_APP_RELAY_COUNT) || (0U == duration_ms) ||
        (duration_ms > R_RELAY_SVC_MAX_PULSE_DURATION_MS))
    {
        return R_APP_OP_INVALID;
    }

    if (s_safety_active)
    {
        return R_APP_OP_INVALID;
    }

    bit = (uint8_t) (1U << channel);
    if (0U != (s_applied_mask & bit))
    {
        /* Pulsing a channel that is already commanded ON has no visible effect. */
        return R_APP_OP_INVALID;
    }

    err = R_RELAY_SVC_PulseChannel((r_relay_id_t) channel, duration_ms);
    if (FSP_ERR_IN_USE == err)
    {
        /* A pulse on this channel is already active. */
        return R_APP_OP_INVALID;
    }
    if (FSP_SUCCESS != err)
    {
        return R_APP_OP_HW_FAIL;
    }

    /* Remember the preset so Relay Details shows it even after the pulse auto-releases. */
    snap->relay_pulse_ms[channel] = duration_ms;

    engine_format_pulse(duration_ms, dur, sizeof(dur));
    (void) snprintf(prefix, sizeof(prefix), "Pulse %s", dur);
    engine_note_relay(snap, channel, true, prefix);

    (void) snprintf(event, sizeof(event), "R%u %s: pulse %s",
                    (unsigned int) (channel + 1U), snap->relay_name[channel], dur);
    engine_record_event(snap, event);
    APP_PRINT("[APP] Relay pulse: R%u %lu ms\r\n", (unsigned int) (channel + 1U), (unsigned long) duration_ms);

    return R_APP_OP_OK;
}

/*******************************************************************************************************************//**
 * @brief Sets one relay safe-state bit in the snapshot safe mask.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_RelaySafeSet(r_app_snapshot_t * snap, uint8_t channel, bool safe_on)
{
    uint8_t bit;

    if ((NULL == snap) || (channel >= R_APP_RELAY_COUNT))
    {
        return R_APP_OP_INVALID;
    }

    bit = (uint8_t) (1U << channel);
    if (safe_on)
    {
        snap->relay_safe_mask |= bit;
    }
    else
    {
        snap->relay_safe_mask &= (uint8_t) (~bit);
    }

    /* While safe mode is active the new safe state takes effect on the output immediately. */
    if (s_safety_active)
    {
        bool const ok = engine_apply(snap);

        return ok ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
    }

    return R_APP_OP_OK;
}

/*******************************************************************************************************************//**
 * @brief Activates/releases global safe mode and drives outputs to the safe mask.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_SafetySet(r_app_snapshot_t * snap, bool active)
{
    bool     ok;
    bool     const had_valid = s_applied_valid;
    uint8_t  const old_mask  = s_applied_mask;
    uint32_t ch;
    uint32_t i;

    if (NULL == snap)
    {
        return R_APP_OP_INVALID;
    }

    if (active == s_safety_active)
    {
        snap->safety_active = s_safety_active;
        return R_APP_OP_OK;
    }

    if (active)
    {
        s_safety_active = true;
        s_manual_on     = 0U;
        s_manual_off    = 0U;

        /* Stop every running program (only one can run at a time) and drop its RULE request. */
        for (i = 0U; i < (uint32_t) snap->prog_count; i++)
        {
            if (PGM_RUNNING == snap->prog[i].state)
            {
                snap->prog[i].state = PGM_STOPPED;
                engine_copy_str(snap->prog[i].reason, sizeof(snap->prog[i].reason), "Safe state");
                APP_PRINT("[APP] Program '%s' stopped: Safe state\r\n", snap->prog[i].name);
            }
        }
        s_prog_mask        = 0U;
        engine_refresh_rule_req();
        snap->prog_running = 0U;

        ok = engine_apply(snap);
        if (ok)
        {
            uint8_t const old_eff = had_valid ? old_mask : 0U;
            uint8_t const diff    = (uint8_t) (s_applied_mask ^ old_eff);

            for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
            {
                uint8_t const bit = (uint8_t) (1U << ch);

                if (0U != (diff & bit))
                {
                    engine_note_relay(snap, (uint8_t) ch, (0U != (snap->relay_safe_mask & bit)), "Safe state");
                }
            }
            engine_record_event(snap, "Safe mode applied");
            APP_PRINT("[APP] Safe mode applied: mask=0x%02X\r\n", (unsigned int) snap->relay_safe_mask);
        }

        return ok ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
    }

    s_safety_active = false;
    ok = engine_apply(snap);
    if (ok)
    {
        uint8_t const old_eff = had_valid ? old_mask : 0U;
        uint8_t const diff    = (uint8_t) (s_applied_mask ^ old_eff);

        for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
        {
            uint8_t const bit = (uint8_t) (1U << ch);

            if (0U != (diff & bit))
            {
                engine_note_relay(snap, (uint8_t) ch, (0U != (s_applied_mask & bit)), "Safe exit");
            }
        }
        engine_record_event(snap, "Safe mode released");
        APP_PRINT("[APP] Safe mode released: mask=0x%02X\r\n", (unsigned int) s_applied_mask);
    }

    return ok ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
}

/*******************************************************************************************************************//**
 * @brief Starts a program when enabled and its AI dependency is satisfied.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_ProgramStart(r_app_snapshot_t * snap, uint8_t index, bool ai_ready)
{
    r_program_info_t * prog;
    uint8_t            removed = 0U;
    char               clock_buf[8];
    char               prefix[28];
    uint32_t           i;
    bool               applied;

    if ((NULL == snap) || (index >= snap->prog_count) || (index >= R_APP_MAX_PROGRAMS))
    {
        return R_APP_OP_INVALID;
    }

    if (s_safety_active)
    {
        return R_APP_OP_INVALID;
    }

    prog = &snap->prog[index];

    if (!prog->enabled)
    {
        prog->state = PGM_DISABLED;
        return R_APP_OP_DISABLED;
    }

    if (prog->uses_ai && (!ai_ready))
    {
        prog->state = PGM_STOPPED;
        engine_copy_str(prog->reason, sizeof(prog->reason), "AI connection lost");
        return R_APP_OP_AI_OFFLINE;
    }

    /* Only one program runs at a time: stop any other running program first. */
    for (i = 0U; i < (uint32_t) snap->prog_count; i++)
    {
        if ((i != (uint32_t) index) && (PGM_RUNNING == snap->prog[i].state))
        {
            snap->prog[i].state = PGM_STOPPED;
            snap->prog[i].reason[0] = '\0';
            removed |= snap->prog[i].relay_mask;
        }
    }

    engine_format_clock(snap, clock_buf, sizeof(clock_buf));
    (void) snprintf(prog->last_run_text, sizeof(prog->last_run_text), "Today %s", clock_buf);
    prog->reason[0] = '\0';
    prog->state     = PGM_RUNNING;

    s_prog_mask = prog->relay_mask;
    engine_refresh_rule_req();
    applied     = engine_apply(snap);

    (void) snprintf(prefix, sizeof(prefix), "%.20s", prog->name);
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        uint8_t const bit = (uint8_t) (1U << i);

        if (0U != (prog->relay_mask & bit))
        {
            engine_note_relay(snap, (uint8_t) i, true, prefix);
        }
        else if (0U != (removed & bit))
        {
            engine_note_relay(snap, (uint8_t) i, false, prefix);
        }
    }

    snap->prog_running = 1U;

    return applied ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
}

/*******************************************************************************************************************//**
 * @brief Stops a running program with the given reason text.
 **********************************************************************************************************************/

r_app_op_result_t R_APP_Engine_ProgramStop(r_app_snapshot_t * snap, uint8_t index, char const * reason)
{
    r_program_info_t * prog;
    uint32_t           i;
    bool               applied;

    if ((NULL == snap) || (index >= snap->prog_count) || (index >= R_APP_MAX_PROGRAMS))
    {
        return R_APP_OP_INVALID;
    }

    prog = &snap->prog[index];
    if (PGM_RUNNING != prog->state)
    {
        return R_APP_OP_INVALID;
    }

    prog->state = PGM_STOPPED;
    engine_copy_str(prog->reason, sizeof(prog->reason), (NULL != reason) ? reason : "");

    s_prog_mask &= (uint8_t) (~prog->relay_mask);
    engine_refresh_rule_req();
    applied      = engine_apply(snap);

    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        uint8_t const bit = (uint8_t) (1U << i);

        if ((0U != (prog->relay_mask & bit)) && (0U == (s_req[R_SRC_RULE] & bit)))
        {
            engine_note_relay(snap, (uint8_t) i, false, "Program stop");
        }
    }

    /* Recompute the running flag from the program table (single-running invariant). */
    snap->prog_running = 0U;
    for (i = 0U; i < (uint32_t) snap->prog_count; i++)
    {
        if (PGM_RUNNING == snap->prog[i].state)
        {
            snap->prog_running = 1U;
            break;
        }
    }

    return applied ? R_APP_OP_OK : R_APP_OP_HW_FAIL;
}

/*******************************************************************************************************************//**
 * @brief Toggles a program enabled flag in the snapshot.
 **********************************************************************************************************************/

void R_APP_Engine_ProgramToggleEnable(r_app_snapshot_t * snap, uint8_t index)
{
    r_program_info_t * prog;

    if ((NULL == snap) || (index >= snap->prog_count) || (index >= R_APP_MAX_PROGRAMS))
    {
        return;
    }

    prog = &snap->prog[index];
    prog->enabled = !prog->enabled;

    if (!prog->enabled)
    {
        if (PGM_RUNNING == prog->state)
        {
            (void) R_APP_Engine_ProgramStop(snap, index, "Disabled by user");
        }
        prog->state = PGM_DISABLED;
    }
    else
    {
        if ((PGM_DISABLED == prog->state) || (PGM_UNCONFIGURED == prog->state))
        {
            prog->state = PGM_READY;
        }
        prog->reason[0] = '\0';
    }
}

/*******************************************************************************************************************//**
 * @brief Stops all AI-dependent programs (e.g. on AI connection loss).
 **********************************************************************************************************************/

void R_APP_Engine_StopAiPrograms(r_app_snapshot_t * snap, char const * reason)
{
    uint32_t i;

    if (NULL == snap)
    {
        return;
    }

    for (i = 0U; i < (uint32_t) snap->prog_count; i++)
    {
        if ((PGM_RUNNING == snap->prog[i].state) && snap->prog[i].uses_ai)
        {
            APP_PRINT("[APP] Program '%s' stopped: %s\r\n", snap->prog[i].name, reason);
            (void) R_APP_Engine_ProgramStop(snap, (uint8_t) i, reason);
        }
    }
}

void R_APP_Engine_ScheduleSet(r_app_snapshot_t * snap,
                              uint8_t relay,
                              uint8_t slot,
                              r_app_sched_field_t field,
                              uint8_t value)
{
    r_schedule_t * sc;
    uint8_t        v = value;

    if ((NULL == snap) || (relay >= R_APP_RELAY_COUNT) || (slot >= R_APP_MAX_SCHEDULES) ||
        (field >= R_APP_SCHED_FIELD_COUNT))
    {
        return;
    }

    sc = &snap->schedule[relay][slot];

    switch (field)
    {
        case R_APP_SCHED_FIELD_DAYS:
        {
            sc->days_mask = (uint8_t) (v & 0x7FU);
            break;
        }

        case R_APP_SCHED_FIELD_ON_H:
        {
            if (v > 23U)
            {
                v = (uint8_t) (v % 24U);
            }
            sc->on_h = v;
            break;
        }

        case R_APP_SCHED_FIELD_ON_M:
        {
            if (v > 59U)
            {
                v = (uint8_t) (v % 60U);
            }
            sc->on_m = v;
            break;
        }

        case R_APP_SCHED_FIELD_OFF_H:
        {
            if (v > 23U)
            {
                v = (uint8_t) (v % 24U);
            }
            sc->off_h = v;
            break;
        }

        case R_APP_SCHED_FIELD_OFF_M:
        {
            if (v > 59U)
            {
                v = (uint8_t) (v % 60U);
            }
            sc->off_m = v;
            break;
        }

        case R_APP_SCHED_FIELD_ENABLED:
        case R_APP_SCHED_FIELD_COUNT:
        default:
        {
            sc->enabled = (0U != v);
            break;
        }
    }
}

/*******************************************************************************************************************//**
 * @brief Runs pure-logic self-tests for the PLC compare/AND helpers.
 **********************************************************************************************************************/

bool R_APP_Engine_SelfTest(void)
{
    static r_app_snapshot_t snap;
    r_ai_rule_t             rule;
    bool                    ok = true;

    ok = ok && engine_compare_value(5U, (uint8_t) R_RULE_CMP_GT, 4U);
    ok = ok && (!engine_compare_value(5U, (uint8_t) R_RULE_CMP_GT, 5U));
    ok = ok && engine_compare_value(3U, (uint8_t) R_RULE_CMP_LT, 5U);
    ok = ok && (!engine_compare_value(0U, (uint8_t) R_RULE_CMP_LT, 5U));
    ok = ok && engine_compare_value(5U, (uint8_t) R_RULE_CMP_EQ, 5U);
    ok = ok && engine_compare_value(5U, (uint8_t) R_RULE_CMP_GE, 5U);
    ok = ok && engine_compare_value(4U, (uint8_t) R_RULE_CMP_LE, 5U);
    ok = ok && (!engine_compare_value(5U, (uint8_t) R_RULE_CMP_NONE, 5U));

    (void) memset(&snap, 0, sizeof(snap));
    (void) memset(&rule, 0, sizeof(rule));
    snap.input_ready = true;
    snap.input_mask  = 0x0005U;
    rule.and_mask    = 0x0005U;
    ok = ok && engine_and_inputs_ok(&snap, &rule);
    rule.and_mask = 0x0007U;
    ok = ok && (!engine_and_inputs_ok(&snap, &rule));
    snap.input_ready = false;
    ok = ok && (!engine_and_inputs_ok(&snap, &rule));
    rule.and_mask = 0U;
    ok = ok && engine_and_inputs_ok(&snap, &rule);
    return ok;
}

/*******************************************************************************************************************//**
 * @brief Resets volatile rule counters/timers and persists the cleared retentive state.
 **********************************************************************************************************************/

void R_APP_Engine_RuleRuntimeReset(void)
{
    (void) memset(s_rule_timer_phase, 0, sizeof(s_rule_timer_phase));
    (void) memset(s_rule_counter, 0, sizeof(s_rule_counter));
    s_ai_rule_cond = 0U;
    s_ai_rule_mask = 0U;
    s_req[R_SRC_RULE] = 0U;
    engine_refresh_rule_req();
    engine_ret_save(); /* Persist cleared retentive state (also resets dirty flags). */
}

void R_APP_Engine_AiRuleSetField(r_app_snapshot_t * snap,
                                 uint8_t rule_index,
                                 r_app_ai_rule_field_t field,
                                 uint32_t value)
{
    r_ai_rule_t * rule;

    if ((NULL == snap) || (rule_index >= R_APP_MAX_AI_RULES) || (field >= R_APP_AI_RULE_FIELD_COUNT))
    {
        return;
    }

    rule = &snap->ai_rule[rule_index];

    switch (field)
    {
        case R_APP_AI_RULE_FIELD_ENABLED:
        {
            rule->enabled = (0U != value);
            if (!rule->enabled)
            {
                s_rule_timer_phase[rule_index] = 0U;
                s_rule_counter[rule_index]     = 0U;
            }
            break;
        }

        case R_APP_AI_RULE_FIELD_MATCH_ID:
        {
            bool const valid_ai    = (R_APP_AI_RULE_ID_ANY == value) || (value <= 255U);
            bool const valid_input = (value >= R_APP_RULE_TARGET_INPUT_LEVEL) &&
                                     (value < (uint32_t) (R_APP_RULE_TARGET_INPUT_OFF + R_APP_RULE_INPUT_COUNT));
            bool const valid_timer = (value >= R_APP_RULE_TARGET_TIMER) &&
                                     (value < (uint32_t) (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT));
            bool const valid_count = (value >= R_APP_RULE_TARGET_COUNTER) &&
                                     (value < (uint32_t) (R_APP_RULE_TARGET_COUNTER + R_APP_RULE_INPUT_COUNT));

            if (valid_ai || valid_input || valid_timer || valid_count)
            {
                rule->match_id = (uint16_t) value;
                s_rule_timer_phase[rule_index] = 0U;
                s_rule_counter[rule_index]     = 0U;
            }
            break;
        }

        case R_APP_AI_RULE_FIELD_MIN_COUNT:
        {
            uint32_t v = value;

            if (0U == v)
            {
                v = 1U;
            }
            if (v > R_APP_AI_RULE_MIN_COUNT_MAX)
            {
                v = R_APP_AI_RULE_MIN_COUNT_MAX;
            }
            rule->min_count = (uint8_t) v;
            break;
        }

        case R_APP_AI_RULE_FIELD_RELAY:
        {
            if (value < R_APP_RELAY_COUNT)
            {
                rule->relay = (uint8_t) value;
            }
            break;
        }

        case R_APP_AI_RULE_FIELD_ACTION:
        {
            if (value <= (uint32_t) R_AI_RULE_ACTION_PULSE)
            {
                rule->action = (r_ai_rule_action_t) value;
            }
            break;
        }

        case R_APP_AI_RULE_FIELD_PULSE_MS:
        {
            uint32_t v = value;

            if (0U == v)
            {
                v = 1U;
            }
            if (v > R_APP_AI_RULE_PULSE_MAX_MS)
            {
                v = R_APP_AI_RULE_PULSE_MAX_MS;
            }
            rule->pulse_ms = v;
            break;
        }

        case R_APP_AI_RULE_FIELD_COMPARE_OP:
        {
            if (value < (uint32_t) R_RULE_CMP_COUNT)
            {
                rule->compare_op = (uint8_t) value;
                s_rule_timer_phase[rule_index] = 0U;
                s_rule_counter[rule_index]     = 0U;
            }
            break;
        }

        case R_APP_AI_RULE_FIELD_COMPARE_VALUE:
        {
            rule->compare_value = (uint8_t) (value & 0xFFUL);
            s_rule_timer_phase[rule_index] = 0U;
            s_rule_counter[rule_index]     = 0U;
            break;
        }

        case R_APP_AI_RULE_FIELD_RETENTIVE:
        {
            rule->retentive = (0U != value);
            s_rule_timer_phase[rule_index] = 0U;
            s_rule_counter[rule_index]     = 0U;
            break;
        }

        case R_APP_AI_RULE_FIELD_AND_MASK:
        {
            rule->and_mask = (uint16_t) (value & 0x0FFFUL);
            break;
        }

        case R_APP_AI_RULE_FIELD_COUNT:
        default:
        {
            break;
        }
    }

    if ((R_APP_AI_RULE_FIELD_ENABLED == field) ||
        (R_APP_AI_RULE_FIELD_MATCH_ID == field) ||
        (R_APP_AI_RULE_FIELD_COMPARE_OP == field) ||
        (R_APP_AI_RULE_FIELD_COMPARE_VALUE == field) ||
        (R_APP_AI_RULE_FIELD_RETENTIVE == field))
    {
        engine_ret_mark(true);
    }
}
