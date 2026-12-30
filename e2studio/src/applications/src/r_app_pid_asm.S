/**********************************************************************************************************
 * @file r_app_pid_asm.S
 * @brief ARM Cortex-M33 (Thumb) assembly port of the TP02 F13 PID helpers (reference implementation).
 *
 * @details
 *  ARM assembly core for the engine PID rules: TP02 (H8/300 assembly) auto-tuning gain
 *  calculations and a positional PID step in fixed point, called from engine_evaluate_pid(). Scaling conventions (counts 0..4000, gains in Q8):
 *    Kp  (TP02 stored units):  P = 569*dT/L, PI = 512*dT/L, PID = 683*dT/L  (equals Kp_engineering * 256)
 *    Ti/Ts (TP02 stored units): 14000*L/Ts with TP02 clamp bands (PI: 32600/32700, PID: 32700/32750, cap 32767)
 *    Td/Ts (TP02 stored units): 128*L/Ts
 *  pid_step_q8 takes engineering Q8 gains (kp_q8, ki_q8 = Kp*Ts/Ti in Q8, kd_q8 = Kp*Td/Ts in Q8),
 *  keeps the integral (sum of error per sample) and previous error in caller-owned state, and
 *  returns the clamped output in counts (0..4000) with conditional-integration anti-windup.
 **********************************************************************************************************/
    .syntax unified
    .cpu cortex-m33
    .thumb

    .global pid_auto_kp_q8
    .global pid_auto_ti_ts
    .global pid_auto_td_ts
    .global pid_step_q8
    .global pid_auto_modify_ms
    .global pid_duty_on
    .global pid_auto_e0
    .global pid_auto_thresholds

/*******************************************************************************
 * int32_t pid_auto_kp_q8(int32_t dead_ms, int32_t rise_ms, int32_t mode)
 *   mode: 0=P (C=569), 1=PI (C=512), 2=PID (C=683). Returns 0 on invalid input.
 ******************************************************************************/
    .type pid_auto_kp_q8, %function
pid_auto_kp_q8:
    cmp     r0, #0
    ble     .Lkp_zero
    cmp     r1, #0
    ble     .Lkp_zero
    cmp     r2, #0
    beq     .Lkp_p
    cmp     r2, #1
    beq     .Lkp_pi
    cmp     r2, #2
    beq     .Lkp_pid
    b       .Lkp_zero
.Lkp_p:
    mov     r2, #569
    b       .Lkp_do
.Lkp_pi:
    mov     r2, #512
    b       .Lkp_do
.Lkp_pid:
    mov     r2, #683
.Lkp_do:
    mul     r3, r1, r2        /* rise * C */
    sdiv    r0, r3, r0        /* / dead_ms */
    bx      lr
.Lkp_zero:
    mov     r0, #0
    bx      lr
    .size pid_auto_kp_q8, .-pid_auto_kp_q8

/*******************************************************************************
 * int32_t pid_auto_ti_ts(int32_t dead_ms, int32_t ts_ms)
 *   TP02 stored (Ti/Ts) = 14000 * L / Ts, clamped to [0, 32767]. Returns 32767 on invalid input.
 ******************************************************************************/
    .type pid_auto_ti_ts, %function
pid_auto_ti_ts:
    cmp     r0, #0
    ble     .Lti_max
    cmp     r1, #0
    ble     .Lti_max
    movw    r3, #14000
    mul     r3, r0, r3        /* 14000 * L */
    sdiv    r0, r3, r1        /* v = 14000 * L / Ts */
    movw    r1, #32000
    cmp     r0, r1
    bhi     .Lti_mid          /* v > 32000 (unsigned; v > 0 here) */
    cmp     r2, #2            /* PID mode? */
    beq     .Lti_band_pid1
    movw    r0, #32600        /* PI band 1 */
    bx      lr
.Lti_band_pid1:
    movw    r0, #32700        /* PID band 1 */
    bx      lr
.Lti_mid:
    movw    r1, #32767
    cmp     r0, r1
    ble     .Lti_band2
    mov     r0, r1            /* cap at 32767 */
    bx      lr
.Lti_band2:
    cmp     r2, #2
    beq     .Lti_band_pid2
    movw    r0, #32700        /* PI band 2 */
    bx      lr
