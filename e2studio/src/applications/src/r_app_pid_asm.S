/**********************************************************************************************************
 * @file r_app_pid_asm.S
 * @brief ARM Cortex-M33 (Thumb) assembly port of the TP02 F13 PID helpers (reference implementation).
 *
 * @details
 *  ARM assembly core for the engine PID rules: TP02 (H8/300 assembly) auto-tuning gain
 *  calculations and a positional PID step in fixed point, called from engine_evaluate_pid(). Scaling conventions (counts 0..4000, gains in Q8):
 *    Kp  (TP02 stored units):  P = 569*dT/L, PI = 512*dT/L, PID = 683*dT/L  (equals Kp_engineering * 256)
 *    Ti/Ts (TP02 stored units): 14000*L/Ts, clamped to 32767 (TP02 clamp bands simplified to a cap)
 *    Td/Ts (TP02 stored units): 128*L/Ts
 *  pid_step_q8 takes engineering Q8 gains (kp_q8, ki_q8 = Kp*Ts/Ti in Q8, kd_q8 = Kp*Td/Ts in Q8),
 *  keeps the integral (sum of error per sample) and previous error in caller-owned state, and
 *  returns the clamped output in counts (0..4000). No anti-windup in this reference step.
 **********************************************************************************************************/
    .syntax unified
    .cpu cortex-m33
    .thumb

    .global pid_auto_kp_q8
    .global pid_auto_ti_ts
    .global pid_auto_td_ts
    .global pid_step_q8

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
    mov     r2, #14000
    mul     r3, r0, r2        /* 14000 * L */
    sdiv    r0, r3, r1        /* / Ts */
    movw    r1, #32767
    cmp     r0, r1
    ble     .Lti_done
    mov     r0, r1
.Lti_done:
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

    ldr     r12, [r9]
    add     r12, r12, r11     /* integral += e */
    str     r12, [r9]

    smull   r0, r1, r6, r11   /* acc = kp_q8 * e (64-bit in r0:r1) */
    smull   r2, r3, r7, r12   /* ki_q8 * integral */
    adds    r0, r0, r2
    adc     r1, r1, r3

    ldr     r2, [r10]         /* prev_error */
    sub     r2, r11, r2       /* deriv = e - prev_error */
    str     r11, [r10]
    smull   r2, r3, r8, r2    /* kd_q8 * deriv: lo=r2 hi=r3 (r2 dead after this) */
    adds    r0, r0, r2
    adc     r1, r1, r3

    /* arithmetic >> 8 of the 64-bit accumulator into r0 */
    mov     r0, r0, lsr #8
    orr     r0, r0, r1, lsl #24

    cmp     r0, #0
    bge     .Lok1
    mov     r0, #0
.Lok1:
    movw    r1, #4000
    cmp     r0, r1
    ble     .Lok2
    mov     r0, r1
.Lok2:

    pop     {r4-r11, pc}
    .size pid_step_q8, .-pid_step_q8
