/*******************************************************************************************************************//**
 * @file r_app_genie.c
 * @brief GENIE PC-LINK transport glue + command dispatcher (D1-PROTO-004, D3-PROTO-004).
 *
 * @details
 *  Frame format (GENIE_COMM.doc): request STX '?' COMMAND CS(H) CS(L) ETX, response STX '#' ... ETX,
 *  error STX '%' ASCII-code CS(H) CS(L) ETX. Checksum = low byte of the byte sum from STX to the
 *  checksum chars (STX and prefix included), rendered as two uppercase ASCII hex digits.
 *
 *  Command mapping to this product (8 relays Q1..Q8, inputs X1..X12, programs, AI/PLC rules, DS1307):
 *   - MR/ST/RU : RUN/STOP follows program running state; RU posts PROGRAM_START (selected), ST posts
 *                PROGRAM_STOP (running) through the runtime command queue.
 *   - CR/CW    : Q reads relay_mask, CW Q..Q8 posts RELAY_MANUAL; I reads input_mask; T/C coils report an
 *                enabled timer/counter rule; R1 reports rtc_valid; G (analog) and M report the CW overlay
 *                image (T/C/R/I CW writes also land in the overlay, Q never does).
 *   - LR/LW    : 15 ladder pages, canonical 35-byte element block (12x TYNUM + 3x V + 4x ONUM) in RAM.
 *   - FR/FW    : timer/counter/RTC/analog function-block parameters in RAM (canonical content lengths
 *                24/25/21/10 bytes), disabled in RUN/secret mode.
 *   - BR/BW    : block current values in RAM (T/C 5 bytes, R 4 bytes read / 5 bytes write, G 8 bytes);
 *                BW R additionally stages the DS1307 date/time (week byte validated, runtime recomputes
 *                the weekday from the current date) and posts RTC_SET.
 *   - CL       : clears the GENIE RAM images only; product programs/rules/storage are never erased here.
 *   - FC       : OP1 enters GENIE test mode flag, OP2 reports IX=1 (internal Data Flash present) EX=0.
 *   - MW/PA    : points code and 4-digit password kept in RAM for the session (documented limitation).
 *  Error precedence: structural length ('1') -> RUN guard ('2') -> secret guard ('3') -> value range ('4').
 *  Malformed frames that fail framing/checksum never reach the dispatcher; the feed wrapper answers them
 *  with error '1' whenever an ETX terminates a bad frame (the GENIE host retries up to 2 times / 400 ms).
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "r_app_genie.h"
#include "r_app_model.h"
#include "r_app_runtime.h"
#include "r_app_rs485.h"
#include "r_app_usb.h"
#include "r_genie_protocol.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define GENIE_PAGES                 (15U)  /**< Ladder pages PG 01..15 (GENIE_COMM.doc). */
#define GENIE_LADDER_ELEM_LEN       (35U)  /**< 12x(TYNUM) + 3xV + 4x(ONUM) element block. */
#define GENIE_FB_MAX_LEN            (25U)  /**< Longest function-block content (counter). */
#define GENIE_BW_LEN                (5U)   /**< BW content length (timer/counter/RTC). */
#define GENIE_COIL_NUMS             (15U)  /**< Coil numbers 01..15 per type. */
#define GENIE_FB_LEN_TIMER          (24U)  /**< RE1x3 + Z + N1x2 + PEx5. */
#define GENIE_FB_LEN_COUNTER        (25U)  /**< UDx3 + RE1x3 + PEx5. */
#define GENIE_FB_LEN_RTC            (21U)  /**< Z + WEx2 + OTx4 + FTx4. */
#define GENIE_FB_LEN_ANALOG         (10U)  /**< N2 + PEx4. */
#define GENIE_BR_LEN_TIMER          (5U)
#define GENIE_BR_LEN_COUNTER        (5U)
#define GENIE_BR_LEN_RTC            (4U)
#define GENIE_BR_LEN_ANALOG         (8U)
#define GENIE_FRAME_BUF_LEN         (R_GENIE_PROTO_MAX_PAYLOAD + 2U) /**< STX..ETX worst case. */

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/** GENIE element type index ( wire char order T,C,R,G,I,Q,M ). */
typedef enum e_genie_ty
{
    GENIE_TY_T = 0,
    GENIE_TY_C,
    GENIE_TY_R,
    GENIE_TY_G,
    GENIE_TY_I,
    GENIE_TY_Q,
    GENIE_TY_M,
    GENIE_TY_COUNT
} genie_ty_t;

/** Transport selector for feed/send routing. */
typedef enum e_genie_transport
{
    GENIE_TRANSPORT_RS485 = 0,
    GENIE_TRANSPORT_USB
} genie_transport_t;

/** Per-byte feed context handed to the parser callback. */
typedef struct st_genie_ctx
{
    uint8_t transport; /**< genie_transport_t. */
    uint8_t port;      /**< USB port index (0 for RS485). */
} genie_ctx_t;

/** Complete GENIE module state (single static instance; self-test uses a local copy with live=false). */
typedef struct st_r_app_genie_state
{
    r_genie_parser_t parser_rs485;
    r_genie_parser_t parser_usb[R_USB_CDC_PORT_COUNT];
    bool             initialized;
    bool             rs485_up;
    bool             usb_up;
    bool             live;       /**< True after Init: product side effects (queue posts, RTC stage) enabled. */
    bool             secret;     /**< GENIE-module secret (maintenance) flag. */
    bool             has_password;
    uint8_t          password[4]; /**< ASCII digits, RAM only. */
    uint8_t          points;      /**< MW points code (1 = 10, 2 = 20). */
    bool             test_mode;   /**< FC OP=1 fixture test flag. */
    uint8_t          ladder[GENIE_PAGES][GENIE_LADDER_ELEM_LEN];
    bool             ladder_valid[GENIE_PAGES];
    uint8_t          fb[GENIE_TY_G + 1U][GENIE_COIL_NUMS][GENIE_FB_MAX_LEN];
    uint8_t          fb_len[GENIE_TY_G + 1U][GENIE_COIL_NUMS];
    uint8_t          bw[GENIE_TY_R + 1U][GENIE_COIL_NUMS][GENIE_BW_LEN];
    bool             bw_valid[GENIE_TY_R + 1U][GENIE_COIL_NUMS];
    uint8_t          coil_overlay[GENIE_TY_COUNT][GENIE_COIL_NUMS]; /**< CW image for non-Q types (0/1). */
    bool             coil_valid[GENIE_TY_COUNT][GENIE_COIL_NUMS];
    int32_t          analog_pv;    /**< BW G analog value in counts (clamped 0..4000 at write). */
    bool             analog_valid; /**< A BW G write has been received this session. */
    uint32_t         frames_rx;
    uint32_t         frames_tx;
    uint32_t         frames_error;
} r_app_genie_state_t;

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

static r_app_genie_state_t s_genie;

/***********************************************************************************************************************
 * Private functions: small helpers
 **********************************************************************************************************************/

static int32_t genie_hex2(uint8_t const * p_pair)
{
    int32_t const hi = R_GENIE_Proto_HexNibble(p_pair[0]);
    int32_t const lo = R_GENIE_Proto_HexNibble(p_pair[1]);

    if ((hi < 0) || (lo < 0))
    {
        return -1;
    }
    return (int32_t) (((uint32_t) hi << 4U) | (uint32_t) lo);
}

static int32_t genie_ty_index(uint8_t ty_char)
{
    switch (ty_char)
    {
        case (uint8_t) 'T':
            return (int32_t) GENIE_TY_T;
        case (uint8_t) 'C':
            return (int32_t) GENIE_TY_C;
        case (uint8_t) 'R':
            return (int32_t) GENIE_TY_R;
        case (uint8_t) 'G':
            return (int32_t) GENIE_TY_G;
        case (uint8_t) 'I':
            return (int32_t) GENIE_TY_I;
        case (uint8_t) 'Q':
            return (int32_t) GENIE_TY_Q;
        case (uint8_t) 'M':
            return (int32_t) GENIE_TY_M;
        default:
            return -1;
    }
}

