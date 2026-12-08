/*******************************************************************************************************************//**
 * @file r_app_rs485.c
 * @brief Implementation of the R_APP_RS485 Smart Relay RS485 bus & transaction controller.
 *
 * @req RRS485-CR-025, RRS485-CR-026, RRS485-CR-027, RRS485-CR-028, RRS485-CR-029, RRS485-CR-030
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_rs485.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_rs485_rt
{
    r_app_rs485_state_t state;
    r_app_rs485_cfg_t   cfg;
    bool                awaiting_response;
    uint32_t            wait_elapsed_ms;
    uint32_t            consecutive_errors;
    uint32_t            frames_rx_total;
    uint32_t            frames_tx_total;
} r_app_rs485_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_rs485_sat_add(uint32_t value, uint32_t increment);
static void     r_app_rs485_reset_runtime(void);
static void     r_app_rs485_record_error(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_rs485_rt_t g_r_app_rs485 = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_RS485
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_RS485 and opens R_RS485_SVC with optional baudrate and fault thresholds.
 * @req RRS485-CR-026, RRS485-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_Init(r_app_rs485_cfg_t const * const p_cfg)
{
    fsp_err_t         err;
    r_app_rs485_cfg_t eff_cfg;

    if (R_APP_RS485_STATE_UNINITIALIZED != g_r_app_rs485.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.baud_rate              = R_RS485_SVC_DEFAULT_BAUDRATE;
        eff_cfg.response_timeout_ms    = R_APP_RS485_DEFAULT_RESPONSE_TIMEOUT_MS;
        eff_cfg.max_consecutive_errors = R_APP_RS485_DEFAULT_MAX_ERRORS;
    }
    else
    {
        if ((0U == p_cfg->response_timeout_ms) || (0U == p_cfg->max_consecutive_errors))
        {
            return FSP_ERR_INVALID_ARGUMENT;
        }
        eff_cfg = *p_cfg;
        if (0U == eff_cfg.baud_rate)
        {
            eff_cfg.baud_rate = R_RS485_SVC_DEFAULT_BAUDRATE;
        }
    }

    err = R_RS485_SVC_Init(eff_cfg.baud_rate);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_app_rs485_reset_runtime();
    g_r_app_rs485.cfg   = eff_cfg;
    g_r_app_rs485.state = R_APP_RS485_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_RS485 and underlying R_RS485_SVC.
 * @req RRS485-CR-026
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_Close(void)
{
    fsp_err_t err;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_RS485_SVC_Close();
    r_app_rs485_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Steps RS485 service framing, tracks half-duplex response timeouts, and reports bus health.
 * @req RRS485-CR-027, RRS485-CR-029, RRS485-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_Process(uint32_t elapsed_ms, r_app_rs485_status_t * const p_status)
{
    fsp_err_t err       = FSP_SUCCESS;
    bool      got_frame = false;
    bool      timed_out = false;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    memset(p_status, 0, sizeof(*p_status));

    if (R_APP_RS485_STATE_FAULT != g_r_app_rs485.state)
    {
        err = R_RS485_SVC_Process(elapsed_ms, &got_frame, &p_status->rx_frame);

        if (FSP_SUCCESS != err)
        {
            r_app_rs485_record_error();
        }
        else if (got_frame)
        {
            g_r_app_rs485.frames_rx_total = r_app_rs485_sat_add(g_r_app_rs485.frames_rx_total, 1U);

            if (g_r_app_rs485.awaiting_response)
            {
                g_r_app_rs485.awaiting_response  = false;
                g_r_app_rs485.wait_elapsed_ms    = 0U;
                g_r_app_rs485.consecutive_errors = 0U;
                g_r_app_rs485.state              = R_APP_RS485_STATE_READY;
            }
        }
        else if (g_r_app_rs485.awaiting_response && (!R_RS485_SVC_IsTxBusy()))
        {
            g_r_app_rs485.wait_elapsed_ms = r_app_rs485_sat_add(g_r_app_rs485.wait_elapsed_ms, elapsed_ms);

            if (g_r_app_rs485.wait_elapsed_ms >= g_r_app_rs485.cfg.response_timeout_ms)
            {
                g_r_app_rs485.awaiting_response = false;
                g_r_app_rs485.wait_elapsed_ms   = 0U;
                timed_out                       = true;
                r_app_rs485_record_error();
                err = FSP_ERR_TIMEOUT;
            }
        }
    }

    p_status->state              = g_r_app_rs485.state;
    p_status->frame_received     = got_frame;
    p_status->response_timed_out = timed_out;
    p_status->awaiting_response  = g_r_app_rs485.awaiting_response;
    p_status->consecutive_errors = g_r_app_rs485.consecutive_errors;
    p_status->frames_rx_total    = g_r_app_rs485.frames_rx_total;
    p_status->frames_tx_total    = g_r_app_rs485.frames_tx_total;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Recovers from DEGRADED/FAULT state by closing and re-opening R_RS485_SVC at saved baudrate.
 * @req RRS485-CR-029
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_Recover(void)
{
    fsp_err_t err;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_RS485_SVC_IsReady())
    {
        (void) R_RS485_SVC_Close();
    }

    err = R_RS485_SVC_Init(g_r_app_rs485.cfg.baud_rate);
    if (FSP_SUCCESS != err)
    {
        g_r_app_rs485.state = R_APP_RS485_STATE_FAULT;
        return err;
    }

    g_r_app_rs485.awaiting_response  = false;
    g_r_app_rs485.wait_elapsed_ms    = 0U;
    g_r_app_rs485.consecutive_errors = 0U;
    g_r_app_rs485.state              = R_APP_RS485_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Transmits a raw RS485 frame and optionally arms the response-timeout tracker.
 * @req RRS485-CR-028, RRS485-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_SendRaw(uint8_t const * const p_data, uint16_t length, bool expect_reply)
{
    fsp_err_t err;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_RS485_STATE_FAULT == g_r_app_rs485.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_RS485_SVC_SendFrame(p_data, length);
    if (FSP_SUCCESS == err)
    {
        g_r_app_rs485.frames_tx_total = r_app_rs485_sat_add(g_r_app_rs485.frames_tx_total, 1U);
        if (expect_reply)
        {
            g_r_app_rs485.awaiting_response = true;
            g_r_app_rs485.wait_elapsed_ms   = 0U;
        }
    }
    else
    {
        r_app_rs485_record_error();
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Transmits a Modbus RTU PDU (with auto-appended CRC-16) and optionally arms response timeout.
 * @req RRS485-CR-028, RRS485-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_SendModbusRequest(uint8_t const * const p_pdu,
                                        uint16_t pdu_length,
                                        bool expect_reply)
{
    fsp_err_t err;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_RS485_STATE_FAULT == g_r_app_rs485.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_RS485_SVC_SendModbusFrame(p_pdu, pdu_length);
    if (FSP_SUCCESS == err)
    {
        g_r_app_rs485.frames_tx_total = r_app_rs485_sat_add(g_r_app_rs485.frames_tx_total, 1U);
        if (expect_reply)
        {
            g_r_app_rs485.awaiting_response = true;
            g_r_app_rs485.wait_elapsed_ms   = 0U;
        }
    }
    else
    {
        r_app_rs485_record_error();
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Updates RS485 baudrate at runtime and saves it for recovery.
 * @req RRS485-CR-028, RRS485-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Rs485_SetBaudRate(uint32_t baud_rate)
{
    fsp_err_t err;

    if (R_APP_RS485_STATE_UNINITIALIZED == g_r_app_rs485.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_RS485_STATE_FAULT == g_r_app_rs485.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_RS485_SVC_SetBaudRate(baud_rate);
    if (FSP_SUCCESS == err)
    {
        g_r_app_rs485.cfg.baud_rate = baud_rate;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns current health state of R_APP_RS485.
 * @req RRS485-CR-026, RRS485-CR-029
 **********************************************************************************************************************/
r_app_rs485_state_t R_APP_Rs485_GetState(void)
{
    return g_r_app_rs485.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_rs485_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_rs485_reset_runtime(void)
{
    memset(&g_r_app_rs485, 0, sizeof(g_r_app_rs485));
    g_r_app_rs485.state = R_APP_RS485_STATE_UNINITIALIZED;
}

static void r_app_rs485_record_error(void)
{
    g_r_app_rs485.consecutive_errors = r_app_rs485_sat_add(g_r_app_rs485.consecutive_errors, 1U);

    if (g_r_app_rs485.consecutive_errors >= (uint32_t) g_r_app_rs485.cfg.max_consecutive_errors)
    {
        g_r_app_rs485.state = R_APP_RS485_STATE_FAULT;
    }
    else
    {
        g_r_app_rs485.state = R_APP_RS485_STATE_DEGRADED;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_RS485)
 **********************************************************************************************************************/
