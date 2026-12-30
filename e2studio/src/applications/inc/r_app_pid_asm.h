/*******************************************************************************************************************//**
 * @file r_app_pid_asm.h
 * @brief ARM assembly PID core (TP02 F13-style fixed point) used by the engine PID rules.
 **********************************************************************************************************************/

#ifndef R_APP_PID_ASM_H_
#define R_APP_PID_ASM_H_

#include <stdint.h>

typedef struct st_r_pid_rule r_pid_rule_t;
typedef struct st_r_app_snapshot r_app_snapshot_t;

#ifdef __cplusplus
extern "C" {
#endif

/** TP02 auto-tune Kp in Q8 (Kp_engineering * 256): P=569*dT/L, PI=512*dT/L, PID=683*dT/L. 0 on invalid input. */
int32_t pid_auto_kp_q8(int32_t dead_ms, int32_t rise_ms, int32_t mode);

/** TP02 stored (Ti/Ts) = 14000*L/Ts clamped to 32767. */
int32_t pid_auto_ti_ts(int32_t dead_ms, int32_t ts_ms, int32_t mode);

/** TP02 stored (Td/Ts) = 128*L/Ts. */
int32_t pid_auto_td_ts(int32_t dead_ms, int32_t ts_ms);

/**
 * Positional PID step with Q8 gains (ki_q8 = Kp*Ts/Ti in Q8, kd_q8 = Kp*Td/Ts in Q8).
 * Updates *p_integral (sum of error per sample) and *p_prev_error; returns output clamped to 0..4000 counts.
 */
int32_t pid_step_q8(int32_t sp, int32_t pv, int32_t kp_q8, int32_t ki_q8, int32_t kd_q8,
                    int32_t * p_integral, int32_t * p_prev_error);

/** TP02 modification formula: positive raw*sp/(sp-y0); reverse raw*(4000-sp)/(y0-sp). 0 on invalid input. */
int32_t pid_auto_modify_ms(int32_t raw_ms, int32_t sp, int32_t y0, int32_t reverse);

/** Time-proportion decision: 1 when accum_ms in the ON slice of the output duty window. */
int32_t pid_duty_on(int32_t accum_ms, int32_t period_ms, int32_t output_counts);

/** Signed initial auto-tune step error: (sp - y0), negated for reverse (cooling) logic. */
int32_t pid_auto_e0(int32_t sp, int32_t y0, int32_t reverse);

/** TP02 identification thresholds at 5% and 50% of the signed initial step. */
void pid_auto_thresholds(int32_t y0, int32_t sp, int32_t reverse, int32_t * p_t5, int32_t * p_t50);

/** Clamp a count value to the TP02 range [0, 4000]. */
int32_t pid_clamp_counts(int32_t v);

/** Convert engineering gains to Q8 (ki/kd are zero when ti_ms/td_ms are not positive; sample_ms must be > 0). */
void pid_gains_q8(float kp, float ti_ms, float td_ms, int32_t sample_ms,
                  int32_t * p_kp_q8, int32_t * p_ki_q8, int32_t * p_kd_q8);

/** Convert TP02 stored auto-tune gain raws to engineering floats (kp, ti_ms, td_ms) for the given mode. */
void pid_auto_gains_convert(int32_t kp_raw, int32_t ti_raw, int32_t td_raw, int32_t sample_ms, int32_t mode,
                            float * p_kp, float * p_ti_ms, float * p_td_ms);

/** TP02 velocity-form PID step (A0/A1/A2); *p_u_prev must init to 2000, *p_e1/*p_e2 to 0. Returns clamped output. */
int32_t pid_step_velocity(int32_t sp, int32_t pv, int32_t kp_stored, int32_t ti_ts_stored, int32_t td_ts_stored,
                          int32_t * p_u_prev, int32_t * p_e1, int32_t * p_e2);

/** Full TP02-style PID rule evaluation in assembly (see r_app_pid_asm.S for the layout contract). */
void pid_evaluate_core(r_pid_rule_t * rules, uint32_t count, int32_t const * p_pv_tab, uint32_t elapsed_ms,
                       uint8_t * p_mask, uint8_t * p_active, uint32_t * p_events);

/** Phase-1 PV read (ai[0].product_count clamped to 0..4000); offsets locked by _Static_assert in the engine. */
int32_t pid_read_pv_asm(r_app_snapshot_t const * snap);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_PID_ASM_H_ */