static uint16_t genie_fb_len(uint32_t ty_index)
{
    switch (ty_index)
    {
        case (uint32_t) GENIE_TY_T:
            return (uint16_t) GENIE_FB_LEN_TIMER;
        case (uint32_t) GENIE_TY_C:
            return (uint16_t) GENIE_FB_LEN_COUNTER;
        case (uint32_t) GENIE_TY_R:
            return (uint16_t) GENIE_FB_LEN_RTC;
        default:
            return (uint16_t) GENIE_FB_LEN_ANALOG;
    }
}

static uint16_t genie_br_len(uint32_t ty_index)
{
    switch (ty_index)
    {
        case (uint32_t) GENIE_TY_T:
            return (uint16_t) GENIE_BR_LEN_TIMER;
        case (uint32_t) GENIE_TY_C:
            return (uint16_t) GENIE_BR_LEN_COUNTER;
        case (uint32_t) GENIE_TY_R:
            return (uint16_t) GENIE_BR_LEN_RTC;
        default:
            return (uint16_t) GENIE_BR_LEN_ANALOG;
    }
}

static uint32_t genie_cr_ff_count(uint32_t ty_index)
{
    switch (ty_index)
    {
        case (uint32_t) GENIE_TY_T:
        case (uint32_t) GENIE_TY_M:
            return 15U;
        case (uint32_t) GENIE_TY_G:
            return 4U;
        case (uint32_t) GENIE_TY_I:
            return 12U;
        default: /* C, R, Q */
            return 8U;
    }
}

static bool genie_body_putc(uint8_t * p_body, uint16_t * p_len, uint8_t ch)
{
    if (*p_len >= GENIE_FRAME_BUF_LEN)
    {
        return false;
    }
    p_body[*p_len] = ch;
    (*p_len)++;
    return true;
}

static void genie_body_putmem(uint8_t * p_body, uint16_t * p_len, uint8_t const * p_data, uint16_t length)
{
    uint16_t i;

    for (i = 0U; i < length; i++)
    {
        (void) genie_body_putc(p_body, p_len, p_data[i]);
    }
}

static void genie_body_putstr(uint8_t * p_body, uint16_t * p_len, char const * p_str)
{
    genie_body_putmem(p_body, p_len, (uint8_t const *) p_str, (uint16_t) strlen(p_str));
}

static uint16_t genie_error(r_app_genie_state_t * p_state, uint8_t * p_out, uint16_t capacity, uint8_t code)
{
    p_state->frames_error++;
    return R_GENIE_Proto_EncodeError(p_out, capacity, code);
}

static int32_t genie_running_index(r_app_snapshot_t const * snap)
{
    uint32_t count = (uint32_t) snap->prog_count;
    uint32_t i;

    if (count > (uint32_t) R_APP_MAX_PROGRAMS)
    {
        count = (uint32_t) R_APP_MAX_PROGRAMS;
    }
    for (i = 0U; i < count; i++)
    {
        if (PGM_RUNNING == snap->prog[i].state)
        {
            return (int32_t) i;
        }
    }
    return -1;
}

static bool genie_is_running(r_app_snapshot_t const * snap)
{
    return (genie_running_index(snap) >= 0);
}

static bool genie_is_secret(r_app_genie_state_t const * p_state, r_app_snapshot_t const * snap)
{
    return (p_state->secret || snap->safety_active);
}

/** RUN/secret write guard for LW/FW/CL/FC. Returns 0 when the write may proceed, else the GENIE error code. */
static uint8_t genie_write_guard(r_app_genie_state_t * p_state, r_app_snapshot_t const * snap)
{
    if (genie_is_running(snap))
    {
        return R_GENIE_ERR_RUN_DISABLED;
    }
    if (genie_is_secret(p_state, snap))
    {
        return R_GENIE_ERR_SECRET_DISABLED;
    }
    return 0U;
}

static bool genie_rule_exists(r_app_snapshot_t const * snap, uint16_t target)
{
    uint32_t i;

    for (i = 0U; i < (uint32_t) R_APP_MAX_AI_RULES; i++)
    {
        if (snap->ai_rule[i].enabled && (target == snap->ai_rule[i].match_id))
        {
            return true;
        }
    }
    return false;
}

/** Coil status character ('0'/'1') for CR. num is 1-based (01..15). */
static uint8_t genie_coil_state(r_app_genie_state_t const * p_state,
                                r_app_snapshot_t const *    snap,
                                uint32_t                    ty_index,
                                uint32_t                    num)
{
    bool on = false;

    if ((ty_index < (uint32_t) GENIE_TY_COUNT) && (num >= 1U) && (num <= (uint32_t) GENIE_COIL_NUMS) &&
        ((uint32_t) GENIE_TY_Q != ty_index) && p_state->coil_valid[ty_index][num - 1U])
    {
        return (0U != p_state->coil_overlay[ty_index][num - 1U]) ? (uint8_t) '1' : (uint8_t) '0';
    }

    switch (ty_index)
    {
        case (uint32_t) GENIE_TY_Q:
            on = ((num <= (uint32_t) R_APP_RELAY_COUNT) &&
                  (0U != ((uint32_t) snap->relay_mask & (1UL << (num - 1U)))));
            break;
        case (uint32_t) GENIE_TY_I:
            on = ((num <= (uint32_t) R_APP_RULE_INPUT_COUNT) &&
                  (0U != ((uint32_t) snap->input_mask & (1UL << (num - 1U)))));
            break;
        case (uint32_t) GENIE_TY_T:
            on = ((num <= (uint32_t) R_APP_RULE_TIMER_COUNT) &&
                  genie_rule_exists(snap, (uint16_t) (R_APP_RULE_TARGET_TIMER + (num - 1U))));
            break;
        case (uint32_t) GENIE_TY_C:
            on = ((num <= (uint32_t) R_APP_RULE_INPUT_COUNT) &&
                  genie_rule_exists(snap, (uint16_t) (R_APP_RULE_TARGET_COUNTER + (num - 1U))));
            break;
        case (uint32_t) GENIE_TY_R:
            on = ((1U == num) && snap->rtc_valid);
            break;
        default: /* G (no analog front-end) and M without CW image read as OFF. */
            on = false;
            break;
    }

    return on ? (uint8_t) '1' : (uint8_t) '0';
}

static void genie_fw_digits(r_app_snapshot_t const * snap, uint8_t * p_major, uint8_t * p_minor)
{
    uint32_t i = 0U;

    *p_major = (uint8_t) '0';
    *p_minor = (uint8_t) '1';

    while ((i < (uint32_t) sizeof(snap->fw_version)) && ('\0' != snap->fw_version[i]) &&
           ((snap->fw_version[i] < '0') || (snap->fw_version[i] > '9')))
    {
        i++;
    }
    if ((i < (uint32_t) sizeof(snap->fw_version)) && ('\0' != snap->fw_version[i]))
    {
        *p_major = (uint8_t) snap->fw_version[i];
        i++;
        while ((i < (uint32_t) sizeof(snap->fw_version)) &&
               (snap->fw_version[i] >= '0') && (snap->fw_version[i] <= '9'))
        {
            i++;
        }
        if (((i + 1U) < (uint32_t) sizeof(snap->fw_version)) && ('.' == snap->fw_version[i]) &&
            (snap->fw_version[i + 1U] >= '0') && (snap->fw_version[i + 1U] <= '9'))
        {
            *p_minor = (uint8_t) snap->fw_version[i + 1U];
        }
    }
}

