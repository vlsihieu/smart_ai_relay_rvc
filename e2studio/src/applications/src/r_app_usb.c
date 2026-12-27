/*******************************************************************************************************************//**
 * @file r_app_usb.c
 * @brief Implementation of the R_APP_USB Dual-Port USB CDC application controller.
 *
 * @req RUSB-CR-026, RUSB-CR-027, RUSB-CR-028, RUSB-CR-029, RUSB-CR-030, RUSB-CR-031
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_usb.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_usb_rt
{
    r_app_usb_state_t state;
    r_app_usb_cfg_t   cfg;
    uint32_t          lines_rx[R_USB_CDC_PORT_COUNT];
    uint32_t          lines_tx[R_USB_CDC_PORT_COUNT];
    uint32_t          ticks_run;
} r_app_usb_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_usb_sat_add(uint32_t value, uint32_t increment);
static void     r_app_usb_reset_runtime(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_usb_rt_t g_r_app_usb = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_USB
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_USB and brings up the Dual-Port R_USB_SVC service.
 * @req RUSB-CR-027, RUSB-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_Init(r_app_usb_cfg_t const * const p_cfg)
{
    fsp_err_t       err;
    r_app_usb_cfg_t eff_cfg;

    if (R_APP_USB_STATE_UNINITIALIZED != g_r_app_usb.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.auto_echo_lines = false;
    }
    else
    {
        eff_cfg = *p_cfg;
    }

    err = R_USB_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_app_usb_reset_runtime();
    g_r_app_usb.cfg   = eff_cfg;
    g_r_app_usb.state = R_APP_USB_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_USB and releases R_USB_SVC.
 * @req RUSB-CR-027
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_Close(void)
{
    fsp_err_t err;

    if (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_USB_SVC_Close();
    r_app_usb_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Steps dual-port USB polling, counts received lines, optionally echoes lines, and reports status.
 * @req RUSB-CR-028, RUSB-CR-030, RUSB-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_Process(uint32_t elapsed_ms, r_app_usb_status_t * const p_status)
{
    fsp_err_t err = FSP_SUCCESS;
    uint32_t  index;

    if (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    memset(p_status, 0, sizeof(*p_status));

    if (R_APP_USB_STATE_READY == g_r_app_usb.state)
    {
        err = R_USB_SVC_Process(elapsed_ms, p_status->ports);

        if (FSP_SUCCESS == err)
        {
            g_r_app_usb.ticks_run = r_app_usb_sat_add(g_r_app_usb.ticks_run, 1U);

            for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
            {
                if (p_status->ports[index].line_ready)
                {
                    g_r_app_usb.lines_rx[index] = r_app_usb_sat_add(g_r_app_usb.lines_rx[index], 1U);

                    if (g_r_app_usb.cfg.auto_echo_lines)
                    {
                        if (FSP_SUCCESS == R_USB_SVC_SendLine((r_usb_cdc_port_t) index,
                                                              p_status->ports[index].line))
                        {
                            g_r_app_usb.lines_tx[index] = r_app_usb_sat_add(g_r_app_usb.lines_tx[index], 1U);
                        }
                    }
                }
            }
        }
        else
        {
            g_r_app_usb.state = R_APP_USB_STATE_FAULT;
        }
    }

    p_status->state     = g_r_app_usb.state;
    p_status->ticks_run = g_r_app_usb.ticks_run;
    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        p_status->lines_rx[index] = g_r_app_usb.lines_rx[index];
        p_status->lines_tx[index] = g_r_app_usb.lines_tx[index];
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Recovers from FAULT state by closing and re-opening R_USB_SVC while preserving configuration.
 * @req RUSB-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_Recover(void)
{
    fsp_err_t err;

    if (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_USB_SVC_IsReady())
    {
        (void) R_USB_SVC_Close();
    }

    err = R_USB_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        g_r_app_usb.state = R_APP_USB_STATE_FAULT;
        return err;
    }

    g_r_app_usb.state = R_APP_USB_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Sends a null-terminated line with CRLF on the selected USB CDC port.
 * @req RUSB-CR-029, RUSB-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_SendLine(r_usb_cdc_port_t port, char const * const p_line)
{
    fsp_err_t err;

    if (R_APP_USB_STATE_READY != g_r_app_usb.state)
    {
        return (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_USB_SVC_SendLine(port, p_line);
    if (FSP_SUCCESS == err)
    {
        g_r_app_usb.lines_tx[port] = r_app_usb_sat_add(g_r_app_usb.lines_tx[port], 1U);
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Sends raw binary bytes on the selected USB CDC port.
 * @req RUSB-CR-029, RUSB-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_SendRaw(r_usb_cdc_port_t port,
                            uint8_t const * const p_data,
                            uint32_t length,
                            uint32_t * const p_written)
{
    if (R_APP_USB_STATE_READY != g_r_app_usb.state)
    {
        return (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    return R_USB_SVC_SendRaw(port, p_data, length, p_written);
}

/*******************************************************************************************************************//**
 * @brief Drains raw RX bytes tapped by R_USB_SVC during R_APP_Usb_Process() (binary protocols, e.g. GENIE).
 * @req RUSB-CR-029, D1-PROTO-004
 **********************************************************************************************************************/
fsp_err_t R_APP_Usb_ReadRaw(r_usb_cdc_port_t port,
                            uint8_t * const p_buf,
                            uint32_t max_len,
                            uint32_t * const p_read)
{
    if (R_APP_USB_STATE_READY != g_r_app_usb.state)
    {
        return (R_APP_USB_STATE_UNINITIALIZED == g_r_app_usb.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    return R_USB_SVC_ReadRaw(port, p_buf, max_len, p_read);
}

/*******************************************************************************************************************//**
 * @brief Returns true if the specified USB CDC port is connected and ready.
 * @req RUSB-CR-029
 **********************************************************************************************************************/
bool R_APP_Usb_IsPortConnected(r_usb_cdc_port_t port)
{
    return (R_APP_USB_STATE_READY == g_r_app_usb.state) && R_USB_SVC_IsPortReady(port);
}

/*******************************************************************************************************************//**
 * @brief Returns current health state of R_APP_USB.
 * @req RUSB-CR-027, RUSB-CR-030
 **********************************************************************************************************************/
r_app_usb_state_t R_APP_Usb_GetState(void)
{
    return g_r_app_usb.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_usb_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_usb_reset_runtime(void)
{
    memset(&g_r_app_usb, 0, sizeof(g_r_app_usb));
    g_r_app_usb.state = R_APP_USB_STATE_UNINITIALIZED;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_USB)
 **********************************************************************************************************************/
