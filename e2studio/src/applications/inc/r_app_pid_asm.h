/*******************************************************************************************************************//**
 * @file r_app_pid_asm.h
 * @brief ARM assembly PID core (TP02 F13-style fixed point) used by the engine PID rules.
 **********************************************************************************************************************/

#ifndef R_APP_PID_ASM_H_
#define R_APP_PID_ASM_H_

#include <stdint.h>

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

#ifdef __cplusplus
}
#endif

#endif /* R_APP_PID_ASM_H_ */
