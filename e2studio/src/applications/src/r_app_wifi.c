/*******************************************************************************************************************//**
 * @file r_app_wifi.c
 * @brief Implementation of the R_APP_WIFI Smart Relay Wi-Fi TCP & Transparent application controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_CJM410_SVC directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RCJM410-CR-025, RCJM410-CR-026, RCJM410-CR-027, RCJM410-CR-028, RCJM410-CR-029, RCJM410-CR-030
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_wifi.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_wifi_rt
{
    r_app_wifi_state_t state;
    r_app_wifi_cfg_t   cfg;
    uint32_t           lines_rx_total;
    uint32_t           ping_ack_count;
} r_app_wifi_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t        r_app_wifi_sat_add(uint32_t value, uint32_t increment);
static void            r_app_wifi_reset_runtime(void);
static cjm410_status_t r_app_wifi_apply_startup(r_app_wifi_cfg_t const * const p_cfg);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_wifi_rt_t g_r_app_wifi = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_WIFI
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_WIFI, brings up R_CJM410_SVC, and optionally provisions SoftAP + TCP Server.
 * @req RCJM410-CR-026, RCJM410-CR-030
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_Init(r_app_wifi_cfg_t const * const p_cfg)
{
    r_app_wifi_cfg_t eff_cfg;
    cjm410_status_t  status;

    if (R_APP_WIFI_STATE_UNINITIALIZED != g_r_app_wifi.state)
    {
        return CJM410_STATUS_BUSY;
    }

    if (NULL == p_cfg)
    {
        memset(&eff_cfg, 0, sizeof(eff_cfg));
        eff_cfg.configure_ap_tcp    = true;
        eff_cfg.tcp_port            = R_CJM410_SVC_DEFAULT_TCP_PORT;
        eff_cfg.auto_reply_ping_mcu = true;
    }
    else
    {
        eff_cfg = *p_cfg;
    }

    r_app_wifi_reset_runtime();
    g_r_app_wifi.cfg = eff_cfg;

    status = r_app_wifi_apply_startup(&g_r_app_wifi.cfg);
    if (CJM410_STATUS_OK != status)
    {
        r_app_wifi_reset_runtime();
        return status;
    }

    return CJM410_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_WIFI and underlying R_CJM410_SVC.
 * @req RCJM410-CR-026
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_Close(void)
{
    cjm410_status_t status;

    if (R_APP_WIFI_STATE_UNINITIALIZED == g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = R_CJM410_SVC_Close();
    r_app_wifi_reset_runtime();

    return status;
}

/*******************************************************************************************************************//**
 * @brief Non-blocking transparent poll: dispatches incoming lines and replies "ACK_MCU\r\n" to exact "PING_MCU".
 * @req RCJM410-CR-027, RCJM410-CR-029, RCJM410-CR-030
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_Process(r_app_wifi_status_t * const p_status)
{
    cjm410_status_t status    = CJM410_STATUS_OK;
    bool            got_line  = false;
    bool            replied   = false;

    if (R_APP_WIFI_STATE_UNINITIALIZED == g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    if (NULL == p_status)
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    memset(p_status, 0, sizeof(*p_status));

    if (R_APP_WIFI_STATE_TRANSPARENT == g_r_app_wifi.state)
    {
        status = R_CJM410_SVC_PollLine(&got_line, &p_status->rx_line);

        if (CJM410_STATUS_OK != status)
        {
            g_r_app_wifi.state = R_APP_WIFI_STATE_FAULT;
        }
        else if (got_line)
        {
            g_r_app_wifi.lines_rx_total = r_app_wifi_sat_add(g_r_app_wifi.lines_rx_total, 1U);

            /* [RCJM410-CR-027] Exact "PING_MCU" heartbeat responder (non-truncated). */
            if (g_r_app_wifi.cfg.auto_reply_ping_mcu &&
                (!p_status->rx_line.truncated) &&
                (8U == p_status->rx_line.length) &&
                (0 == memcmp(p_status->rx_line.text, "PING_MCU", 8U)))
            {
                if (CJM410_STATUS_OK == R_CJM410_SVC_SendTransparentLine("ACK_MCU", R_CJM410_SVC_TX_TIMEOUT_MS))
                {
                    g_r_app_wifi.ping_ack_count = r_app_wifi_sat_add(g_r_app_wifi.ping_ack_count, 1U);
                    replied                     = true;
                }
                else
                {
                    g_r_app_wifi.state = R_APP_WIFI_STATE_FAULT;
                    status             = CJM410_STATUS_IO_ERROR;
                }
            }
        }
    }

    p_status->state          = g_r_app_wifi.state;
    p_status->line_received  = got_line;
    p_status->ping_replied   = replied;
    p_status->lines_rx_total = g_r_app_wifi.lines_rx_total;
    p_status->ping_ack_count = g_r_app_wifi.ping_ack_count;

    return status;
}

