/*******************************************************************************************************************//**
 * @file r_app_relay.c
 * @brief Implementation of the R_APP_RELAY Relay application controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_RELAY_SVC directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RRELAY-CR-030, RRELAY-CR-031, RRELAY-CR-032, RRELAY-CR-033, RRELAY-CR-034
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_relay.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_APP_RELAY_STEP_ALL_ON        (R_RELAY_COUNT)
#define R_APP_RELAY_STEP_ALL_OFF       (R_RELAY_COUNT + 1U)
#define R_APP_RELAY_STEP_COUNT         (R_RELAY_COUNT + 2U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_relay_rt
{
    r_app_relay_state_t  state;
    r_app_relay_cfg_t    cfg;
    r_relay_svc_status_t last_relay;
    uint32_t             step_elapsed_ms;
    uint32_t             step_index;
    uint32_t             ticks_run;
} r_app_relay_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t  r_app_relay_sat_add(uint32_t value, uint32_t increment);
static void      r_app_relay_reset_runtime(void);
static bool      r_app_relay_cfg_is_valid(r_app_relay_cfg_t const * const p_cfg);
static bool      r_app_relay_is_hw_fault(fsp_err_t err);
static fsp_err_t r_app_relay_run_test_step(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_relay_rt_t g_r_app_relay = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_RELAY
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the relay app controller from p_cfg (defaults when NULL).
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_Init(r_app_relay_cfg_t const * const p_cfg)
{
    fsp_err_t         err;
    r_app_relay_cfg_t eff_cfg;

    if (R_APP_RELAY_STATE_UNINITIALIZED != g_r_app_relay.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.initial_mask     = R_APP_RELAY_DEFAULT_INITIAL_MASK;
        eff_cfg.auto_test_enable = R_APP_RELAY_DEFAULT_AUTO_TEST;
        eff_cfg.step_period_ms   = R_APP_RELAY_DEFAULT_STEP_PERIOD_MS;
    }
    else
    {
        if (!r_app_relay_cfg_is_valid(p_cfg))
        {
            return FSP_ERR_INVALID_ARGUMENT;
        }

        eff_cfg = *p_cfg;
    }

    err = R_RELAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    if (eff_cfg.initial_mask != R_RELAY_SVC_INITIAL_STATE_MASK)
    {
        err = R_RELAY_SVC_SetMask(eff_cfg.initial_mask, R_RELAY_ALL_MASK);
        if (FSP_SUCCESS != err)
        {
            (void) R_RELAY_SVC_Close();
            return err;
        }
    }

    r_app_relay_reset_runtime();
    g_r_app_relay.cfg   = eff_cfg;
    g_r_app_relay.state = R_APP_RELAY_STATE_READY;
    (void) R_RELAY_SVC_GetStatus(&g_r_app_relay.last_relay);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the relay service through the app controller.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_Close(void)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_RELAY_SVC_Close();
    r_app_relay_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Advances relay pulses/timers for one period and refreshes status.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_Process(uint32_t elapsed_ms, r_app_relay_status_t * const p_status)
{
    fsp_err_t            err = FSP_SUCCESS;
    r_relay_svc_status_t svc_status;

    if (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (R_APP_RELAY_STATE_READY == g_r_app_relay.state)
    {
        err = R_RELAY_SVC_Process(elapsed_ms, &svc_status);

        if (FSP_SUCCESS == err)
        {
            g_r_app_relay.last_relay = svc_status;
            g_r_app_relay.ticks_run  = r_app_relay_sat_add(g_r_app_relay.ticks_run, 1U);

            if (g_r_app_relay.cfg.auto_test_enable)
            {
                g_r_app_relay.step_elapsed_ms = r_app_relay_sat_add(g_r_app_relay.step_elapsed_ms, elapsed_ms);

                if (g_r_app_relay.step_elapsed_ms >= g_r_app_relay.cfg.step_period_ms)
                {
                    g_r_app_relay.step_elapsed_ms -= g_r_app_relay.cfg.step_period_ms;
                    err = r_app_relay_run_test_step();

                    if (FSP_SUCCESS == err)
                    {
                        (void) R_RELAY_SVC_GetStatus(&g_r_app_relay.last_relay);
                    }
                    else if (r_app_relay_is_hw_fault(err))
                    {
                        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
                    }
                    else
                    {
                        err = FSP_SUCCESS;
                    }
                }
            }
        }
        else
        {
            g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
        }
    }

    p_status->state      = g_r_app_relay.state;
    p_status->relay      = g_r_app_relay.last_relay;
    p_status->step_index = g_r_app_relay.step_index;
    p_status->ticks_run  = g_r_app_relay.ticks_run;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Reinitializes the relay app controller after a fault.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_Recover(void)
{
    fsp_err_t         err;
    r_app_relay_cfg_t saved_cfg;

    if (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    saved_cfg = g_r_app_relay.cfg;

    if (R_RELAY_SVC_IsReady())
    {
        (void) R_RELAY_SVC_Close();
    }

    err = R_RELAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
        return err;
    }

    if (saved_cfg.initial_mask != R_RELAY_SVC_INITIAL_STATE_MASK)
    {
        err = R_RELAY_SVC_SetMask(saved_cfg.initial_mask, R_RELAY_ALL_MASK);
        if (FSP_SUCCESS != err)
        {
            (void) R_RELAY_SVC_Close();
            g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
            return err;
        }
    }

    memset(&g_r_app_relay.last_relay, 0, sizeof(g_r_app_relay.last_relay));
    g_r_app_relay.step_elapsed_ms = 0U;
    g_r_app_relay.step_index      = 0U;
    g_r_app_relay.state           = R_APP_RELAY_STATE_READY;
    (void) R_RELAY_SVC_GetStatus(&g_r_app_relay.last_relay);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Energizes or de-energizes one relay channel.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_SetChannel(r_relay_id_t channel_id, bool energize)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_SetChannel(channel_id, energize);
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Toggles one relay channel output.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_ToggleChannel(r_relay_id_t channel_id)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_ToggleChannel(channel_id);
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Pulses one relay channel for duration_ms.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_PulseChannel(r_relay_id_t channel_id, uint32_t duration_ms)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_PulseChannel(channel_id, duration_ms);
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Applies state_mask to the channels selected by update_mask.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_SetMask(uint32_t state_mask, uint32_t update_mask)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_SetMask(state_mask, update_mask);
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Energizes all relay channels.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_AllOn(void)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_AllOn();
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief De-energizes all relay channels.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_AllOff(void)
{
    fsp_err_t err;

    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_RELAY_SVC_AllOff();
    if (r_app_relay_is_hw_fault(err))
    {
        g_r_app_relay.state = R_APP_RELAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Enables or disables the relay auto-test sequencer.
 **********************************************************************************************************************/

