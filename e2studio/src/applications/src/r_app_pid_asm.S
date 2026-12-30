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
    .global pid_clamp_counts
    .global pid_gains_q8
    .global pid_auto_gains_convert
    .global pid_step_velocity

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

/*******************************************************************************
 * int32_t pid_clamp_counts(int32_t v)  -- clamp to the TP02 count range [0, 4000].
 ******************************************************************************/
    .type pid_clamp_counts, %function
pid_clamp_counts:
    cmp     r0, #0
    blt     .Lclamp_lo
    movw    r1, #4000
    cmp     r0, r1
    ble     .Lclamp_done
    mov     r0, r1
    bx      lr
.Lclamp_lo:
    mov     r0, #0
.Lclamp_done:
    bx      lr
    .size pid_clamp_counts, .-pid_clamp_counts

/*******************************************************************************
 * void pid_gains_q8(float kp, float ti_ms, float td_ms, int32_t sample_ms,
 *                   int32_t * p_kp_q8, int32_t * p_ki_q8, int32_t * p_kd_q8)
 *   Convert engineering gains to Q8: kp_q8 = Kp*256, ki_q8 = Kp*256*Ts/Ti, kd_q8 = Kp*256*Td/Ts.
 *   Zero gain terms are emitted when ti_ms/td_ms are not positive. Precondition: sample_ms > 0.
 ******************************************************************************/
    .type pid_gains_q8, %function
pid_gains_q8:
    ldr     r12, .Lpid_const_256
    vmov.f32 s3, r12
    vmul.f32 s3, s0, s3        /* Kp * 256 */
    vcvt.s32.f32 s3, s3
    vmov.f32 r12, s3
    str     r12, [r1]          /* kp_q8 */
    vmov.f32 s4, r0
    vcvt.f32.s32 s4, s4        /* (float) sample_ms */
    vcmp.f32 s1, #0.0
    vmrs    APSR_nzcv, fpscr
    ble     .Lgki_zero
    vmul.f32 s3, s3, s4        /* Kp*256*Ts */
    vdiv.f32 s3, s3, s1        /* / Ti */
    vcvt.s32.f32 s3, s3
    vmov.f32 r12, s3
    str     r12, [r2]
    b       .Lkd
.Lgki_zero:
    mov     r12, #0
    str     r12, [r2]
.Lkd:
    vcmp.f32 s2, #0.0
    vmrs    APSR_nzcv, fpscr
    ble     .Lkd_zero
    ldr     r12, .Lpid_const_256
    vmov.f32 s3, r12
    vmul.f32 s3, s0, s3        /* Kp * 256 */
    vmul.f32 s3, s3, s2        /* * Td */
    vdiv.f32 s3, s3, s4        /* / Ts */
    vcvt.s32.f32 s3, s3
    vmov.f32 r12, s3
    str     r12, [r3]
    bx      lr
.Lkd_zero:
    mov     r12, #0
    str     r12, [r3]
    bx      lr
.Lpid_const_256:
    .word   0x43800000         /* 256.0f */
    .size pid_gains_q8, .-pid_gains_q8

/*******************************************************************************
 * void pid_auto_gains_convert(int32_t kp_raw, int32_t ti_raw, int32_t td_raw, int32_t sample_ms,
 *                             int32_t mode, float * p_kp, float * p_ti_ms, float * p_td_ms)
 *   Convert TP02 stored gain units to engineering floats: kp = kp_raw/256,
 *   ti = (ti_raw/256)*Ts (0 for P mode), td = (td_raw/256)*Ts (0 unless PID mode).
 ******************************************************************************/
    .type pid_auto_gains_convert, %function