static void genie_ladder_default(uint8_t p_elem[GENIE_LADDER_ELEM_LEN])
{
    uint16_t pos  = 0U;
    uint16_t slot;
    uint16_t out_i;

    for (slot = 0U; slot < 12U; slot++)
    {
        p_elem[pos] = (uint8_t) ' ';
        pos++;
        p_elem[pos] = (uint8_t) ' ';
        pos++;
        if (0U == ((slot + 1U) % 4U))
        {
            p_elem[pos] = (uint8_t) '0'; /* V digit after each row of 4 elements. */
            pos++;
        }
    }
    for (out_i = 0U; out_i < 4U; out_i++)
    {
        p_elem[pos] = (uint8_t) 'O';
        pos++;
        p_elem[pos] = (uint8_t) ' ';
        pos++;
    }
}

static bool genie_ladder_ty_valid(uint8_t ch)
{
    /* Lowercase type letters encode NC (inverse) contacts per GENIE_FUN_X9; NUM stays uppercase hex. */
    switch (ch)
    {
        case (uint8_t) 'T':
        case (uint8_t) 'C':
        case (uint8_t) 'R':
        case (uint8_t) 'G':
        case (uint8_t) 'I':
        case (uint8_t) 'Q':
        case (uint8_t) 'M':
        case (uint8_t) 't':
        case (uint8_t) 'c':
        case (uint8_t) 'r':
        case (uint8_t) 'g':
        case (uint8_t) 'i':
        case (uint8_t) 'q':
        case (uint8_t) 'm':
        case (uint8_t) ' ':
        case (uint8_t) '-':
            return true;
        default:
            return false;
    }
}

static bool genie_ladder_num_valid(uint8_t ch)
{
    return (((ch >= (uint8_t) '1') && (ch <= (uint8_t) '9')) ||
            ((ch >= (uint8_t) 'A') && (ch <= (uint8_t) 'F')) ||
            ((uint8_t) '-' == ch) || ((uint8_t) ' ' == ch));
}

static bool genie_ladder_elem_valid(uint8_t const * p_elem)
{
    uint16_t pos = 0U;
    uint16_t row;
    uint16_t col;
    uint16_t out_i;

    for (row = 0U; row < 3U; row++)
    {
        for (col = 0U; col < 4U; col++)
        {
            if (!genie_ladder_ty_valid(p_elem[pos]) || !genie_ladder_num_valid(p_elem[pos + 1U]))
            {
                return false;
            }
            pos = (uint16_t) (pos + 2U);
        }
        if (R_GENIE_Proto_HexNibble(p_elem[pos]) < 0)
        {
            return false;
        }
        pos++;
    }
    for (out_i = 0U; out_i < 4U; out_i++)
    {
        if (((uint8_t) 'O' != p_elem[pos]) && !genie_ladder_ty_valid(p_elem[pos]))
        {
            return false;
        }
        if (!genie_ladder_num_valid(p_elem[pos + 1U]))
        {
            return false;
        }
        pos = (uint16_t) (pos + 2U);
    }
    return (GENIE_LADDER_ELEM_LEN == pos);
}

static void genie_clear_images(r_app_genie_state_t * p_state)
{
    (void) memset(p_state->ladder_valid, 0, sizeof(p_state->ladder_valid));
    (void) memset(p_state->fb_len, 0, sizeof(p_state->fb_len));
    (void) memset(p_state->bw_valid, 0, sizeof(p_state->bw_valid));
    (void) memset(p_state->coil_valid, 0, sizeof(p_state->coil_valid));
    (void) memset(p_state->coil_overlay, 0, sizeof(p_state->coil_overlay));
    p_state->test_mode = false;
}

/***********************************************************************************************************************
 * Private functions: command dispatcher core
 **********************************************************************************************************************/