.Lti_band_pid2:
    movw    r0, #32750        /* PID band 2 */
    bx      lr
.Lti_max:
    movw    r0, #32767
    bx      lr
    .size pid_auto_ti_ts, .-pid_auto_ti_ts

/*******************************************************************************
 * int32_t pid_auto_td_ts(int32_t dead_ms, int32_t ts_ms)
 *   TP02 stored (Td/Ts) = 128 * L / Ts. Returns 0 on invalid input.
 ******************************************************************************/
    .type pid_auto_td_ts, %function
pid_auto_td_ts:
    cmp     r0, #0
    ble     .Ltd_zero
    cmp     r1, #0
    ble     .Ltd_zero
    mov     r2, #128
    mul     r3, r0, r2        /* 128 * L */
    sdiv    r0, r3, r1        /* / Ts */
    bx      lr
.Ltd_zero:
    mov     r0, #0
    bx      lr
    .size pid_auto_td_ts, .-pid_auto_td_ts

/*******************************************************************************
 * int32_t pid_step_q8(int32_t sp, int32_t pv, int32_t kp_q8, int32_t ki_q8,
 *                     int32_t kd_q8, int32_t * p_integral, int32_t * p_prev_error)
 *   Positional PID in Q8 gains. Updates *p_integral += e and *p_prev_error = e.
 *   Returns output clamped to [0, 4000] counts.
 ******************************************************************************/
    .type pid_step_q8, %function
