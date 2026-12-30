/**********************************************************************************************************
 * @file r_genie_checksum_asm.S
 * @brief ARM assembly additive checksum core for the GENIE PC-LINK protocol.
 *
 * @details
 *  Sums payload bytes modulo 256 (low 8 bits), exactly as R_GENIE_Proto_Checksum() did in C.
 *  The caller (r_genie_protocol.c) handles the NULL case; data must be valid when length > 0.
 **********************************************************************************************************/
    .syntax unified
    .cpu cortex-m33
    .thumb

    .global genie_checksum_add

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
