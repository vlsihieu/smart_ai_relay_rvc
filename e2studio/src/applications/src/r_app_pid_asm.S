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
    .global pid_evaluate_core
    .global pid_read_pv_asm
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

/*******************************************************************************
 * void pid_evaluate_core(r_pid_rule_t * rules, uint32_t count, int32_t const * p_pv_tab, uint32_t elapsed_ms,
 *                        uint8_t * p_mask, uint8_t * p_active, uint32_t * p_events)
 *   p_pv_tab[source] supplies the PV per rule (0=AI count, 1=GENIE analog, 2=ADC; invalid index falls back to 0).
 *   TP02 F13-style per-rule evaluation: disabled reset, manual override, auto-tune state
 *   machine (5%/50% crossings, TP02 modification + gain calls) and normal velocity-form PID
 *   via pid_step_velocity, then relay hysteresis (out_mode 1) or time-proportion duty.
 *   Field offsets mirror r_pid_rule_t in r_app_model.h (locked by _Static_assert in
 *   r_app_engine.c): enabled0 pv1 mode2 reverse3 relay4 setpoint8 kp12 ti16 td20
 *   sample24 period28 autotune32 state33 output44 sample_acc48 window_acc52 auto_el56
 *   y0@60 dead64 u_prev68 e1@72 e2@76 out_mode80 relay_hi84 relay_lo88 manual92
 *   manual_out96 relay_on100 rise104, sizeof 108.
 *   Events (3 bits per rule): 1 autotune start, 2 done, 3 bad identification, 4 step too small.
 ******************************************************************************/
    .type pid_evaluate_core, %function