pid_auto_gains_convert:
    push    {r4-r9, lr}        /* 28 bytes: stack args afterwards at [sp, #28/#32/#36/#40] */
    mov     r4, r0             /* kp_raw */
    mov     r5, r1             /* ti_raw */
    mov     r6, r2             /* td_raw */
    mov     r7, r3             /* sample_ms */
    ldr     r8, [sp, #28]      /* mode */
    ldr     r9, [sp, #32]      /* p_kp */
    ldr     r12, .Lpid_const_r256
    vmov.f32 s4, r12           /* 1/256 */
    vmov.f32 s3, r4
    vcvt.f32.s32 s3, s3
    vmul.f32 s3, s3, s4        /* kp_raw / 256 */
    vstr    s3, [r9]
    ldr     r9, [sp, #36]      /* p_ti_ms */
    cmp     r8, #0
    beq     .Lgti_zero
    vmov.f32 s3, r5
    vcvt.f32.s32 s3, s3
    vmul.f32 s3, s3, s4
    vmov.f32 s5, r7
    vcvt.f32.s32 s5, s5
    vmul.f32 s3, s3, s5
    vstr    s3, [r9]
    b       .Lgtd
.Lgti_zero:
    mov     r12, #0
    vmov.f32 s3, r12
    vstr    s3, [r9]
.Lgtd:
    ldr     r9, [sp, #40]      /* p_td_ms */
    cmp     r8, #2
    bne     .Lgtd_zero
    vmov.f32 s3, r6
    vcvt.f32.s32 s3, s3
    vmul.f32 s3, s3, s4
    vmov.f32 s5, r7
    vcvt.f32.s32 s5, s5
    vmul.f32 s3, s3, s5
    vstr    s3, [r9]
    b       .Lgdone
.Lgtd_zero:
    mov     r12, #0
    vmov.f32 s3, r12
    vstr    s3, [r9]
.Lgdone:
    pop     {r4-r9, pc}
.Lpid_const_r256:
    .word   0x3A800000         /* 1/256 = 0.00390625f */
    .size pid_auto_gains_convert, .-pid_auto_gains_convert

/*******************************************************************************
 * int32_t pid_step_velocity(int32_t sp, int32_t pv, int32_t kp_stored, int32_t ti_ts_stored,
 *                           int32_t td_ts_stored, int32_t * p_u_prev, int32_t * p_e1, int32_t * p_e2)
 *   TP02 F13 velocity-form PID step (F13_PID_SUB computation):
 *     A0 = kp*(256 + (32767-ti_ts) + td_ts), A1 = kp*(256 + 2*td_ts), A2 = kp*td_ts
 *     du = (A0*e - A1*e(n-1) + A2*e(n-2)) >> 16,  u = u_prev + du (stored unclamped, as TP02),
 *     return value clamped to [0, 4000]. Caller inits *p_u_prev = 2000, *p_e1 = *p_e2 = 0.
 *   Errors are taken as e = sp - pv (caller mirrors SP/PV for reverse logic).
 ******************************************************************************/
    .type pid_step_velocity, %function
pid_step_velocity:
    push    {r4-r11, lr}        /* 36 bytes: stack args td_ts/p_u/p_e1/p_e2 at #36/#40/#44/#48 */
    mov     r5, r2              /* kp_stored */
    mov     r6, r3              /* ti_ts_stored */
    ldr     r7, [sp, #36]       /* td_ts_stored */
    ldr     r8, [sp, #40]       /* p_u_prev */
    ldr     r9, [sp, #44]       /* p_e1 */
    ldr     r10, [sp, #48]      /* p_e2 */
    sub     r4, r0, r1          /* e = sp - pv */

    movw    r2, #32767
    sub     r2, r2, r6          /* 32767 - ti_ts */
    add     r2, r2, r7          /* + td_ts */
    add     r2, r2, #256        /* F0 */
    mul     r11, r5, r2         /* A0 */
    smull   r0, r1, r11, r4     /* acc = A0 * e */

    add     r2, r7, r7
    add     r2, r2, #256
    mul     r11, r5, r2         /* A1 */
    ldr     r12, [r9]           /* e(n-1) */
    smull   r2, r3, r11, r12    /* A1 * e(n-1) */
    subs    r0, r0, r2
    sbcs    r1, r1, r3

    mul     r11, r5, r7         /* A2 */
    ldr     r12, [r10]          /* e(n-2) */
    smull   r2, r3, r11, r12    /* A2 * e(n-2) */
    adds    r0, r0, r2
    adc     r1, r1, r3

    ldr     r3, [r9]            /* history shift: e(n-2) = e(n-1), e(n-1) = e */
    str     r3, [r10]
    str     r4, [r9]

    mov     r2, r0, lsr #16     /* du = acc >> 16 (truncation, as TP02) */
    orr     r2, r2, r1, lsl #16

    ldr     r3, [r8]            /* u(n-1) */
    add     r3, r3, r2          /* u(n) unclamped */
    str     r3, [r8]

    cmp     r3, #0
    blt     .Lvel_zero
    movw    r1, #4000
    cmp     r3, r1
    ble     .Lvel_out
    mov     r3, r1
    b       .Lvel_out
.Lvel_zero:
    mov     r3, #0
.Lvel_out:
    mov     r0, r3
    pop     {r4-r11, pc}
    .size pid_step_velocity, .-pid_step_velocity