pid_step_q8:
    push    {r4-r11, lr}      /* 36 bytes: stack args afterwards at [sp, #36/#40/#44] */
    mov     r4, r0            /* sp */
    mov     r5, r1            /* pv */
    mov     r6, r2            /* kp_q8 */
    mov     r7, r3            /* ki_q8 */
    ldr     r8, [sp, #36]     /* kd_q8 (stack arg 0) */
    ldr     r9, [sp, #40]     /* p_integral (stack arg 1) */
    ldr     r10, [sp, #44]    /* p_prev_error (stack arg 2) */

    sub     r11, r4, r5       /* e = sp - pv */
    ldr     r5, [r9]          /* old integral (r5 pv now dead) */
    add     r4, r5, r11       /* candidate integral (r4 sp now dead) */

    smull   r0, r1, r6, r11   /* acc = kp_q8 * e */
    smull   r2, r3, r7, r4    /* ki_q8 * candidate */
    adds    r0, r0, r2
    adc     r1, r1, r3

    ldr     r12, [r10]        /* prev_error */
    sub     r12, r11, r12     /* deriv = e - prev_error */
    str     r11, [r10]
    smull   r2, r3, r8, r12   /* kd_q8 * deriv */
    adds    r0, r0, r2
    adc     r1, r1, r3

    /* arithmetic >> 8 of the 64-bit accumulator into r0 */
    mov     r0, r0, lsr #8
    orr     r0, r0, r1, lsl #24

    /* Conditional integration (anti-windup): reject the candidate integral when the
     * output saturates in the same direction as the error. */
    movw    r1, #4000
    cmp     r0, r1
    bgt     .Lsat_hi
    cmp     r0, #0
    blt     .Lsat_lo
    str     r4, [r9]          /* unsaturated: accept candidate */
    b       .Ldone
.Lsat_hi:
    cmp     r11, #0
    ble     .Laccept_hi       /* e <= 0 while saturated high: unwinding, accept */
    str     r5, [r9]          /* reject: keep old integral */
    mov     r0, r1
    b       .Ldone
.Laccept_hi:
    str     r4, [r9]
    mov     r0, r1
    b       .Ldone
.Lsat_lo:
    cmp     r11, #0
    bge     .Laccept_lo       /* e >= 0 while saturated low: unwinding, accept */
    str     r5, [r9]          /* reject: keep old integral */
    mov     r0, #0
    b       .Ldone
.Laccept_lo:
    str     r4, [r9]
    mov     r0, #0
.Ldone:
    pop     {r4-r11, pc}
    .size pid_step_q8, .-pid_step_q8

/*******************************************************************************
 * int32_t pid_auto_modify_ms(int32_t raw_ms, int32_t sp, int32_t y0, int32_t reverse)
 *   TP02 modification formulas: positive raw*sp/(sp-y0); reverse raw*(4000-sp)/(y0-sp).
 *   Returns 0 on invalid input (raw <= 0 or denominator <= 0).
 ******************************************************************************/
    .type pid_auto_modify_ms, %function
pid_auto_modify_ms:
    cmp     r0, #0
    ble     .Lmod_zero
    cmp     r3, #0
    bne     .Lmod_rev
    sub     r2, r1, r2        /* denom = sp - y0 */
    mov     r3, r1            /* factor = sp */
    b       .Lmod_do
.Lmod_rev:
    sub     r2, r2, r1        /* denom = y0 - sp */
    movw    r3, #4000
    sub     r3, r3, r1        /* factor = 4000 - sp */
.Lmod_do:
    cmp     r2, #0
    ble     .Lmod_zero
    mul     r0, r0, r3        /* raw * factor (raw < ~500k ms keeps product in int32 range) */
    sdiv    r0, r0, r2
    bx      lr
.Lmod_zero:
    mov     r0, #0
    bx      lr
    .size pid_auto_modify_ms, .-pid_auto_modify_ms

/*******************************************************************************
 * int32_t pid_duty_on(int32_t accum_ms, int32_t period_ms, int32_t output_counts)
 *   Time-proportion decision: 1 when accum*4000 < output*period (relay ON in this window slice).
 ******************************************************************************/
    .type pid_duty_on, %function
pid_duty_on:
    cmp     r1, #0
    ble     .Lduty_off
    movw    r3, #4000
    mul     r0, r0, r3        /* accum * 4000 */
    mul     r2, r2, r1        /* output * period */
    cmp     r0, r2
    blt     .Lduty_on
.Lduty_off:
    mov     r0, #0
    bx      lr
.Lduty_on:
    mov     r0, #1
    bx      lr
    .size pid_duty_on, .-pid_duty_on

/*******************************************************************************
 * int32_t pid_auto_e0(int32_t sp, int32_t y0, int32_t reverse)
 *   Signed initial step error: positive logic (sp - y0), reverse logic (y0 - sp).
 ******************************************************************************/
    .type pid_auto_e0, %function
pid_auto_e0:
    sub     r0, r0, r1        /* sp - y0 */
    cmp     r2, #0
    beq     .Le0_done
    rsb     r0, r0, #0        /* reverse: negate */
.Le0_done:
    bx      lr
    .size pid_auto_e0, .-pid_auto_e0

/*******************************************************************************
 * void pid_auto_thresholds(int32_t y0, int32_t sp, int32_t reverse, int32_t * p_t5, int32_t * p_t50)
 *   TP02 identification thresholds: y0 +/- 5% and +/- 50% of the signed initial step.
 ******************************************************************************/
    .type pid_auto_thresholds, %function
pid_auto_thresholds:
    push    {r4-r7, lr}       /* 20 bytes: stack args afterwards at [sp, #20] */
    mov     r4, r0            /* y0 */
    mov     r5, r1            /* sp */
    mov     r6, r3            /* p_t5 */
    ldr     r7, [sp, #20]     /* p_t50 */

    sub     r0, r1, r0        /* e0 = sp - y0 */
    cmp     r2, #0
    beq     .Lt_ok
    rsb     r0, r0, #0        /* reverse: e0 = y0 - sp (positive in auto-tune) */
.Lt_ok:
    mov     r3, r0            /* keep e0 */
    mov     r1, #5
    mul     r0, r0, r1        /* e0 * 5 */
    mov     r1, #100
    sdiv    r0, r0, r1        /* delta5 = e0*5/100 */
    mov     r1, #2
    sdiv    r1, r3, r1        /* delta50 = e0/2 */
    cmp     r2, #0
    beq     .Lt_pos
    sub     r0, r4, r0        /* reverse: t5 = y0 - delta5 */
    sub     r1, r4, r1        /* reverse: t50 = y0 - delta50 */
    b       .Lt_store
.Lt_pos:
    add     r0, r4, r0        /* t5 = y0 + delta5 */
    add     r1, r4, r1        /* t50 = y0 + delta50 */
.Lt_store:
    str     r0, [r6]
    str     r1, [r7]
    pop     {r4-r7, pc}
    .size pid_auto_thresholds, .-pid_auto_thresholds
