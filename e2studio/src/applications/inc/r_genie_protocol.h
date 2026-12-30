/*******************************************************************************************************************//**
 * @file r_genie_protocol.h
 * @brief GENIE PC-LINK ASCII frame parser (STX ... checksum(2 ASCII hex) ETX) for RS485/USB/Web bridge.
 *
 * @details Traceability: D1-PROTO-001 frame parser state machine, D1-PROTO-002 checksum/validation,
 *          D1-PROTO-003 command bytes helper. Parser only; command handler is wired in the communication layer.
 **********************************************************************************************************************/

#ifndef R_GENIE_PROTOCOL_H_
#define R_GENIE_PROTOCOL_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define R_GENIE_PROTO_STX            (0x02U)
#define R_GENIE_PROTO_ETX            (0x03U)
#define R_GENIE_PROTO_MAX_PAYLOAD    (128U) /**< Reference max frame 128 bytes. */

/** Parser instance (caller-owned, no dynamic allocation). */
typedef struct st_r_genie_parser
{
    uint8_t  payload[R_GENIE_PROTO_MAX_PAYLOAD];
    uint16_t length;
    bool     in_frame;
    bool     overflow;
} r_genie_parser_t;

/** Frame-complete callback: payload excludes STX, checksum bytes and ETX. */
typedef void (*r_genie_frame_cb_t)(uint8_t const * payload, uint16_t length, void * p_context);

/** D1-PROTO-001: reset parser state. */
void R_GENIE_Proto_Init(r_genie_parser_t * parser);

/** D1-PROTO-002: additive checksum over payload bytes (low 8 bits). */
uint8_t R_GENIE_Proto_Checksum(uint8_t const * payload, uint16_t length);

/** ARM assembly frame-feed core behind R_GENIE_Proto_FeedByte (1 = valid frame dispatched). */
int32_t genie_feed_byte_asm(r_genie_parser_t * parser, uint8_t byte, r_genie_frame_cb_t done_cb, void * p_context);

/** ARM assembly additive-checksum core (sum modulo 256); data must be valid when length > 0. */
uint8_t genie_checksum_add(uint8_t const * data, uint16_t length);

/** D1-PROTO-002: parse ASCII hex nibble; returns 0..15 or -1 on invalid char. */
int32_t R_GENIE_Proto_HexNibble(uint8_t ascii);

/**
 * D1-PROTO-001: feed one byte. Returns true when a valid frame was completed and done_cb was invoked.
 * Malformed frame/checksum is dropped (returns false); parser automatically re-arms on next STX.
 */
bool R_GENIE_Proto_FeedByte(r_genie_parser_t *  parser,
                            uint8_t             byte,
                            r_genie_frame_cb_t  done_cb,
                            void *              p_context);

/** Frame type prefixes (GENIE_COMM.doc protocol format): '?' request, '#' response, '%' error. */
#define R_GENIE_PROTO_PREFIX_REQUEST   ((uint8_t) '?')
#define R_GENIE_PROTO_PREFIX_RESPONSE  ((uint8_t) '#')
#define R_GENIE_PROTO_PREFIX_ERROR     ((uint8_t) '%')

/** GENIE ASCII error codes (GENIE_COMM.doc section 5). */
#define R_GENIE_ERR_FRAME             ((uint8_t) '1') /**< Frame/checksum/command error. */
#define R_GENIE_ERR_RUN_DISABLED      ((uint8_t) '2') /**< Command disabled while PLC is in RUN mode. */
#define R_GENIE_ERR_SECRET_DISABLED   ((uint8_t) '3') /**< Command disabled in secret (maintenance) mode. */
#define R_GENIE_ERR_VALUE_RANGE       ((uint8_t) '4') /**< Data value out of range. */
#define R_GENIE_ERR_ROM               ((uint8_t) '5') /**< GENIE system ROM error (reserved, not emitted). */
#define R_GENIE_ERR_RTC_ABSENT        ((uint8_t) '6') /**< RTC absent / invalid clock (BW R stage with no valid DS1307 time). */

/** D1-PROTO-004: uppercase ASCII hex char for one nibble (0..15; values above 15 wrap via low nibble). */
uint8_t R_GENIE_Proto_HexChar(uint8_t nibble);

/**
 * D1-PROTO-004: build a complete frame STX prefix body CS(H) CS(L) ETX.
 * Checksum covers STX + prefix + body (IM3102V15 CMS worked example ex. 02+3F+01+01+82+84=49H).
 * Total frame length is body_length + 5 and must not exceed R_GENIE_PROTO_MAX_PAYLOAD + separators.
 * Returns the frame length, or 0 when the arguments/capacity are invalid.
 */
uint16_t R_GENIE_Proto_EncodeFrame(uint8_t *        p_buf,
                                   uint16_t         capacity,
                                   uint8_t          prefix,
                                   uint8_t const *  p_body,
                                   uint16_t         body_length);

/** D1-PROTO-004: build a response frame (prefix '#') from a command body such as "MR01021". */
uint16_t R_GENIE_Proto_EncodeResponse(uint8_t *       p_buf,
                                      uint16_t        capacity,
                                      uint8_t const * p_body,
                                      uint16_t        body_length);

/** D1-PROTO-004: build an error frame (prefix '%', one ASCII error code byte). */
uint16_t R_GENIE_Proto_EncodeError(uint8_t * p_buf, uint16_t capacity, uint8_t error_code);

#ifdef __cplusplus
}
#endif

#endif /* R_GENIE_PROTOCOL_H_ */
