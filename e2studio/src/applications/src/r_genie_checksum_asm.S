/**********************************************************************************************************
 * @file r_genie_checksum_asm.S
 * @brief ARM assembly cores for the GENIE PC-LINK protocol (checksum + frame feed state machine).
 *
 * @details
 *  Sums payload bytes modulo 256 (low 8 bits), exactly as R_GENIE_Proto_Checksum() did in C.
 *  The caller (r_genie_protocol.c) handles the NULL case; data must be valid when length > 0.
 **********************************************************************************************************/
    .syntax unified
    .cpu cortex-m33
    .thumb

    .global genie_checksum_add
    .global genie_feed_byte_asm

/*******************************************************************************
 * uint8_t genie_checksum_add(uint8_t const * data, uint16_t length)
 ******************************************************************************/
    .type genie_checksum_add, %function
genie_checksum_add:
    mov     r2, #0
    cmp     r1, #0
    beq     .Lg_done
.Lg_loop:
    ldrb    r3, [r0], #1
    add     r2, r2, r3
    subs    r1, r1, #1
    bne     .Lg_loop
.Lg_done:
    and     r0, r2, #0xFF
    bx      lr
    .size genie_checksum_add, .-genie_checksum_add

/*******************************************************************************
 * int32_t genie_feed_byte_asm(r_genie_parser_t * parser, uint8_t byte,
 *                             r_genie_frame_cb_t done_cb, void * p_context)
 *   Byte-at-a-time frame parser (STX...CS(H)CS(L)...ETX), mirroring R_GENIE_Proto_FeedByte():
 *   returns 1 when a valid frame completed (callback invoked), else 0. NULL parser returns 0.
 *   Field offsets locked by _Static_assert in r_genie_protocol.c (payload@0 length@128
 *   in_frame@130 overflow@131, sizeof 132).
 ******************************************************************************/
    .type genie_feed_byte_asm, %function
genie_feed_byte_asm:
    cmp     r0, #0
    beq     .Lgfb_false0
    push    {r4-r11, lr}
    mov     r4, r0              /* parser */
    mov     r5, r1              /* byte */
    mov     r6, r2              /* done_cb */
    mov     r7, r3              /* p_context */
    cmp     r5, #2              /* STX */
    bne     .Lgfb_not_stx
    mov     r12, #1
    strb    r12, [r4, #130]     /* in_frame = true */
    mov     r12, #0
    strb    r12, [r4, #131]     /* overflow = false */
    strh    r12, [r4, #128]     /* length = 0 */
    b       .Lgfb_false
.Lgfb_not_stx:
    ldrb    r0, [r4, #130]      /* in_frame */
    cmp     r0, #0
    beq     .Lgfb_false
    cmp     r5, #3              /* ETX */
    bne     .Lgfb_store
    mov     r12, #0
    strb    r12, [r4, #130]     /* in_frame = false */
    ldrb    r0, [r4, #131]      /* overflow */
    cmp     r0, #0
    bne     .Lgfb_bad
    ldrh    r8, [r4, #128]      /* length */
    cmp     r8, #3
    blo     .Lgfb_bad
    sub     r8, r8, #2          /* data_len */
    add     r0, r4, r8
    ldrb    r0, [r0]            /* payload[data_len] */
    bl      R_GENIE_Proto_HexNibble
    cmp     r0, #0
    blt     .Lgfb_bad
    mov     r9, r0              /* hi */
    add     r0, r4, r8
    ldrb    r0, [r0, #1]        /* payload[data_len+1] */
    bl      R_GENIE_Proto_HexNibble
    cmp     r0, #0
    blt     .Lgfb_bad
    mov     r10, r0             /* lo */
    mov     r0, r4              /* payload */
    mov     r1, r8              /* data_len */
    bl      genie_checksum_add
    mov     r1, r9
    mov     r1, r1, lsl #4
    orr     r1, r1, r10         /* received checksum byte */
    cmp     r1, r0
    bne     .Lgfb_bad
    strh    r8, [r4, #128]      /* length = data_len */
    cmp     r6, #0
    beq     .Lgfb_true
    mov     r0, r4              /* payload */
    mov     r1, r8              /* data_len */
    mov     r2, r7              /* p_context */
    blx     r6
.Lgfb_true:
    mov     r0, #1
    pop     {r4-r11, pc}
.Lgfb_bad:
    mov     r12, #0
    strh    r12, [r4, #128]     /* length = 0 */
.Lgfb_false:
    mov     r0, #0
    pop     {r4-r11, pc}
.Lgfb_store:
    ldrh    r0, [r4, #128]      /* length */
    cmp     r0, #128
    bhs     .Lgfb_overflow
    add     r1, r4, r0
    strb    r5, [r1]            /* payload[length++] = byte */
    add     r0, r0, #1
    strh    r0, [r4, #128]
    b       .Lgfb_false
.Lgfb_overflow:
    mov     r12, #1
    strb    r12, [r4, #131]     /* overflow = true */
    b       .Lgfb_false
.Lgfb_false0:
    mov     r0, #0
    bx      lr
    .size genie_feed_byte_asm, .-genie_feed_byte_asm
