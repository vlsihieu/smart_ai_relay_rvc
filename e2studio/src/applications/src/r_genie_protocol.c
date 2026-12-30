/*******************************************************************************************************************//**
 * @file r_genie_protocol.c
 * @brief GENIE PC-LINK ASCII frame parser implementation (STX 02h ... checksum HH ETX 03h).
 *
 * @details
 *  Reference: GENIE_COMM.doc / IM3102V15.doc (PC-LINK, 19200 8N1, max 128 bytes, checksum + ETX, timeout 400 ms,
 *  retry 2). Timeout/retry state belongs to the transport layer; this module validates framing/checksum.
 *  Traceability: D1-PROTO-001..003.
 **********************************************************************************************************************/

#include <stddef.h>
#include <string.h>
#include "r_genie_protocol.h"

/* The assembly feed core accesses r_genie_parser_t by hardcoded field offsets. */
_Static_assert(offsetof(r_genie_parser_t, payload) == 0U, "genie asm offset: payload");
_Static_assert(offsetof(r_genie_parser_t, length) == 128U, "genie asm offset: length");
_Static_assert(offsetof(r_genie_parser_t, in_frame) == 130U, "genie asm offset: in_frame");
_Static_assert(offsetof(r_genie_parser_t, overflow) == 131U, "genie asm offset: overflow");
_Static_assert(sizeof(r_genie_parser_t) == 132U, "genie asm offset: sizeof(r_genie_parser_t)");

void R_GENIE_Proto_Init(r_genie_parser_t * parser)
{
    if (NULL == parser)
    {
        return;
    }
    (void) memset(parser, 0, sizeof(*parser));
}

uint8_t R_GENIE_Proto_Checksum(uint8_t const * payload, uint16_t length)
{
    if (NULL == payload)
    {
        return 0U;
    }

    /* ARM assembly core (r_genie_checksum_asm.S): additive sum modulo 256. */
    return genie_checksum_add(payload, length);
}

/*******************************************************************************************************************//**
 * @brief Converts an ASCII hex character to its nibble value (-1 when invalid).
 **********************************************************************************************************************/

int32_t R_GENIE_Proto_HexNibble(uint8_t ascii)
{
    if ((ascii >= (uint8_t) '0') && (ascii <= (uint8_t) '9'))
    {
        return (int32_t) (ascii - (uint8_t) '0');
    }
    if ((ascii >= (uint8_t) 'A') && (ascii <= (uint8_t) 'F'))
    {
        return (int32_t) (ascii - (uint8_t) 'A') + 10;
    }
    if ((ascii >= (uint8_t) 'a') && (ascii <= (uint8_t) 'f'))
    {
        return (int32_t) (ascii - (uint8_t) 'a') + 10;
    }
    return -1;
}

/*******************************************************************************************************************//**
 * @brief Converts a nibble value to its ASCII hex character.
 **********************************************************************************************************************/

uint8_t R_GENIE_Proto_HexChar(uint8_t nibble)
{
    uint8_t const n = (uint8_t) (nibble & 0x0FU);

    if (n < 10U)
    {
        return (uint8_t) ((uint8_t) '0' + n);
    }
    return (uint8_t) ((uint8_t) 'A' + (uint8_t) (n - 10U));
}

uint16_t R_GENIE_Proto_EncodeFrame(uint8_t *       p_buf,
                                   uint16_t        capacity,
                                   uint8_t         prefix,
                                   uint8_t const * p_body,
                                   uint16_t        body_length)
{
    uint16_t frame_length;
    uint8_t  checksum;

    if ((NULL == p_buf) || (NULL == p_body) || (0U == body_length))
    {
        return 0U;
    }

    frame_length = (uint16_t) (body_length + 5U); /* STX + prefix + CS(H) + CS(L) + ETX. */
    if ((capacity < frame_length) || (frame_length > (R_GENIE_PROTO_MAX_PAYLOAD + 2U)))
    {
        return 0U;
    }

    p_buf[0] = R_GENIE_PROTO_STX;
    p_buf[1] = prefix;
    (void) memcpy(&p_buf[2], p_body, (size_t) body_length);

    /* GENIE_COMM/IM3102V15 CMS example: checksum sums STX + prefix + body (low 8 bits). */
    checksum                  = (uint8_t) ((uint32_t) R_GENIE_PROTO_STX +
                                 (uint32_t) R_GENIE_Proto_Checksum(&p_buf[1], (uint16_t) (body_length + 1U)));
    p_buf[body_length + 2U]   = R_GENIE_Proto_HexChar((uint8_t) (checksum >> 4U));
    p_buf[body_length + 3U]   = R_GENIE_Proto_HexChar((uint8_t) (checksum & 0x0FU));
    p_buf[body_length + 4U]   = R_GENIE_PROTO_ETX;

    return frame_length;
}

uint16_t R_GENIE_Proto_EncodeResponse(uint8_t *       p_buf,
                                      uint16_t        capacity,
                                      uint8_t const * p_body,
                                      uint16_t        body_length)
{
    return R_GENIE_Proto_EncodeFrame(p_buf, capacity, R_GENIE_PROTO_PREFIX_RESPONSE, p_body, body_length);
}

/*******************************************************************************************************************//**
 * @brief Encodes a GENIE error frame into p_buf; returns frame length (0 on failure).
 **********************************************************************************************************************/

uint16_t R_GENIE_Proto_EncodeError(uint8_t * p_buf, uint16_t capacity, uint8_t error_code)
{
    uint8_t const body[1] = { error_code };

    return R_GENIE_Proto_EncodeFrame(p_buf, capacity, R_GENIE_PROTO_PREFIX_ERROR, body, 1U);
}

bool R_GENIE_Proto_FeedByte(r_genie_parser_t *  parser,
                            uint8_t             byte,
                            r_genie_frame_cb_t  done_cb,
                            void *              p_context)
{
    /* ARM assembly core (r_genie_checksum_asm.S): same state machine, NULL parser returns false there. */
    return (0 != genie_feed_byte_asm(parser, byte, done_cb, p_context));
}
