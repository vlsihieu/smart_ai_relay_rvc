/*******************************************************************************************************************//**
 * @file r_rs485_service.c
 * @brief Implementation of the R_RS485_SVC framed RS485 & Modbus RTU transport service.
 *
 * @req RRS485-CR-018, RRS485-CR-019, RRS485-CR-020, RRS485-CR-021, RRS485-CR-022, RRS485-CR-023, RRS485-CR-024
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_rs485_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_rs485_svc_rx_ctx
{
    uint8_t  buf[R_RS485_SVC_MAX_FRAME_LEN];
    uint16_t len;
    bool     truncated;
    uint32_t silence_ms;
} r_rs485_svc_rx_ctx_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_rs485_svc_sat_add(uint32_t value, uint32_t increment);
static void     r_rs485_svc_reset_rx(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static bool                 g_r_rs485_svc_opened  = false;
static uint32_t             g_r_rs485_svc_now_ms  = 0U;
static r_rs485_svc_rx_ctx_t g_r_rs485_svc_rx      = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_RS485_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_RS485_SVC, opens R_RS485, and applies custom baudrate (with Close rollback on failure).
 * @req RRS485-CR-020, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_Init(uint32_t baud_rate)
{
    fsp_err_t err;
    uint32_t  eff_baud = (0U == baud_rate) ? R_RS485_SVC_DEFAULT_BAUDRATE : baud_rate;

    if (g_r_rs485_svc_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if ((eff_baud < R_RS485_MIN_BAUDRATE) || (eff_baud > R_RS485_MAX_BAUDRATE))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_RS485_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    if (eff_baud != R_RS485_DEFAULT_BAUDRATE)
    {
        err = R_RS485_SetBaudRate(eff_baud);
        if (FSP_SUCCESS != err)
        {
            (void) R_RS485_Close();
            return err;
        }
    }

    g_r_rs485_svc_now_ms = 0U;
    r_rs485_svc_reset_rx();
    g_r_rs485_svc_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_RS485_SVC and underlying R_RS485 driver.
 * @req RRS485-CR-020
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_Close(void)
{
    fsp_err_t err;

    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err                  = R_RS485_Close();
    g_r_rs485_svc_opened = false;
    g_r_rs485_svc_now_ms = 0U;
    r_rs485_svc_reset_rx();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_RS485_SVC is initialized.
 * @req RRS485-CR-020
 **********************************************************************************************************************/
bool R_RS485_SVC_IsReady(void)
{
    return g_r_rs485_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Steps monotonic RS485 watchdog and assembles incoming bytes into silence-delimited frames.
 *
 * @req RRS485-CR-021, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_Process(uint32_t elapsed_ms,
                              bool * const p_frame_ready,
                              r_rs485_svc_frame_t * const p_frame)
{
    uint8_t  temp[32];
    uint32_t read_now;
    uint32_t total_read = 0U;
    uint32_t idx;

    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_frame_ready) || (NULL == p_frame))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_frame_ready = false;

    /* [RRS485-CR-021] Advance monotonic millisecond counter (wrapping naturally as uint32_t for R_RS485_Poll). */
    g_r_rs485_svc_now_ms += elapsed_ms;
    R_RS485_Poll(g_r_rs485_svc_now_ms);

    /* Drain available RX bytes from driver ring buffer into frame assembler. */
    while (0U != (read_now = R_RS485_Read(temp, (uint32_t) sizeof(temp))))
    {
        total_read += read_now;

        for (idx = 0U; idx < read_now; idx++)
        {
            if (g_r_rs485_svc_rx.len < R_RS485_SVC_MAX_FRAME_LEN)
            {
                g_r_rs485_svc_rx.buf[g_r_rs485_svc_rx.len] = temp[idx];
                g_r_rs485_svc_rx.len++;
            }
            else
            {
                g_r_rs485_svc_rx.truncated = true;
            }
        }
    }

    if (total_read > 0U)
    {
        g_r_rs485_svc_rx.silence_ms = 0U;
    }
    else if (g_r_rs485_svc_rx.len > 0U)
    {
        g_r_rs485_svc_rx.silence_ms = r_rs485_svc_sat_add(g_r_rs485_svc_rx.silence_ms, elapsed_ms);

        if (g_r_rs485_svc_rx.silence_ms >= R_RS485_SVC_INTERBYTE_SILENCE_MS)
        {
            memcpy(p_frame->data, g_r_rs485_svc_rx.buf, g_r_rs485_svc_rx.len);
            p_frame->length    = g_r_rs485_svc_rx.len;
            p_frame->truncated = g_r_rs485_svc_rx.truncated;
            p_frame->crc_valid = (!p_frame->truncated) &&
                                 R_RS485_SVC_VerifyModbusCrc(p_frame->data, p_frame->length);
            *p_frame_ready     = true;

            r_rs485_svc_reset_rx();
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Sends a raw frame non-blockingly over RS485.
 * @req RRS485-CR-022, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_SendFrame(uint8_t const * const p_data, uint16_t length)
{
    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_data) || (0U == length) || (length > R_RS485_SVC_MAX_FRAME_LEN))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    return R_RS485_WriteAsync(p_data, (uint32_t) length);
}