pid_evaluate_core:
    push    {r4-r12, lr}        /* 40 bytes */
    sub     sp, sp, #40         /* temps: 0 sp_counts, 4 t5, 8 t50, 12 kp_q8, 16 ki_q8, 20 kd_q8, 24 count, 28 sample, 32 cur_pv */
    mov     r4, r0              /* rules */
    mov     r5, r2              /* p_pv_tab */
    mov     r6, r3              /* elapsed_ms */
    str     r1, [sp, #24]       /* count */
    mov     r7, #0              /* i */
    mov     r8, #0              /* mask */
    mov     r9, #0              /* active */
    mov     r10, #0             /* events */
    mov     r11, r4             /* rule ptr */
.Lcore_loop:
    ldr     r0, [sp, #24]
    cmp     r7, r0
    bhs     .Lcore_end
    /* enabled / relay valid? */
    ldrb    r0, [r11, #0]
    cmp     r0, #0
    beq     .Lcore_disable
    ldrb    r0, [r11, #4]
    cmp     r0, #8
    bhs     .Lcore_disable
    b       .Lcore_enabled
.Lcore_disable:
    mov     r12, #0
    strb    r12, [r11, #33]     /* state = IDLE */
    strb    r12, [r11, #32]     /* autotune = false */
    vmov.f32 s0, r12
    vstr    s0, [r11, #36]      /* integral = 0 */
    vstr    s0, [r11, #40]      /* prev_error = 0 */
    movw    r12, #2000
    str     r12, [r11, #68]     /* u_prev = 2000 */
    mov     r12, #0
    str     r12, [r11, #72]     /* e1 = 0 */
    str     r12, [r11, #76]     /* e2 = 0 */
    strb    r12, [r11, #100]    /* relay_on = false */
    vmov.f32 s0, r12
    vstr    s0, [r11, #44]      /* output = 0 */
    mov     r12, #0
    str     r12, [r11, #48]     /* sample_accum = 0 */
    str     r12, [r11, #52]     /* window_accum = 0 */
    str     r12, [r11, #56]     /* auto_elapsed = 0 */
    b       .Lcore_next
.Lcore_enabled:
    mov     r12, #1
    mov     r12, r12, lsl r7
    orr     r9, r9, r12         /* active |= 1<<i */
    ldr     r0, [r11, #8]       /* setpoint */
    bl      pid_clamp_counts
    str     r0, [sp, #0]        /* sp_counts */
    ldrb    r0, [r11, #1]         /* pv_source */
    cmp     r0, #2
    ble     .Lcore_pv_ok
    mov     r0, #0
.Lcore_pv_ok:
    ldr     r12, [r5, r0, lsl #2]
    str     r12, [sp, #32]        /* cur_pv */
    ldr     r0, [r11, #24]      /* sample_ms */
    cmp     r0, #0
    bne     .Lcore_sample_ok
    mov     r0, #100
.Lcore_sample_ok:
    str     r0, [sp, #28]       /* sample_ms slot */
    ldr     r0, [r11, #48]
    add     r0, r0, r6
    str     r0, [r11, #48]      /* sample_accum += elapsed */
    ldr     r0, [r11, #52]
    add     r0, r0, r6
    str     r0, [r11, #52]      /* window_accum += elapsed */
    ldrb    r0, [r11, #33]
    cmp     r0, #0
    beq     .Lcore_acc_done
    ldr     r0, [r11, #56]
    add     r0, r0, r6
    str     r0, [r11, #56]      /* auto_elapsed += elapsed */
.Lcore_acc_done:
    /* manual mode: forced output, no compute */
    ldrb    r0, [r11, #92]
    cmp     r0, #0
    beq     .Lcore_not_manual
    ldr     r0, [r11, #96]      /* manual_output */
    bl      pid_clamp_counts
    vmov.f32 s0, r0
    vcvt.f32.s32 s0, s0
    vstr    s0, [r11, #44]      /* output */
    b       .Lcore_duty
.Lcore_not_manual:
    /* auto-tune trigger */
    ldrb    r0, [r11, #32]      /* autotune */
    cmp     r0, #0
    beq     .Lcore_no_trigger
    ldrb    r0, [r11, #33]      /* state */
    cmp     r0, #0
    bne     .Lcore_no_trigger
    ldr     r0, [sp, #0]        /* sp_counts */
    ldr     r1, [sp, #32]       /* cur_pv */
    ldrb    r2, [r11, #3]       /* reverse */
    bl      pid_auto_e0
    cmp     r0, #20
    ble     .Lcore_trig_abort
    str     r5, [r11, #60]      /* auto_y0 = pv */
    mov     r12, #0
    str     r12, [r11, #56]     /* auto_elapsed = 0 */
    vmov.f32 s0, r12
    vstr    s0, [r11, #36]      /* integral = 0 */
    vstr    s0, [r11, #40]      /* prev_error = 0 */
    movw    r12, #2000
    str     r12, [r11, #68]     /* u_prev = 2000 */
    mov     r12, #0
    str     r12, [r11, #72]     /* e1 = 0 */
    str     r12, [r11, #76]     /* e2 = 0 */
    mov     r12, #1
    strb    r12, [r11, #33]     /* state = WAIT5 */
    add     r12, r7, r7
    add     r12, r12, r7        /* i*3 */
    mov     r0, #1
    mov     r0, r0, lsl r12
    orr     r10, r10, r0        /* event: start */
    b       .Lcore_no_trigger
.Lcore_trig_abort:
    mov     r12, #0
    strb    r12, [r11, #32]     /* autotune = false */
    add     r12, r7, r7
    add     r12, r12, r7
    mov     r0, #4
    mov     r0, r0, lsl r12
    orr     r10, r10, r0        /* event: step too small */
.Lcore_no_trigger:
    ldrb    r0, [r11, #33]      /* state */
    cmp     r0, #0
    beq     .Lcore_normal
    /* auto-tuning: full output */
    ldr     r12, .Lcore_const_4000
    vmov.f32 s0, r12
    vstr    s0, [r11, #44]      /* output = 4000 */
    ldr     r0, [r11, #48]      /* sample_accum */
    ldr     r1, [sp, #28]       /* sample_ms */
    cmp     r0, r1
    blo     .Lcore_duty
    ldr     r0, [r11, #60]      /* y0 */
    ldr     r1, [sp, #0]        /* sp_counts */
    ldrb    r2, [r11, #3]       /* reverse */
    add     r3, sp, #4          /* &t5 */
    add     r12, sp, #8         /* &t50 */
    str     r12, [sp, #-4]!
    bl      pid_auto_thresholds
    add     sp, sp, #4
    ldrb    r3, [r11, #33]      /* state */
    cmp     r3, #1
    bne     .Lcore_wait50
    ldr     r0, [sp, #4]        /* t5 */
    ldrb    r2, [r11, #3]       /* reverse */
    cmp     r2, #0
    beq     .Lcore_w5_pos
    ldr     r12, [sp, #32]
    cmp     r12, r0
    bhi     .Lcore_sample_reset  /* reverse: pv > t5 not crossed */
    b       .Lcore_w5_hit
.Lcore_w5_pos:
    ldr     r12, [sp, #32]
    cmp     r12, r0
    blt     .Lcore_sample_reset  /* pv < t5 not crossed */
.Lcore_w5_hit:
    ldr     r0, [r11, #56]      /* auto_elapsed */
    ldr     r1, [sp, #0]        /* sp_counts */
    ldr     r2, [r11, #60]      /* y0 */
    ldrb    r3, [r11, #3]       /* reverse */
    bl      pid_auto_modify_ms
    cmp     r0, #1
    bge     .Lcore_dead_ok
    mov     r0, #1
.Lcore_dead_ok:
    str     r0, [r11, #64]      /* auto_dead_ms */
    mov     r12, #2
    strb    r12, [r11, #33]     /* state = WAIT50 */
    b       .Lcore_sample_reset
.Lcore_wait50:
    cmp     r3, #2
    bne     .Lcore_sample_reset
    ldr     r0, [sp, #8]        /* t50 */
    ldrb    r2, [r11, #3]       /* reverse */
    cmp     r2, #0
    beq     .Lcore_w50_pos
    ldr     r12, [sp, #32]
    cmp     r12, r0
    bhi     .Lcore_sample_reset
    b       .Lcore_w50_hit
.Lcore_w50_pos:
    ldr     r12, [sp, #32]
    cmp     r12, r0
    blt     .Lcore_sample_reset
.Lcore_w50_hit:
    ldr     r0, [r11, #56]      /* auto_elapsed */
    ldr     r1, [sp, #0]        /* sp_counts */
    ldr     r2, [r11, #60]      /* y0 */
    ldrb    r3, [r11, #3]       /* reverse */
    bl      pid_auto_modify_ms  /* r0 = total_mod */
    ldr     r1, [r11, #64]      /* dead */
    sub     r2, r0, r1          /* rise = total - dead */
    str     r2, [r11, #104]     /* auto_rise_ms */
    cmp     r1, #1
    blt     .Lcore_abort_id
    cmp     r2, #0
    ble     .Lcore_abort_id
    mov     r0, r1              /* dead */
    mov     r1, r2              /* rise */
    ldrb    r2, [r11, #2]       /* mode */
    bl      pid_auto_kp_q8      /* r0 = kp_raw */
    str     r0, [sp, #12]
    ldr     r0, [r11, #64]      /* dead */
    ldr     r1, [sp, #28]       /* sample_ms */
    ldrb    r2, [r11, #2]       /* mode */
    bl      pid_auto_ti_ts      /* r0 = ti_raw */
    str     r0, [sp, #16]
    ldr     r0, [r11, #64]      /* dead */
    ldr     r1, [sp, #28]       /* sample_ms */
    bl      pid_auto_td_ts      /* r0 = td_raw */
    str     r0, [sp, #20]
    ldr     r0, [sp, #12]       /* kp_raw */
    ldr     r1, [sp, #16]       /* ti_raw */
    ldr     r2, [sp, #20]       /* td_raw */
    ldr     r3, [sp, #28]       /* sample_ms */
    add     r12, r11, #20
    str     r12, [sp, #-4]!     /* &td_ms */
    add     r12, r11, #16
    str     r12, [sp, #-4]!     /* &ti_ms */
    add     r12, r11, #12
    str     r12, [sp, #-4]!     /* &kp */
    ldrb    r12, [r11, #2]
    str     r12, [sp, #-4]!     /* mode */
    bl      pid_auto_gains_convert
    add     sp, sp, #16
    add     r12, r7, r7
    add     r12, r12, r7
    mov     r0, #2
    mov     r0, r0, lsl r12
    orr     r10, r10, r0        /* event: done */
    b       .Lcore_complete
.Lcore_abort_id:
    add     r12, r7, r7
    add     r12, r12, r7
    mov     r0, #3
    mov     r0, r0, lsl r12
    orr     r10, r10, r0        /* event: bad identification */
.Lcore_complete:
    mov     r12, #0
    strb    r12, [r11, #32]     /* autotune = false */
    strb    r12, [r11, #33]     /* state = IDLE */
    vmov.f32 s0, r12
    vstr    s0, [r11, #36]      /* integral = 0 */
    vstr    s0, [r11, #40]      /* prev_error = 0 */
    movw    r12, #2000
    str     r12, [r11, #68]     /* u_prev = 2000 */
    mov     r12, #0
    str     r12, [r11, #72]     /* e1 = 0 */
    str     r12, [r11, #76]     /* e2 = 0 */
    str     r12, [r11, #52]     /* window_accum = 0 */
.Lcore_sample_reset:
    mov     r12, #0
    str     r12, [r11, #48]     /* sample_accum = 0 */
    b       .Lcore_duty
.Lcore_normal:
    ldr     r0, [r11, #48]      /* sample_accum */
    ldr     r1, [sp, #28]       /* sample_ms */
    cmp     r0, r1
    blo     .Lcore_duty
    vldr    s0, [r11, #12]      /* kp */
    vldr    s1, [r11, #16]      /* ti_ms */
    vldr    s2, [r11, #20]      /* td_ms */
    ldr     r0, [sp, #28]       /* sample_ms */
    add     r1, sp, #12         /* &kp_q8 */
    add     r2, sp, #16         /* &ki_q8 */
    add     r3, sp, #20         /* &kd_q8 */
    bl      pid_gains_q8
    ldrb    r0, [r11, #3]       /* reverse */
    cmp     r0, #0
    beq     .Lcore_fwd
    movw    r0, #4000
    ldr     r1, [sp, #0]        /* sp_counts */
    sub     r2, r0, r1          /* sp_i = 4000 - sp */
    ldr     r12, [sp, #32]
    sub     r3, r0, r12         /* pv_i = 4000 - cur_pv */
    b       .Lcore_step_call
.Lcore_fwd:
    ldr     r2, [sp, #0]        /* sp_i = sp_counts */
    ldr     r3, [sp, #32]       /* pv_i = cur_pv */
.Lcore_step_call:
    mov     r0, r2              /* sp_i */
    mov     r1, r3              /* pv_i */
    ldr     r2, [sp, #12]       /* kp_q8 */
    ldr     r3, [sp, #16]       /* ki_q8 */
    add     r12, r11, #76
    str     r12, [sp, #-4]!     /* &e2 */
    add     r12, r11, #72
    str     r12, [sp, #-4]!     /* &e1 */
    add     r12, r11, #68
    str     r12, [sp, #-4]!     /* &u_prev */
    ldr     r12, [sp, #8]       /* kd_q8 slot (frame offset 20, minus 3 pushes * 4) */
    str     r12, [sp, #-4]!     /* kd_q8 (stack arg 0 of pid_step_velocity) */
    bl      pid_step_velocity
    add     sp, sp, #16
    vmov.f32 s0, r0
    vcvt.f32.s32 s0, s0
    vstr    s0, [r11, #44]      /* output */
    mov     r12, #0
    str     r12, [r11, #48]     /* sample_accum = 0 */
.Lcore_duty:
    ldrb    r0, [r11, #80]      /* out_mode */
    cmp     r0, #1
    beq     .Lcore_hyst
    /* time-proportion: wrap window, then duty decision */
    ldr     r0, [r11, #52]      /* window_accum */
    ldr     r1, [r11, #28]      /* period_ms field */
    cmp     r1, #0
    bne     .Lcore_wrap_chk
    movw    r1, #2000
.Lcore_wrap_chk:
    cmp     r0, r1
    blo     .Lcore_wrap_done
.Lcore_wrap_loop:
    sub     r0, r0, r1
    cmp     r0, r1
    bhs     .Lcore_wrap_loop
    str     r0, [r11, #52]
.Lcore_wrap_done:
    ldr     r0, [r11, #52]      /* accum */
    ldr     r1, [r11, #28]      /* period field */
    cmp     r1, #0
    bne     .Lcore_period_ok
    movw    r1, #2000
.Lcore_period_ok:
    vldr    s0, [r11, #44]      /* output */
    ldr     r12, .Lcore_const_05
    vmov.f32 s1, r12
    vadd.f32 s0, s0, s1
    vcvt.s32.f32 s0, s0
    vmov.f32 r2, s0             /* output counts */
    bl      pid_duty_on
    cmp     r0, #0
    beq     .Lcore_next
    b       .Lcore_set_mask
.Lcore_hyst:
    vldr    s0, [r11, #44]      /* output */
    ldr     r0, [r11, #84]      /* relay_hi */
    vmov.f32 s1, r0
    vcvt.f32.s32 s1, s1
    vcmp.f32 s0, s1
    vmrs    APSR_nzcv, fpscr
    bge     .Lcore_hyst_on
    ldr     r0, [r11, #88]      /* relay_lo */
    vmov.f32 s1, r0
    vcvt.f32.s32 s1, s1
    vcmp.f32 s0, s1
    vmrs    APSR_nzcv, fpscr
    ble     .Lcore_hyst_off
    b       .Lcore_hyst_check
.Lcore_hyst_on:
    mov     r12, #1
    strb    r12, [r11, #100]    /* relay_on = true */
    b       .Lcore_hyst_check
.Lcore_hyst_off:
    mov     r12, #0
    strb    r12, [r11, #100]    /* relay_on = false */
.Lcore_hyst_check:
    ldrb    r0, [r11, #100]
    cmp     r0, #0
    beq     .Lcore_next
.Lcore_set_mask:
    ldrb    r0, [r11, #4]       /* relay */
    mov     r1, #1
    mov     r1, r1, lsl r0
    orr     r8, r8, r1
.Lcore_next:
    add     r11, r11, #104      /* next rule (sizeof r_pid_rule_t) */
    add     r7, r7, #1
    ldr     r0, [sp, #24]       /* count */
    cmp     r7, r0
    blo     .Lcore_loop
.Lcore_end:
    ldr     r0, [sp, #80]       /* p_mask */
    strb    r8, [r0]
    ldr     r0, [sp, #84]       /* p_active */
    strb    r9, [r0]
    ldr     r0, [sp, #88]       /* p_events */
    str     r10, [r0]
    add     sp, sp, #40
    pop     {r4-r12, pc}
.Lcore_const_4000:
    .word   0x457A0000          /* 4000.0f */
.Lcore_const_05:
    .word   0x3F000000          /* 0.5f */
    .size pid_evaluate_core, .-pid_evaluate_core

/*******************************************************************************
 * int32_t pid_read_pv_asm(r_app_snapshot_t const * snap)
 *   Phase-1 PV read: ai[0].product_count clamped to [0, 4000] (0 when no AI module).
 *   Offsets locked by _Static_assert in r_app_engine.c (ai_count@4724, ai@3108, product_count@400).
 ******************************************************************************/
    .type pid_read_pv_asm, %function
pid_read_pv_asm:
    movw    r1, #4724
    ldrb    r1, [r0, r1]        /* snap->ai_count */
    cmp     r1, #0
    beq     .Lpv_zero
    ldr     r0, [r0, #3508]     /* snap->ai[0].product_count (3108 + 400) */
    movw    r1, #4000
    cmp     r0, r1
    bhi     .Lpv_sat
    bx      lr
.Lpv_sat:
    mov     r0, r1
    bx      lr
.Lpv_zero:
    mov     r0, #0
    bx      lr
    .size pid_read_pv_asm, .-pid_read_pv_asm