static uint16_t genie_dispatch(r_app_genie_state_t *  p_state,
                               r_app_snapshot_t const * snap,
                               uint8_t const *        p_payload,
                               uint16_t               length,
                               uint8_t *              p_out,
                               uint16_t               capacity)
{
    uint8_t        body[GENIE_FRAME_BUF_LEN];
    uint16_t       blen = 0U;
    uint8_t const *args;
    uint16_t       alen;
    uint8_t        cmd0;
    uint8_t        cmd1;
    uint8_t        guard;

    p_state->frames_rx++;

    if ((NULL == p_payload) || (NULL == snap) || (length < 3U) ||
        (R_GENIE_PROTO_PREFIX_REQUEST != p_payload[0]))
    {
        return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
    }

    args = &p_payload[3];
    alen = (uint16_t) (length - 3U);
    cmd0 = p_payload[1];
    cmd1 = p_payload[2];

    /* ---- MR: mode read. Body: MR D1(run) D2 D3(version) D4(points) D5(has RTC=1). ---- */
    if (((uint8_t) 'M' == cmd0) && ((uint8_t) 'R' == cmd1))
    {
        uint8_t vmaj;
        uint8_t vmin;

        if (0U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        genie_fw_digits(snap, &vmaj, &vmin);
        genie_body_putstr(body, &blen, "MR");
        genie_body_putc(body, &blen, genie_is_running(snap) ? (uint8_t) '1' : (uint8_t) '0');
        genie_body_putc(body, &blen, vmaj);
        genie_body_putc(body, &blen, vmin);
        genie_body_putc(body, &blen, (uint8_t) ((uint8_t) '0' + p_state->points));
        genie_body_putc(body, &blen, snap->rtc_valid ? (uint8_t) '1' : (uint8_t) '0'); /* D5: DS1307 present/valid. */
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- ST: stop the running program. ---- */
    if (((uint8_t) 'S' == cmd0) && ((uint8_t) 'T' == cmd1))
    {
        int32_t const run_idx = genie_running_index(snap);

        if (0U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if (p_state->live && (run_idx >= 0))
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PROGRAM_STOP, (uint32_t) run_idx);
            APP_PRINT("[GENIE] ST -> stop program %u\r\n", (unsigned int) run_idx);
        }
        genie_body_putstr(body, &blen, "ST");
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- RU: run the selected program. ---- */
    if (((uint8_t) 'R' == cmd0) && ((uint8_t) 'U' == cmd1))
    {
        if (0U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if (p_state->live && (snap->prog_count > 0U))
        {
            uint8_t idx = snap->prog_selected;

            if ((idx >= snap->prog_count) || (idx >= (uint8_t) R_APP_MAX_PROGRAMS))
            {
                idx = 0U;
            }
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PROGRAM_START, (uint32_t) idx);
            APP_PRINT("[GENIE] RU -> start program %u\r\n", (unsigned int) idx);
        }
        genie_body_putstr(body, &blen, "RU");
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- CL: clear GENIE RAM images (never erases product storage). ---- */
    if (((uint8_t) 'C' == cmd0) && ((uint8_t) 'L' == cmd1))
    {
        if (0U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        guard = genie_write_guard(p_state, snap);
        if (0U != guard)
        {
            return genie_error(p_state, p_out, capacity, guard);
        }
        genie_clear_images(p_state);
        genie_body_putstr(body, &blen, "CL");
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- FC: fixture check. OP1=test mode flag, OP2=EEPROM check (IX=1 internal flash, EX=0). ---- */
    if (((uint8_t) 'F' == cmd0) && ((uint8_t) 'C' == cmd1))
    {
        if (1U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        guard = genie_write_guard(p_state, snap);
        if (0U != guard)
        {
            return genie_error(p_state, p_out, capacity, guard);
        }
        if ((uint8_t) '1' == args[0])
        {
            p_state->test_mode = true;
            genie_body_putstr(body, &blen, "FC1");
        }
        else if ((uint8_t) '2' == args[0])
        {
            genie_body_putstr(body, &blen, "FC210");
        }
        else
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- MW: points configuration (TP 1=10 points, 2=20 points). ---- */
    if (((uint8_t) 'M' == cmd0) && ((uint8_t) 'W' == cmd1))
    {
        if (1U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if (((uint8_t) '1' != args[0]) && ((uint8_t) '2' != args[0]))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        p_state->points = (uint8_t) (args[0] - (uint8_t) '0');
        genie_body_putstr(body, &blen, "MW");
        genie_body_putc(body, &blen, args[0]);
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- PA: password read (PA0) / write (PA1 + 4 digits). RAM only. ---- */
    if (((uint8_t) 'P' == cmd0) && ((uint8_t) 'A' == cmd1))
    {
        uint16_t i;

        if (alen < 1U)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((uint8_t) '0' == args[0])
        {
            if (1U != alen)
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
            }
            genie_body_putstr(body, &blen, "PA0");
            for (i = 0U; i < 4U; i++)
            {
                genie_body_putc(body, &blen, p_state->has_password ? p_state->password[i] : (uint8_t) '0');
            }
            genie_body_putc(body, &blen, p_state->has_password ? (uint8_t) '1' : (uint8_t) '0');
            return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
        }
        if ((uint8_t) '1' == args[0])
        {
            if (5U != alen)
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
            }
            for (i = 0U; i < 4U; i++)
            {
                if ((args[1U + i] < (uint8_t) '0') || (args[1U + i] > (uint8_t) '9'))
                {
                    return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
                }
            }
            for (i = 0U; i < 4U; i++)
            {
                p_state->password[i] = args[1U + i];
            }
            p_state->has_password = true;
            genie_body_putstr(body, &blen, "PA11");
            return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
        }
        return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
    }

    /* ---- LR: ladder page read. ---- */
    if (((uint8_t) 'L' == cmd0) && ((uint8_t) 'R' == cmd1))
    {
        int32_t const page = (2U == alen) ? genie_hex2(args) : -1;

        if (2U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((page < 1) || (page > (int32_t) GENIE_PAGES))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        genie_body_putstr(body, &blen, "LR");
        genie_body_putmem(body, &blen, args, 2U);
        if (p_state->ladder_valid[(uint32_t) page - 1U])
        {
            genie_body_putmem(body, &blen, p_state->ladder[(uint32_t) page - 1U], (uint16_t) GENIE_LADDER_ELEM_LEN);
        }
        else
        {
            uint8_t elem[GENIE_LADDER_ELEM_LEN];

            genie_ladder_default(elem);
            genie_body_putmem(body, &blen, elem, (uint16_t) GENIE_LADDER_ELEM_LEN);
        }
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- LW: ladder page write (disabled in RUN/secret). ---- */
    if (((uint8_t) 'L' == cmd0) && ((uint8_t) 'W' == cmd1))
    {
        int32_t const page = (alen >= 2U) ? genie_hex2(args) : -1;

        if (alen < 2U)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        guard = genie_write_guard(p_state, snap);
        if (0U != guard)
        {
            return genie_error(p_state, p_out, capacity, guard);
        }
        if ((page < 1) || (page > (int32_t) GENIE_PAGES))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        if ((uint16_t) (2U + GENIE_LADDER_ELEM_LEN) != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if (!genie_ladder_elem_valid(&args[2]))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        (void) memcpy(p_state->ladder[(uint32_t) page - 1U], &args[2], (size_t) GENIE_LADDER_ELEM_LEN);
        p_state->ladder_valid[(uint32_t) page - 1U] = true;
        genie_body_putstr(body, &blen, "LW");
        genie_body_putmem(body, &blen, args, 2U);
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- FR: function block read (T/C/R/G). ---- */
    if (((uint8_t) 'F' == cmd0) && ((uint8_t) 'R' == cmd1))
    {
        int32_t const ty  = (3U == alen) ? genie_ty_index(args[0]) : -1;
        int32_t const num = (3U == alen) ? genie_hex2(&args[1]) : -1;
        uint16_t      clen;
        uint32_t      i;

        if (3U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((ty < (int32_t) GENIE_TY_T) || (ty > (int32_t) GENIE_TY_G) ||
            (num < 1) || (num > (int32_t) GENIE_COIL_NUMS))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        clen = genie_fb_len((uint32_t) ty);
        genie_body_putstr(body, &blen, "FR");
        genie_body_putmem(body, &blen, args, 3U);
        if (clen == p_state->fb_len[(uint32_t) ty][(uint32_t) num - 1U])
        {
            genie_body_putmem(body, &blen, p_state->fb[(uint32_t) ty][(uint32_t) num - 1U], clen);
        }
        else
        {
            for (i = 0U; i < (uint32_t) clen; i++)
            {
                genie_body_putc(body, &blen, (uint8_t) '0');
            }
        }
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- FW: function block write (disabled in RUN/secret). ---- */
    if (((uint8_t) 'F' == cmd0) && ((uint8_t) 'W' == cmd1))
    {
        int32_t const ty  = (alen >= 3U) ? genie_ty_index(args[0]) : -1;
        int32_t const num = (alen >= 3U) ? genie_hex2(&args[1]) : -1;
        uint16_t const clen =
            ((ty >= (int32_t) GENIE_TY_T) && (ty <= (int32_t) GENIE_TY_G)) ? genie_fb_len((uint32_t) ty) : 0U;

        if (alen < 3U)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        guard = genie_write_guard(p_state, snap);
        if (0U != guard)
        {
            return genie_error(p_state, p_out, capacity, guard);
        }
        if ((ty < (int32_t) GENIE_TY_T) || (ty > (int32_t) GENIE_TY_G) ||
            (num < 1) || (num > (int32_t) GENIE_COIL_NUMS))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        if (((uint16_t) (3U + clen)) != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        (void) memcpy(p_state->fb[(uint32_t) ty][(uint32_t) num - 1U], &args[3], (size_t) clen);
        p_state->fb_len[(uint32_t) ty][(uint32_t) num - 1U] = (uint8_t) clen;
        genie_body_putstr(body, &blen, "FW");
        genie_body_putmem(body, &blen, args, 3U);
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- CR: coil status read (single number or FF broadcast). ---- */
    if (((uint8_t) 'C' == cmd0) && ((uint8_t) 'R' == cmd1))
    {
        int32_t const ty = (3U == alen) ? genie_ty_index(args[0]) : -1;

        if (3U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if (ty < 0)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        genie_body_putstr(body, &blen, "CR");
        if (((uint8_t) 'F' == args[1]) && ((uint8_t) 'F' == args[2]))
        {
            uint32_t const count = genie_cr_ff_count((uint32_t) ty);
            uint32_t       n;

            for (n = 1U; n <= count; n++)
            {
                genie_body_putc(body, &blen, genie_coil_state(p_state, snap, (uint32_t) ty, n));
            }
        }
        else
        {
            int32_t const num = genie_hex2(&args[1]);

            if ((num < 1) || (num > (int32_t) GENIE_COIL_NUMS))
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
            }
            genie_body_putc(body, &blen, genie_coil_state(p_state, snap, (uint32_t) ty, (uint32_t) num));
        }
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- CW: coil status write (allowed in RUN; Q drives relays via the command queue). ---- */
    if (((uint8_t) 'C' == cmd0) && ((uint8_t) 'W' == cmd1))
    {
        int32_t const ty  = (4U == alen) ? genie_ty_index(args[0]) : -1;
        int32_t const num = (4U == alen) ? genie_hex2(&args[1]) : -1;

        if (4U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((ty < 0) || ((int32_t) GENIE_TY_G == ty) ||
            (num < 1) || (num > (int32_t) GENIE_COIL_NUMS) ||
            (((uint8_t) '0' != args[3]) && ((uint8_t) '1' != args[3])))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        if ((int32_t) GENIE_TY_Q == ty)
        {
            if (num > (int32_t) R_APP_RELAY_COUNT)
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
            }
            if (p_state->live)
            {
                bool const on = ((uint8_t) '1' == args[3]);

                (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_MANUAL,
                                                 R_APP_CMD_ARG_RELAY((uint8_t) ((uint32_t) num - 1U), on));
                APP_PRINT("[GENIE] CW Q%02u -> %s\r\n", (unsigned int) num, on ? "ON" : "OFF");
            }
        }
        else
        {
            p_state->coil_overlay[(uint32_t) ty][(uint32_t) num - 1U] =
                ((uint8_t) '1' == args[3]) ? 1U : 0U;
            p_state->coil_valid[(uint32_t) ty][(uint32_t) num - 1U] = true;
        }
        genie_body_putstr(body, &blen, "CW");
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- BR: block status (current value) read. ---- */
    if (((uint8_t) 'B' == cmd0) && ((uint8_t) 'R' == cmd1))
    {
        int32_t const ty  = (3U == alen) ? genie_ty_index(args[0]) : -1;
        int32_t const num = (3U == alen) ? genie_hex2(&args[1]) : -1;
        uint16_t      clen;
        uint32_t      i;

        if (3U != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((ty < (int32_t) GENIE_TY_T) || (ty > (int32_t) GENIE_TY_G) ||
            (num < 1) || (num > (int32_t) GENIE_COIL_NUMS))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        clen = genie_br_len((uint32_t) ty);
        genie_body_putstr(body, &blen, "BR");
        if ((int32_t) GENIE_TY_G == ty)
        {
            /* Analog current value: 8 uppercase hex chars (zero when no BW G write yet). */
            uint32_t const av = p_state->analog_valid ? (uint32_t) p_state->analog_pv : 0U;
            int32_t        sh;

            for (sh = 28; sh >= 0; sh -= 4)
            {
                genie_body_putc(body, &blen, R_GENIE_Proto_HexChar((uint8_t) ((av >> (uint32_t) sh) & 0xFU)));
            }
        }
        else if ((ty <= (int32_t) GENIE_TY_R) && p_state->bw_valid[(uint32_t) ty][(uint32_t) num - 1U])
        {
            genie_body_putmem(body, &blen, p_state->bw[(uint32_t) ty][(uint32_t) num - 1U], clen);
        }
        else
        {
            for (i = 0U; i < (uint32_t) clen; i++)
            {
                genie_body_putc(body, &blen, (uint8_t) '0');
            }
        }
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    /* ---- BW: block status write (5-byte content; R also stages the RTC clock). ---- */
    if (((uint8_t) 'B' == cmd0) && ((uint8_t) 'W' == cmd1))
    {
        int32_t const ty  = (alen >= 3U) ? genie_ty_index(args[0]) : -1;
        int32_t const num = (alen >= 3U) ? genie_hex2(&args[1]) : -1;
        uint32_t      i;

        if (alen < 3U)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        if ((ty < (int32_t) GENIE_TY_T) || (ty > (int32_t) GENIE_TY_G) ||
            (num < 1) || (num > (int32_t) GENIE_COIL_NUMS))
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
        }
        if (((uint16_t) (3U + GENIE_BW_LEN)) != alen)
        {
            return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
        }
        for (i = 0U; i < (uint32_t) GENIE_BW_LEN; i++)
        {
            if (R_GENIE_Proto_HexNibble(args[3U + i]) < 0)
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
            }
        }
        if ((int32_t) GENIE_TY_G == ty)
        {
            /* Analog PV write: 5 hex digits form the counts value (clamped to the 0..4000 PID scale). */
            uint32_t v = 0U;

            for (i = 0U; i < (uint32_t) GENIE_BW_LEN; i++)
            {
                v = (v << 4U) | (uint32_t) R_GENIE_Proto_HexNibble(args[3U + i]);
            }
            p_state->analog_pv    = (v > 4000U) ? 4000 : (int32_t) v;
            p_state->analog_valid = true;
            APP_PRINT("[GENIE] BW G%02u -> analog PV %ld\r\n",
                      (unsigned int) num, (long) p_state->analog_pv);
        }
        else if ((int32_t) GENIE_TY_R == ty)
        {
            uint32_t hour;
            uint32_t minute;

            for (i = 0U; i < (uint32_t) GENIE_BW_LEN; i++)
            {
                if ((args[3U + i] < (uint8_t) '0') || (args[3U + i] > (uint8_t) '9'))
                {
                    return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
                }
            }
            /* Content: [week][hour tens][hour ones][minute tens][minute ones]; week is validated but the
             * runtime derives the weekday from the staged date, so only hour/minute are applied. */
            hour   = (((uint32_t) args[4] - (uint32_t) '0') * 10U) + ((uint32_t) args[5] - (uint32_t) '0');
            minute = (((uint32_t) args[6] - (uint32_t) '0') * 10U) + ((uint32_t) args[7] - (uint32_t) '0');
            if ((hour > 23U) || (minute > 59U))
            {
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_VALUE_RANGE);
            }
            if (!snap->rtc_valid)
            {
                /* GENIE_COMM error '6': RTC not exist / cannot operate RTC (e.g. DS1307 init/read failing). */
                return genie_error(p_state, p_out, capacity, R_GENIE_ERR_RTC_ABSENT);
            }
            if (p_state->live)
            {
                uint16_t year  = snap->year;
                uint8_t  month = snap->month;
                uint8_t  day   = snap->day;

                if ((year < 2000U) || (month < 1U) || (month > 12U) || (day < 1U) || (day > 31U))
                {
                    year  = 2026U;
                    month = 1U;
                    day   = 1U;
                }
                if (R_APP_Runtime_StageDateTime(year, month, day, (uint8_t) hour, (uint8_t) minute))
                {
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RTC_SET, 0U);
                }
                APP_PRINT("[GENIE] BW R%02u -> clock %02u:%02u staged\r\n",
                          (unsigned int) num, (unsigned int) hour, (unsigned int) minute);
            }
        }
        if (ty <= (int32_t) GENIE_TY_R)
        {
            (void) memcpy(p_state->bw[(uint32_t) ty][(uint32_t) num - 1U], &args[3], (size_t) GENIE_BW_LEN);
            p_state->bw_valid[(uint32_t) ty][(uint32_t) num - 1U] = true;
        }
        genie_body_putstr(body, &blen, "BW");
        return R_GENIE_Proto_EncodeResponse(p_out, capacity, body, blen);
    }

    return genie_error(p_state, p_out, capacity, R_GENIE_ERR_FRAME);
}

/***********************************************************************************************************************
 * Private functions: transport feed/send glue
 **********************************************************************************************************************/

static void genie_send_frame(uint8_t transport, uint8_t port, uint8_t const * p_frame, uint16_t length)
{
    if (0U == length)
    {
        return;
    }

    if ((uint8_t) GENIE_TRANSPORT_RS485 == transport)
    {
        if (FSP_SUCCESS == R_APP_Rs485_SendRaw(p_frame, length, false))
        {
            s_genie.frames_tx++;
        }
    }
    else
    {
        uint32_t written = 0U;

        if ((FSP_SUCCESS == R_APP_Usb_SendRaw((r_usb_cdc_port_t) port, p_frame, length, &written)) &&
            (written == (uint32_t) length))
        {
            s_genie.frames_tx++;
        }
    }
}

static void genie_on_frame(uint8_t const * p_payload, uint16_t length, void * p_context)
{
    genie_ctx_t const * p_ctx = (genie_ctx_t const *) p_context;
    r_app_snapshot_t const * snap;
    uint8_t  frame[GENIE_FRAME_BUF_LEN];
    uint16_t frame_len;

    if (NULL == p_ctx)
    {
        return;
    }

    snap = R_APP_Runtime_GetSnapshot();
    if (NULL == snap)
    {
        return;
    }

    frame_len = genie_dispatch(&s_genie, snap, p_payload, length, frame, (uint16_t) sizeof(frame));
    genie_send_frame(p_ctx->transport, p_ctx->port, frame, frame_len);
}

static void genie_feed_byte(uint8_t transport, uint8_t port, uint8_t byte)
{
    r_genie_parser_t * p_parser = ((uint8_t) GENIE_TRANSPORT_RS485 == transport) ?
                                      &s_genie.parser_rs485 :
                                      &s_genie.parser_usb[port];
    genie_ctx_t        ctx;
    bool const         was_in_frame = p_parser->in_frame;
    bool               done;

    ctx.transport = transport;
    ctx.port      = port;
    done          = R_GENIE_Proto_FeedByte(p_parser, byte, genie_on_frame, &ctx);

    if ((R_GENIE_PROTO_ETX == byte) && was_in_frame && !done)
    {
        /* ETX terminated a malformed/checksum-bad frame: answer error '1' (host will retry). */
        uint8_t frame[8];
        uint16_t const frame_len = R_GENIE_Proto_EncodeError(frame, (uint16_t) sizeof(frame), R_GENIE_ERR_FRAME);

        s_genie.frames_error++;
        genie_send_frame(transport, port, frame, frame_len);
    }
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes GENIE parsers and opens the RS485 and USB transports (either may fail non-fatally).
 **********************************************************************************************************************/

bool R_APP_Genie_Init(void)
{
    r_app_rs485_cfg_t rs485_cfg;

    (void) memset(&s_genie, 0, sizeof(s_genie));
    R_GENIE_Proto_Init(&s_genie.parser_rs485);
    for (uint32_t i = 0U; i < (uint32_t) R_USB_CDC_PORT_COUNT; i++)
    {
        R_GENIE_Proto_Init(&s_genie.parser_usb[i]);
    }
    s_genie.points = (uint8_t) R_APP_GENIE_POINTS_20;

    rs485_cfg.baud_rate              = (uint32_t) R_APP_GENIE_BAUDRATE;
    rs485_cfg.response_timeout_ms    = (uint32_t) R_APP_GENIE_TIMEOUT_MS;
    rs485_cfg.max_consecutive_errors = 3U;
    s_genie.rs485_up                 = (FSP_SUCCESS == R_APP_Rs485_Init(&rs485_cfg));
    if (s_genie.rs485_up)
    {
        APP_PRINT("[GENIE] RS485 transport up at %u baud (GENIE PC-LINK)\r\n", (unsigned int) R_APP_GENIE_BAUDRATE);
    }
    else
    {
        APP_PRINT("[GENIE] RS485 init failed; USB GENIE transport only\r\n");
    }

    s_genie.usb_up = (FSP_SUCCESS == R_APP_Usb_Init(NULL));
    if (s_genie.usb_up)
    {
        APP_PRINT("[GENIE] USB CDC transport up (raw tap, auto-echo off)\r\n");
    }
    else
    {
        APP_PRINT("[GENIE] USB init failed; RS485 GENIE transport only\r\n");
    }

    s_genie.live        = (s_genie.rs485_up || s_genie.usb_up);
    s_genie.initialized = true;

    APP_PRINT("[GENIE] init done: rs485=%u usb=%u live=%u\r\n",
              s_genie.rs485_up ? 1U : 0U, s_genie.usb_up ? 1U : 0U, s_genie.live ? 1U : 0U);
    return s_genie.live;
}

/*******************************************************************************************************************//**
 * @brief Polls the RS485/USB transports, feeds bytes to the parsers and services completed frames.
 **********************************************************************************************************************/

void R_APP_Genie_Process(uint32_t elapsed_ms)
{
    if (0U == elapsed_ms)
    {
        return;
    }

    if (s_genie.rs485_up)
    {
        r_app_rs485_status_t status;
        fsp_err_t            err;

        (void) memset(&status, 0, sizeof(status));
        err = R_APP_Rs485_Process(elapsed_ms, &status);

        if (((FSP_SUCCESS != err) && (FSP_ERR_TIMEOUT != err)) ||
            (R_APP_RS485_STATE_FAULT == status.state))
        {
            if (FSP_SUCCESS == R_APP_Rs485_Recover())
            {
                APP_PRINT("[GENIE] RS485 transport recovered\r\n");
            }
            else
            {
                APP_PRINT("[GENIE] RS485 recovery failed; transport disabled\r\n");
                s_genie.rs485_up = false;
            }
        }
        else if (status.frame_received)
        {
            uint16_t i;

            for (i = 0U; i < status.rx_frame.length; i++)
            {
                genie_feed_byte((uint8_t) GENIE_TRANSPORT_RS485, 0U, status.rx_frame.data[i]);
            }
        }
    }

    if (s_genie.usb_up)
    {
        r_app_usb_status_t status;
        fsp_err_t          err;

        (void) memset(&status, 0, sizeof(status));
        err = R_APP_Usb_Process(elapsed_ms, &status);

        if ((FSP_SUCCESS != err) || (R_APP_USB_STATE_FAULT == status.state))
        {
            if (FSP_SUCCESS == R_APP_Usb_Recover())
            {
                APP_PRINT("[GENIE] USB transport recovered\r\n");
            }
            else
            {
                APP_PRINT("[GENIE] USB recovery failed; transport disabled\r\n");
                s_genie.usb_up = false;
            }
        }
        else
        {
            uint32_t port;

            for (port = 0U; port < (uint32_t) R_USB_CDC_PORT_COUNT; port++)
            {
                uint8_t buf[64];

                for (;;)
                {
                    uint32_t read_now = 0U;
                    uint32_t i;

                    (void) R_APP_Usb_ReadRaw((r_usb_cdc_port_t) port, buf, (uint32_t) sizeof(buf), &read_now);
                    if (0U == read_now)
                    {
                        break;
                    }
                    for (i = 0U; i < read_now; i++)
                    {
                        genie_feed_byte((uint8_t) GENIE_TRANSPORT_USB, (uint8_t) port, buf[i]);
                    }
                    if (read_now < (uint32_t) sizeof(buf))
                    {
                        break;
                    }
                }
            }
        }
    }
}

/*******************************************************************************************************************//**
 * @brief Copies GENIE transport/controller status into p_status.
 **********************************************************************************************************************/

void R_APP_Genie_GetStatus(r_app_genie_status_t * p_status)
{
    r_app_snapshot_t const * snap;

    if (NULL == p_status)
    {
        return;
    }

    (void) memset(p_status, 0, sizeof(*p_status));
    p_status->initialized   = s_genie.initialized;
    p_status->rs485_up      = s_genie.rs485_up;
    p_status->usb_up        = s_genie.usb_up;
    p_status->has_password  = s_genie.has_password;
    p_status->points        = s_genie.points;
    p_status->frames_rx     = s_genie.frames_rx;
    p_status->frames_tx     = s_genie.frames_tx;
    p_status->frames_error  = s_genie.frames_error;

    snap = R_APP_Runtime_GetSnapshot();
    if (NULL != snap)
    {
        p_status->running      = genie_is_running(snap);
        p_status->secret_mode  = genie_is_secret(&s_genie, snap);
    }
}

/*******************************************************************************************************************//**
 * @brief Enables or disables GENIE secret mode.
 **********************************************************************************************************************/

void R_APP_Genie_SetSecretMode(bool secret)
{
    s_genie.secret = secret;
}

/*******************************************************************************************************************//**
 * @brief Returns whether GENIE secret mode is active.
 **********************************************************************************************************************/

bool R_APP_Genie_IsSecretMode(void)
{
    r_app_snapshot_t const * snap = R_APP_Runtime_GetSnapshot();

    if (NULL == snap)
    {
        return s_genie.secret;
    }
    return genie_is_secret(&s_genie, snap);
}

/***********************************************************************************************************************
 * Private functions: self-test (fake snapshot/state, live=false: no queue posts, no transport, no Flash)
 **********************************************************************************************************************/

static uint8_t  s_test_buf[32];
static uint16_t s_test_len;
static uint32_t s_test_frames;

static void genie_test_cb(uint8_t const * p_payload, uint16_t length, void * p_context)
{
    (void) p_context;
    s_test_len = (length <= (uint16_t) sizeof(s_test_buf)) ? length : (uint16_t) sizeof(s_test_buf);
    if (s_test_len > 0U)
    {
        (void) memcpy(s_test_buf, p_payload, (size_t) s_test_len);
    }
    s_test_frames++;
}

static bool genie_expect(r_app_genie_state_t *  p_state,
                         r_app_snapshot_t const * snap,
                         uint8_t const *        p_request,
                         uint16_t               request_len,
                         uint8_t                expect_prefix,
                         uint8_t const *        p_expect_body,
                         uint16_t               expect_len)
{
    uint8_t  frame[GENIE_FRAME_BUF_LEN];
    uint16_t frame_len;
    uint16_t body_len;
    uint16_t i;
    bool     done = false;
    r_genie_parser_t parser;

    frame_len = genie_dispatch(p_state, snap, p_request, request_len, frame, (uint16_t) sizeof(frame));
    if (frame_len < 5U)
    {
        return false;
    }
    body_len = (uint16_t) (frame_len - 5U);
    if ((R_GENIE_PROTO_STX != frame[0]) || (expect_prefix != frame[1]) ||
        (R_GENIE_PROTO_ETX != frame[frame_len - 1U]) || (body_len != expect_len) ||
        (0 != memcmp(&frame[2], p_expect_body, (size_t) expect_len)))
    {
        return false;
    }

    /* The encoded frame must round-trip through the reference parser (checksum included). */
    s_test_len    = 0U;
    s_test_frames = 0U;
    R_GENIE_Proto_Init(&parser);
    for (i = 0U; i < frame_len; i++)
    {
        done = R_GENIE_Proto_FeedByte(&parser, frame[i], genie_test_cb, NULL);
    }
    return (done && (1U == s_test_frames) && ((uint16_t) (expect_len + 1U) == s_test_len) &&
            (expect_prefix == s_test_buf[0]) &&
            (0 == memcmp(&s_test_buf[1], p_expect_body, (size_t) expect_len)));
}

static bool genie_expect_str(r_app_genie_state_t *  p_state,
                             r_app_snapshot_t const * snap,
                             char const *           p_request,
                             uint8_t                expect_prefix,
                             char const *           p_expect_body)
{
    return genie_expect(p_state,
                        snap,
                        (uint8_t const *) p_request,
                        (uint16_t) strlen(p_request),
                        expect_prefix,
                        (uint8_t const *) p_expect_body,
                        (uint16_t) strlen(p_expect_body));
}

static bool genie_encoder_roundtrip(void)
{
    uint8_t          frame[GENIE_FRAME_BUF_LEN];
    uint16_t         frame_len;
    uint16_t         i;
    bool             done = false;
    r_genie_parser_t parser;

    frame_len = R_GENIE_Proto_EncodeResponse(frame, (uint16_t) sizeof(frame),
                                             (uint8_t const *) "MR02121", 7U);
    if (7U + 5U != frame_len)
    {
        return false;
    }
    s_test_len    = 0U;
    s_test_frames = 0U;
    R_GENIE_Proto_Init(&parser);
    for (i = 0U; i < frame_len; i++)
    {
        done = R_GENIE_Proto_FeedByte(&parser, frame[i], genie_test_cb, NULL);
    }
    if (!done || (1U != s_test_frames) || (8U != s_test_len) ||
        (0 != memcmp(s_test_buf, "#MR02121", 8U)))
    {
        return false;
    }

    frame_len = R_GENIE_Proto_EncodeError(frame, (uint16_t) sizeof(frame), R_GENIE_ERR_VALUE_RANGE);
    if (6U != frame_len)
    {
        return false;
    }
    s_test_len    = 0U;
    s_test_frames = 0U;
    R_GENIE_Proto_Init(&parser);
    for (i = 0U; i < frame_len; i++)
    {
        done = R_GENIE_Proto_FeedByte(&parser, frame[i], genie_test_cb, NULL);
    }
    return (done && (1U == s_test_frames) && (2U == s_test_len) &&
            (0 == memcmp(s_test_buf, "%4", 2U)));
}

/*******************************************************************************************************************//**
 * @brief Runs GENIE dispatcher/encoder self-tests.
 **********************************************************************************************************************/

int32_t R_APP_Genie_GetAnalogValue(void)
{
    /* Clamped at write time to 0..4000; 0 when no BW G value was ever written. */
    return s_genie.analog_valid ? s_genie.analog_pv : 0;
}

bool R_APP_Genie_GetLadderPage(uint32_t page, uint8_t * p_elem)
{
    if ((NULL == p_elem) || (page < 1U) || (page > (uint32_t) GENIE_PAGES) ||
        (!s_genie.ladder_valid[page - 1U]))
    {
        return false;
    }
    (void) memcpy(p_elem, s_genie.ladder[page - 1U], GENIE_LADDER_ELEM_LEN);
    return true;
}

bool R_APP_Genie_GetCoilState(uint32_t ty_index, uint32_t num)
{
    r_app_snapshot_t const * snap = R_APP_Runtime_GetSnapshot();

    if (NULL == snap)
    {
        return false;
    }
    return ('1' == genie_coil_state(&s_genie, snap, ty_index, num));
}

bool R_APP_Genie_SelfTest(void)
{
    r_app_genie_state_t state;
    r_app_snapshot_t    snap;
    bool                ok = true;
    uint8_t             elem[GENIE_LADDER_ELEM_LEN];
    uint8_t             req[64];
    uint8_t             exp_body[48];
    uint16_t            pos;

    (void) memset(&state, 0, sizeof(state));
    state.points = (uint8_t) R_APP_GENIE_POINTS_20; /* live=false: product side effects disabled. */

    (void) memset(&snap, 0, sizeof(snap));
    snap.prog_count    = 1U;
    snap.prog[0].state = PGM_READY;
    snap.relay_mask    = 0x01U; /* Q1 ON. */
    snap.input_mask    = 0x02U; /* X2 ON. */
    snap.rtc_valid     = true;
    snap.year          = 2026U;
    snap.month         = 12U;
    snap.day           = 24U;
    snap.hour          = 8U;
    snap.minute        = 30U;
    (void) memcpy(snap.fw_version, "V2.1.0", 7U);

    ok = ok && genie_encoder_roundtrip();

    /* MR / structural errors. */
    ok = ok && genie_expect_str(&state, &snap, "?MR", R_GENIE_PROTO_PREFIX_RESPONSE, "MR02121");
    ok = ok && genie_expect_str(&state, &snap, "?MRX", R_GENIE_PROTO_PREFIX_ERROR, "1");
    ok = ok && genie_expect_str(&state, &snap, "?ZZ", R_GENIE_PROTO_PREFIX_ERROR, "1");
    ok = ok && genie_expect_str(&state, &snap, "MR", R_GENIE_PROTO_PREFIX_ERROR, "1");

    /* CR mapping: Q from relay_mask, I from input_mask, FF broadcast counts. */
    ok = ok && genie_expect_str(&state, &snap, "?CRQ01", R_GENIE_PROTO_PREFIX_RESPONSE, "CR1");
    ok = ok && genie_expect_str(&state, &snap, "?CRQ02", R_GENIE_PROTO_PREFIX_RESPONSE, "CR0");
    ok = ok && genie_expect_str(&state, &snap, "?CRQFF", R_GENIE_PROTO_PREFIX_RESPONSE, "CR10000000");
    ok = ok && genie_expect_str(&state, &snap, "?CRI02", R_GENIE_PROTO_PREFIX_RESPONSE, "CR1");
    ok = ok && genie_expect_str(&state, &snap, "?CRX01", R_GENIE_PROTO_PREFIX_ERROR, "4");

    /* PA password read/write (RAM only). */
    ok = ok && genie_expect_str(&state, &snap, "?PA0", R_GENIE_PROTO_PREFIX_RESPONSE, "PA000000");
    ok = ok && genie_expect_str(&state, &snap, "?PA11234", R_GENIE_PROTO_PREFIX_RESPONSE, "PA11");
    ok = ok && genie_expect_str(&state, &snap, "?PA0", R_GENIE_PROTO_PREFIX_RESPONSE, "PA012341");
    ok = ok && genie_expect_str(&state, &snap, "?PA112A4", R_GENIE_PROTO_PREFIX_ERROR, "4");
    ok = ok && genie_expect_str(&state, &snap, "?PA9", R_GENIE_PROTO_PREFIX_ERROR, "4");

    /* MW points + MR reflects it. */
    ok = ok && genie_expect_str(&state, &snap, "?MW9", R_GENIE_PROTO_PREFIX_ERROR, "4");
    ok = ok && genie_expect_str(&state, &snap, "?MW1", R_GENIE_PROTO_PREFIX_RESPONSE, "MW1");
    ok = ok && genie_expect_str(&state, &snap, "?MR", R_GENIE_PROTO_PREFIX_RESPONSE, "MR02111");

    /* FC EEPROM check: IX=1 (internal Data Flash), EX=0. */
    ok = ok && genie_expect_str(&state, &snap, "?FC2", R_GENIE_PROTO_PREFIX_RESPONSE, "FC210");
    ok = ok && genie_expect_str(&state, &snap, "?FC9", R_GENIE_PROTO_PREFIX_ERROR, "4");

    /* LR default page, then LW -> LR round-trip. */
    genie_ladder_default(elem);
    pos = 0U;
    (void) memcpy(&exp_body[pos], "LR01", 4U);
    pos = (uint16_t) (pos + 4U);
    (void) memcpy(&exp_body[pos], elem, (size_t) GENIE_LADDER_ELEM_LEN);
    pos = (uint16_t) (pos + GENIE_LADDER_ELEM_LEN);
    ok = ok && genie_expect(&state, &snap, (uint8_t const *) "?LR01", 5U,
                            R_GENIE_PROTO_PREFIX_RESPONSE, exp_body, pos);
    elem[0] = (uint8_t) 'T';
    elem[1] = (uint8_t) '1';
    elem[8] = (uint8_t) '5'; /* first V digit. */
    (void) memcpy(req, "?LW01", 5U);
    (void) memcpy(&req[5], elem, (size_t) GENIE_LADDER_ELEM_LEN);
    ok = ok && genie_expect(&state, &snap, req, (uint16_t) (5U + GENIE_LADDER_ELEM_LEN),
                            R_GENIE_PROTO_PREFIX_RESPONSE, (uint8_t const *) "LW01", 4U);
    (void) memcpy(&exp_body[pos - GENIE_LADDER_ELEM_LEN], elem, (size_t) GENIE_LADDER_ELEM_LEN);
    ok = ok && genie_expect(&state, &snap, (uint8_t const *) "?LR01", 5U,
                            R_GENIE_PROTO_PREFIX_RESPONSE, exp_body, pos);
    ok = ok && genie_expect_str(&state, &snap, "?LR16", R_GENIE_PROTO_PREFIX_ERROR, "4");

    /* FW -> FR round-trip (timer, 24-byte content), short FW rejected. */
    (void) memcpy(req, "?FWT01", 6U);
    (void) memset(&req[6], (int) '0', (size_t) GENIE_FB_LEN_TIMER);
    req[6] = (uint8_t) '1';
    ok = ok && genie_expect(&state, &snap, req, (uint16_t) (6U + GENIE_FB_LEN_TIMER),
                            R_GENIE_PROTO_PREFIX_RESPONSE, (uint8_t const *) "FWT01", 5U);
    (void) memcpy(exp_body, "FRT01", 5U);
    (void) memcpy(&exp_body[5], &req[6], (size_t) GENIE_FB_LEN_TIMER);
    ok = ok && genie_expect(&state, &snap, (uint8_t const *) "?FRT01", 6U,
                            R_GENIE_PROTO_PREFIX_RESPONSE, exp_body,
                            (uint16_t) (5U + GENIE_FB_LEN_TIMER));
    ok = ok && genie_expect_str(&state, &snap, "?FWT0100000000", R_GENIE_PROTO_PREFIX_ERROR, "1");
    ok = ok && genie_expect_str(&state, &snap, "?FRG01", R_GENIE_PROTO_PREFIX_RESPONSE, "FRG010000000000");

    /* BW -> BR round-trip (timer 5 bytes, RTC 4-byte read of the 5-byte write). */
    ok = ok && genie_expect_str(&state, &snap, "?BWT0100100", R_GENIE_PROTO_PREFIX_RESPONSE, "BW");
    ok = ok && genie_expect_str(&state, &snap, "?BRT01", R_GENIE_PROTO_PREFIX_RESPONSE, "BR00100");
    ok = ok && genie_expect_str(&state, &snap, "?BWR0110830", R_GENIE_PROTO_PREFIX_RESPONSE, "BW");
    ok = ok && genie_expect_str(&state, &snap, "?BRR01", R_GENIE_PROTO_PREFIX_RESPONSE, "BR1083");
    ok = ok && genie_expect_str(&state, &snap, "?BWR012460", R_GENIE_PROTO_PREFIX_ERROR, "4");

    /* CW M overlay then CR reads it back; CW Q09 out of range for 8 relays. */
    ok = ok && genie_expect_str(&state, &snap, "?CWM051", R_GENIE_PROTO_PREFIX_RESPONSE, "CW");
    ok = ok && genie_expect_str(&state, &snap, "?CRM05", R_GENIE_PROTO_PREFIX_RESPONSE, "CR1");
    ok = ok && genie_expect_str(&state, &snap, "?CRM06", R_GENIE_PROTO_PREFIX_RESPONSE, "CR0");
    ok = ok && genie_expect_str(&state, &snap, "?CWQ091", R_GENIE_PROTO_PREFIX_ERROR, "4");
    ok = ok && genie_expect_str(&state, &snap, "?CWQ011", R_GENIE_PROTO_PREFIX_RESPONSE, "CW");

    /* CL clears GENIE images (BR returns to zeros). */
    ok = ok && genie_expect_str(&state, &snap, "?CL", R_GENIE_PROTO_PREFIX_RESPONSE, "CL");
    ok = ok && genie_expect_str(&state, &snap, "?BRT01", R_GENIE_PROTO_PREFIX_RESPONSE, "BR00000");

    /* RUN-mode guard: LW/FW/CL/FC disabled with '2', CW still allowed. (Rebuild the LW request: req
     * currently holds the FW test frame.) */
    (void) memcpy(req, "?LW01", 5U);
    (void) memcpy(&req[5], elem, (size_t) GENIE_LADDER_ELEM_LEN);
    snap.prog[0].state = PGM_RUNNING;
    ok = ok && genie_expect(&state, &snap, req, (uint16_t) (5U + GENIE_LADDER_ELEM_LEN),
                            R_GENIE_PROTO_PREFIX_ERROR, (uint8_t const *) "2", 1U);
    ok = ok && genie_expect_str(&state, &snap, "?CL", R_GENIE_PROTO_PREFIX_ERROR, "2");
    ok = ok && genie_expect_str(&state, &snap, "?FC1", R_GENIE_PROTO_PREFIX_ERROR, "2");
    ok = ok && genie_expect_str(&state, &snap, "?CWQ021", R_GENIE_PROTO_PREFIX_RESPONSE, "CW");
    ok = ok && genie_expect_str(&state, &snap, "?MR", R_GENIE_PROTO_PREFIX_RESPONSE, "MR12111");
    snap.prog[0].state = PGM_READY;

    /* Secret-mode guard via product SAFE state: writes disabled with '3'. */
    snap.safety_active = true;
    ok = ok && genie_expect(&state, &snap, req, (uint16_t) (5U + GENIE_LADDER_ELEM_LEN),
                            R_GENIE_PROTO_PREFIX_ERROR, (uint8_t const *) "3", 1U);
    snap.safety_active = false;

    APP_PRINT("[GENIE] self-test dispatcher/encoders: %s\r\n", ok ? "PASS" : "FAIL");
    return ok;
}
