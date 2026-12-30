/**********************************************************************************************************
 * @file r_storage_crc_asm.S
 * @brief ARM assembly CRC-32 (IEEE 802.3, reflected, poly 0xEDB88320) core for the storage layer.
 *
 * @details
 *  Bitwise equivalent of the previous C implementation in R_APP_Storage_Crc32():
 *  crc = 0xFFFFFFFF; per byte crc ^= byte, then 8x (crc&1 ? (crc>>1)^poly : crc>>1); return ~crc.
 *  NULL data returns 0, matching the C wrapper contract. Check value: "123456789" -> 0xCBF43926.
 **********************************************************************************************************/
    .syntax unified
    .cpu cortex-m33
    .thumb

    .global storage_crc32_asm

/*******************************************************************************
 * uint32_t storage_crc32_asm(uint8_t const * data, uint32_t length)
 ******************************************************************************/
    .type storage_crc32_asm, %function
storage_crc32_asm:
    cmp     r0, #0
    beq     .Lc_null
    push    {r4, lr}
    ldr     r4, .Lc_poly
    mvn     r2, #0            /* crc = 0xFFFFFFFF */
    cmp     r1, #0
    beq     .Lc_fin
.Lc_byte:
    ldrb    r3, [r0], #1
    eor     r2, r2, r3        /* crc ^= byte */
    mov     r3, #8
.Lc_bit:
    tst     r2, #1
    beq     .Lc_shift
    eor     r2, r2, r4        /* crc ^= poly (before shift, as in the C version) */
.Lc_shift:
    lsr     r2, r2, #1
    subs    r3, r3, #1
    bne     .Lc_bit
    subs    r1, r1, #1
    bne     .Lc_byte
.Lc_fin:
    mvn     r0, r2            /* return ~crc */
    pop     {r4, pc}
.Lc_null:
    mov     r0, #0
    bx      lr
.Lc_poly:
    .word   0xEDB88320
    .size storage_crc32_asm, .-storage_crc32_asm