/*******************************************************************************************************************//**
 * @brief Recovers from FAULT state by closing and re-running startup provisioning with saved configuration.
 * @req RCJM410-CR-029
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_Recover(void)
{
    cjm410_status_t status;

    if (R_APP_WIFI_STATE_UNINITIALIZED == g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    if (R_CJM410_SVC_IsReady())
    {
        (void) R_CJM410_SVC_Close();
    }

    status = r_app_wifi_apply_startup(&g_r_app_wifi.cfg);
    if (CJM410_STATUS_OK != status)
    {
        g_r_app_wifi.state = R_APP_WIFI_STATE_FAULT;
        return status;
    }

    return CJM410_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Sends a CRLF-terminated ASCII line over the active transparent socket.
 * @req RCJM410-CR-028, RCJM410-CR-030
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_SendLine(char const * const p_line)
{
    if (R_APP_WIFI_STATE_TRANSPARENT != g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    return R_CJM410_SVC_SendTransparentLine(p_line, R_CJM410_SVC_TX_TIMEOUT_MS);
}

/*******************************************************************************************************************//**
 * @brief Sends raw binary bytes over the active transparent socket.
 * @req RCJM410-CR-028, RCJM410-CR-030
 **********************************************************************************************************************/
cjm410_status_t R_APP_Wifi_SendRaw(uint8_t const * const p_data, size_t length)
{
    if (R_APP_WIFI_STATE_TRANSPARENT != g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    return R_CJM410_SVC_SendTransparent(p_data, length, R_CJM410_SVC_TX_TIMEOUT_MS);
}

cjm410_status_t R_APP_Wifi_GetDiag(r_cjm410_svc_diag_t * const p_diag)
{
    if (R_APP_WIFI_STATE_UNINITIALIZED == g_r_app_wifi.state)
    {
        return CJM410_STATUS_NOT_READY;
    }

    return R_CJM410_SVC_GetDiag(p_diag);
}

r_app_wifi_state_t R_APP_Wifi_GetState(void)
{
    return g_r_app_wifi.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_wifi_sat_add(uint32_t value, uint32_t increment)
{
    return (increment > (UINT32_MAX - value)) ? UINT32_MAX : (value + increment);
}

static void r_app_wifi_reset_runtime(void)
{
    memset(&g_r_app_wifi, 0, sizeof(g_r_app_wifi));
    g_r_app_wifi.state = R_APP_WIFI_STATE_UNINITIALIZED;
}

static cjm410_status_t r_app_wifi_apply_startup(r_app_wifi_cfg_t const * const p_cfg)
{
    cjm410_status_t status = R_CJM410_SVC_Init(p_cfg->idle_hook);

    if (CJM410_STATUS_OK != status)
    {
        return status;
    }

    if (p_cfg->configure_ap_tcp)
    {
        status = R_CJM410_SVC_StartSoftApTcpServer(p_cfg->p_ap_ssid,
                                                   p_cfg->p_ap_passphrase,
                                                   p_cfg->tcp_port,
                                                   true);
        if (CJM410_STATUS_OK != status)
        {
            (void) R_CJM410_SVC_Close();
            return status;
        }
    }

    g_r_app_wifi.state = R_CJM410_SVC_IsTransparent() ? R_APP_WIFI_STATE_TRANSPARENT : R_APP_WIFI_STATE_COMMAND;
    return CJM410_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_WIFI)
 **********************************************************************************************************************/