fsp_err_t R_APP_Relay_SetAutoTest(bool enable)
{
    if (R_APP_RELAY_STATE_READY != g_r_app_relay.state)
    {
        return (R_APP_RELAY_STATE_UNINITIALIZED == g_r_app_relay.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    if (enable && (0U == g_r_app_relay.cfg.step_period_ms))
    {
        g_r_app_relay.cfg.step_period_ms = R_APP_RELAY_DEFAULT_STEP_PERIOD_MS;
    }

    g_r_app_relay.cfg.auto_test_enable = enable;
    g_r_app_relay.step_elapsed_ms      = 0U;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns the cached relay controller state.
 **********************************************************************************************************************/

r_app_relay_state_t R_APP_Relay_GetState(void)
{
    return g_r_app_relay.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_relay_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_relay_reset_runtime(void)
{
    memset(&g_r_app_relay, 0, sizeof(g_r_app_relay));
    g_r_app_relay.state = R_APP_RELAY_STATE_UNINITIALIZED;
}

static bool r_app_relay_cfg_is_valid(r_app_relay_cfg_t const * const p_cfg)
{
    if (NULL == p_cfg)
    {
        return false;
    }

    if (0U != (p_cfg->initial_mask & (~R_RELAY_ALL_MASK)))
    {
        return false;
    }

    if (p_cfg->auto_test_enable && (0U == p_cfg->step_period_ms))
    {
        return false;
    }

    return true;
}

static bool r_app_relay_is_hw_fault(fsp_err_t err)
{
    return ((FSP_SUCCESS != err) &&
            (FSP_ERR_INVALID_ARGUMENT != err) &&
            (FSP_ERR_IN_USE != err));
}

static fsp_err_t r_app_relay_run_test_step(void)
{
    fsp_err_t err;
    uint32_t  step = g_r_app_relay.step_index;

    if (step < R_RELAY_COUNT)
    {
        err = R_RELAY_SVC_SetMask(R_RELAY_SVC_CHANNEL_MASK(step), R_RELAY_ALL_MASK);
    }
    else if (R_APP_RELAY_STEP_ALL_ON == step)
    {
        err = R_RELAY_SVC_AllOn();
    }
    else
    {
        err = R_RELAY_SVC_AllOff();
    }

    if (FSP_SUCCESS == err)
    {
        g_r_app_relay.step_index = (step + 1U) % R_APP_RELAY_STEP_COUNT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_RELAY)
 **********************************************************************************************************************/
