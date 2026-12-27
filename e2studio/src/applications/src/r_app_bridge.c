/*******************************************************************************************************************//**
 * @file r_app_bridge.c
 * @brief Implementation of the R_APP_BRIDGE USB-to-RS485 converter application controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use the *_SVC/driver layers directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RBRIDGE-CR-020, RBRIDGE-CR-021, RBRIDGE-CR-022, RBRIDGE-CR-023, RBRIDGE-CR-024, RBRIDGE-CR-025
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_bridge.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_bridge_rt
{
    r_app_bridge_state_t state;
    r_bridge_svc_cfg_t   saved_cfg;
    bool                 has_custom_cfg;
} r_app_bridge_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void r_app_bridge_reset_runtime(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_bridge_rt_t g_r_app_bridge = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_BRIDGE
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the USB-to-RS485 bridge app controller (defaults when p_cfg is NULL).
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_Init(r_bridge_svc_cfg_t const * const p_cfg)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED != g_r_app_bridge.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    err = R_BRIDGE_SVC_Init(p_cfg);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_app_bridge_reset_runtime();
    if (NULL != p_cfg)
    {
        g_r_app_bridge.saved_cfg      = *p_cfg;
        g_r_app_bridge.has_custom_cfg = true;
    }

    g_r_app_bridge.state = R_BRIDGE_SVC_IsEnabled() ? R_APP_BRIDGE_STATE_READY : R_APP_BRIDGE_STATE_PAUSED;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the bridge service and marks the controller closed.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_Close(void)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_BRIDGE_SVC_Close();
    r_app_bridge_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Pumps bytes between USB CDC and RS485 for one period and refreshes status.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_Process(uint32_t elapsed_ms, r_bridge_svc_status_t * const p_status)
{
    fsp_err_t err = FSP_SUCCESS;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (R_APP_BRIDGE_STATE_FAULT != g_r_app_bridge.state)
    {
        err = R_BRIDGE_SVC_Process(elapsed_ms);
        if (FSP_SUCCESS != err)
        {
            g_r_app_bridge.state = R_APP_BRIDGE_STATE_FAULT;
        }
    }

    if (NULL != p_status)
    {
        (void) R_BRIDGE_SVC_GetStatus(p_status);
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Reinitializes the bridge service after a transport fault.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_Recover(void)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_BRIDGE_SVC_IsReady())
    {
        (void) R_BRIDGE_SVC_Close();
    }

    err = R_BRIDGE_SVC_Init(g_r_app_bridge.has_custom_cfg ? &g_r_app_bridge.saved_cfg : NULL);
    if (FSP_SUCCESS != err)
    {
        g_r_app_bridge.state = R_APP_BRIDGE_STATE_FAULT;
        return err;
    }

    g_r_app_bridge.state = R_BRIDGE_SVC_IsEnabled() ? R_APP_BRIDGE_STATE_READY : R_APP_BRIDGE_STATE_PAUSED;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Enables or disables byte forwarding.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_SetEnabled(bool enabled)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_BRIDGE_STATE_FAULT == g_r_app_bridge.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_BRIDGE_SVC_SetEnabled(enabled);
    if (FSP_SUCCESS == err)
    {
        g_r_app_bridge.state = enabled ? R_APP_BRIDGE_STATE_READY : R_APP_BRIDGE_STATE_PAUSED;
        if (g_r_app_bridge.has_custom_cfg)
        {
            g_r_app_bridge.saved_cfg.enabled_on_init = enabled;
        }
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Selects the USB CDC port used by the bridge.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_SetPort(r_usb_cdc_port_t port)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_BRIDGE_STATE_FAULT == g_r_app_bridge.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_BRIDGE_SVC_SetPort(port);
    if ((FSP_SUCCESS == err) && g_r_app_bridge.has_custom_cfg)
    {
        g_r_app_bridge.saved_cfg.usb_port = port;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Sets the bridge forwarding direction.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_SetDirection(r_bridge_svc_dir_t direction)
{
    fsp_err_t err;

    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_BRIDGE_STATE_FAULT == g_r_app_bridge.state)
    {
        return FSP_ERR_ABORTED;
    }

    err = R_BRIDGE_SVC_SetDirection(direction);
    if ((FSP_SUCCESS == err) && g_r_app_bridge.has_custom_cfg)
    {
        g_r_app_bridge.saved_cfg.direction = direction;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Drains pending bytes in both bridge directions.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_Flush(void)
{
    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (R_APP_BRIDGE_STATE_FAULT == g_r_app_bridge.state)
    {
        return FSP_ERR_ABORTED;
    }

    return R_BRIDGE_SVC_Flush();
}

/*******************************************************************************************************************//**
 * @brief Copies the bridge status snapshot into p_status.
 **********************************************************************************************************************/

fsp_err_t R_APP_Bridge_GetStatus(r_bridge_svc_status_t * const p_status)
{
    if (R_APP_BRIDGE_STATE_UNINITIALIZED == g_r_app_bridge.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_BRIDGE_SVC_GetStatus(p_status);
}

/*******************************************************************************************************************//**
 * @brief Returns the cached bridge controller state.
 **********************************************************************************************************************/

r_app_bridge_state_t R_APP_Bridge_GetState(void)
{
    return g_r_app_bridge.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_app_bridge_reset_runtime(void)
{
    memset(&g_r_app_bridge, 0, sizeof(g_r_app_bridge));
    g_r_app_bridge.state = R_APP_BRIDGE_STATE_UNINITIALIZED;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_BRIDGE)
 **********************************************************************************************************************/