/*******************************************************************************************************************//**
 * @brief Appends little-endian CRC-16/Modbus to p_pdu and sends atomically over RS485.
 * @req RRS485-CR-022, RRS485-CR-023, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_SendModbusFrame(uint8_t const * const p_pdu, uint16_t pdu_length)
{
    uint8_t  frame_buf[R_RS485_SVC_MAX_FRAME_LEN];
    uint16_t crc;

    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_pdu) || (0U == pdu_length) || (pdu_length > (R_RS485_SVC_MAX_FRAME_LEN - 2U)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    memcpy(frame_buf, p_pdu, pdu_length);
    crc = R_RS485_SVC_CalcCrc16(p_pdu, pdu_length);
    frame_buf[pdu_length]      = (uint8_t) (crc & 0xFFU);
    frame_buf[pdu_length + 1U] = (uint8_t) ((crc >> 8U) & 0xFFU);

    return R_RS485_WriteAsync(frame_buf, (uint32_t) pdu_length + 2U);
}

/*******************************************************************************************************************//**
 * @brief Changes RS485 baudrate through the service boundary (deferred safely if TX busy).
 * @req RRS485-CR-022, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_SetBaudRate(uint32_t baud_rate)
{
    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_RS485_SetBaudRate(baud_rate);
}

/*******************************************************************************************************************//**
 * @brief Retrieves RS485 bus statistics snapshot through the service boundary.
 * @req RRS485-CR-022, RRS485-CR-024
 **********************************************************************************************************************/
fsp_err_t R_RS485_SVC_GetStats(r_rs485_stats_t * const p_stats)
{
    if (!g_r_rs485_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_RS485_GetStats(p_stats);
}

/*******************************************************************************************************************//**
 * @brief Returns true if RS485 transmitter is currently active.
 * @req RRS485-CR-022
 **********************************************************************************************************************/
bool R_RS485_SVC_IsTxBusy(void)
{
    return g_r_rs485_svc_opened && R_RS485_IsTxBusy();
}

/*******************************************************************************************************************//**
 * @brief Flushes driver RX/TX buffers and resets partial service RX frame assembly.
 * @req RRS485-CR-022
 **********************************************************************************************************************/
void R_RS485_SVC_Flush(void)
{
    if (!g_r_rs485_svc_opened)
    {
        return;
    }

    R_RS485_FlushTx();
    R_RS485_FlushRx();
    r_rs485_svc_reset_rx();
}

/*******************************************************************************************************************//**
 * @brief Computes standard CRC-16/Modbus (poly 0xA001, init 0xFFFF).
 * @req RRS485-CR-023
 **********************************************************************************************************************/
uint16_t R_RS485_SVC_CalcCrc16(uint8_t const * const p_data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;
    uint16_t idx;
    uint8_t  bit;

    if ((NULL == p_data) || (0U == length))
    {
        return 0xFFFFU;
    }

    for (idx = 0U; idx < length; idx++)
    {
        crc ^= (uint16_t) p_data[idx];

        for (bit = 0U; bit < 8U; bit++)
        {
            if (0U != (crc & 0x0001U))
            {
                crc = (uint16_t) ((crc >> 1U) ^ 0xA001U);
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return crc;
}

/*******************************************************************************************************************//**
 * @brief Verifies trailing little-endian CRC-16/Modbus on a frame of length >= 4 bytes.
 * @req RRS485-CR-023
 **********************************************************************************************************************/
bool R_RS485_SVC_VerifyModbusCrc(uint8_t const * const p_frame, uint16_t length)
{
    uint16_t expected;
    uint16_t received;

    if ((NULL == p_frame) || (length < 4U))
    {
        return false;
    }

    expected = R_RS485_SVC_CalcCrc16(p_frame, (uint16_t) (length - 2U));
    received = (uint16_t) ((uint16_t) p_frame[length - 2U] |
                           ((uint16_t) p_frame[length - 1U] << 8U));

    return (expected == received);
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_rs485_svc_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_rs485_svc_reset_rx(void)
{
    memset(&g_r_rs485_svc_rx, 0, sizeof(g_r_rs485_svc_rx));
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RS485_SVC)
 **********************************************************************************************************************/
