/*******************************************************************************************************************//**
 * @file r_app_iopin.c
 * @brief Implementation of the R_APP_IOPIN 12-channel digital input application controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_IOPIN_SVC directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RIOPIN-CR-026, RIOPIN-CR-027, RIOPIN-CR-028, RIOPIN-CR-029, RIOPIN-CR-030, RIOPIN-CR-031
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_iopin.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_iopin_rt
{
    r_app_iopin_state_t  state;
    r_app_iopin_cfg_t    cfg;
    r_iopin_svc_output_t last_io;
    uint32_t             active_elapsed_ms[R_IOPIN_ID_MAX];
    uint16_t             held_mask;
    uint32_t             ticks_run;
} r_app_iopin_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_iopin_sat_add(uint32_t value, uint32_t increment);
static void     r_app_iopin_reset_runtime(void);
static void     r_app_iopin_update_hold_timers(uint16_t active_mask, uint32_t elapsed_ms);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_iopin_rt_t g_r_app_iopin = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_IOPIN
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_IOPIN and brings up R_IOPIN_SVC with optional custom masks and hold threshold.
 * @req RIOPIN-CR-027, RIOPIN-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_Init(r_app_iopin_cfg_t const * const p_cfg)
{
    fsp_err_t         err;
    r_app_iopin_cfg_t eff_cfg;
    uint16_t          init_mask = 0U;

    if (R_APP_IOPIN_STATE_UNINITIALIZED != g_r_app_iopin.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.watch_mask        = R_IOPIN_ALL_CHANNELS_MASK;
        eff_cfg.invert_mask       = R_IOPIN_SVC_DEFAULT_INVERT_MASK;
        eff_cfg.hold_threshold_ms = R_APP_IOPIN_DEFAULT_HOLD_MS;
    }
    else
    {
        if ((0U != (p_cfg->watch_mask & (uint16_t) (~R_IOPIN_ALL_CHANNELS_MASK))) ||
            (0U != (p_cfg->invert_mask & (uint16_t) (~R_IOPIN_ALL_CHANNELS_MASK))))
        {
            return FSP_ERR_INVALID_ARGUMENT;
        }

        eff_cfg = *p_cfg;
    }

    err = R_IOPIN_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_IOPIN_SVC_SetInvertMask(eff_cfg.invert_mask);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPIN_SVC_Close();
        return err;
    }

    err = R_IOPIN_SVC_GetStateMask(&init_mask);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPIN_SVC_Close();
        return err;
    }

    r_app_iopin_reset_runtime();
    g_r_app_iopin.cfg                 = eff_cfg;
    g_r_app_iopin.last_io.active_mask = init_mask;
    g_r_app_iopin.state               = R_APP_IOPIN_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_IOPIN and releases R_IOPIN_SVC.
 * @req RIOPIN-CR-027
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_Close(void)
{
    fsp_err_t err;

    if (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_IOPIN_SVC_Close();
    r_app_iopin_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Steps periodic digital input polling, updates sustained-hold masks, and handles fault state.
 * @req RIOPIN-CR-028, RIOPIN-CR-029, RIOPIN-CR-030, RIOPIN-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_Process(uint32_t elapsed_ms, r_app_iopin_status_t * const p_status)
{
    fsp_err_t            err = FSP_SUCCESS;
    r_iopin_svc_output_t svc_out;

    if (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (R_APP_IOPIN_STATE_READY == g_r_app_iopin.state)
    {
        err = R_IOPIN_SVC_Process(elapsed_ms, &svc_out);

        if (FSP_SUCCESS == err)
        {
            g_r_app_iopin.last_io   = svc_out;
            g_r_app_iopin.ticks_run = r_app_iopin_sat_add(g_r_app_iopin.ticks_run, 1U);
            r_app_iopin_update_hold_timers(svc_out.active_mask, elapsed_ms);
        }
        else
        {
            g_r_app_iopin.state = R_APP_IOPIN_STATE_FAULT;
        }
    }

    p_status->state          = g_r_app_iopin.state;
    p_status->io             = g_r_app_iopin.last_io;
    p_status->watched_active = (uint16_t) (g_r_app_iopin.last_io.active_mask & g_r_app_iopin.cfg.watch_mask);
    p_status->held_mask      = g_r_app_iopin.held_mask;
    p_status->ticks_run      = g_r_app_iopin.ticks_run;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Recovers from FAULT state by closing and re-initializing R_IOPIN_SVC with saved configuration.
 * @req RIOPIN-CR-030
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_Recover(void)
{
    fsp_err_t         err;
    r_app_iopin_cfg_t saved_cfg;
    uint16_t          init_mask = 0U;

    if (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    saved_cfg = g_r_app_iopin.cfg;

    if (R_IOPIN_SVC_IsReady())
    {
        (void) R_IOPIN_SVC_Close();
    }

    err = R_IOPIN_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        g_r_app_iopin.state = R_APP_IOPIN_STATE_FAULT;
        return err;
    }

    err = R_IOPIN_SVC_SetInvertMask(saved_cfg.invert_mask);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPIN_SVC_Close();
        g_r_app_iopin.state = R_APP_IOPIN_STATE_FAULT;
        return err;
    }

    err = R_IOPIN_SVC_GetStateMask(&init_mask);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPIN_SVC_Close();
        g_r_app_iopin.state = R_APP_IOPIN_STATE_FAULT;
        return err;
    }

    memset(g_r_app_iopin.active_elapsed_ms, 0, sizeof(g_r_app_iopin.active_elapsed_ms));
    g_r_app_iopin.held_mask           = 0U;
    g_r_app_iopin.last_io             = (r_iopin_svc_output_t) {0U};
    g_r_app_iopin.last_io.active_mask = init_mask;
    g_r_app_iopin.state               = R_APP_IOPIN_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Updates the active watch/interlock channel bitmask [bits 0..11].
 * @req RIOPIN-CR-029, RIOPIN-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_SetWatchMask(uint16_t watch_mask)
{
    if (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U != (watch_mask & (uint16_t) (~R_IOPIN_ALL_CHANNELS_MASK)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_app_iopin.cfg.watch_mask = watch_mask;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Updates the per-channel logical inversion mask and clears stale hold timers.
 * @req RIOPIN-CR-029, RIOPIN-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_SetInvertMask(uint16_t invert_mask)
{
    fsp_err_t err;

    if (R_APP_IOPIN_STATE_READY != g_r_app_iopin.state)
    {
        return (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_IOPIN_SVC_SetInvertMask(invert_mask);
    if (FSP_SUCCESS == err)
    {
        g_r_app_iopin.cfg.invert_mask = invert_mask;
        memset(g_r_app_iopin.active_elapsed_ms, 0, sizeof(g_r_app_iopin.active_elapsed_ms));
        g_r_app_iopin.held_mask = 0U;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Reads current cached logical active state of one channel through R_APP_IOPIN.
 * @req RIOPIN-CR-028, RIOPIN-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_IoPin_IsChannelActive(r_iopin_id_t channel_id, bool * const p_active)
{
    if (R_APP_IOPIN_STATE_UNINITIALIZED == g_r_app_iopin.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((((uint32_t) channel_id) >= (uint32_t) R_IOPIN_ID_MAX) || (NULL == p_active))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_active = (0U != (g_r_app_iopin.last_io.active_mask & R_IOPIN_CHANNEL_MASK(channel_id)));

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns current operational health state of R_APP_IOPIN.
 * @req RIOPIN-CR-027, RIOPIN-CR-030
 **********************************************************************************************************************/
r_app_iopin_state_t R_APP_IoPin_GetState(void)
{
    return g_r_app_iopin.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_iopin_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_iopin_reset_runtime(void)
{
    memset(&g_r_app_iopin, 0, sizeof(g_r_app_iopin));
    g_r_app_iopin.state = R_APP_IOPIN_STATE_UNINITIALIZED;
}

static void r_app_iopin_update_hold_timers(uint16_t active_mask, uint32_t elapsed_ms)
{
    uint32_t index;
    uint16_t held = 0U;

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        uint16_t const bit = R_IOPIN_CHANNEL_MASK(index);

        if (0U != (active_mask & bit))
        {
            g_r_app_iopin.active_elapsed_ms[index] =
                r_app_iopin_sat_add(g_r_app_iopin.active_elapsed_ms[index], elapsed_ms);

            if ((0U != g_r_app_iopin.cfg.hold_threshold_ms) &&
                (g_r_app_iopin.active_elapsed_ms[index] >= g_r_app_iopin.cfg.hold_threshold_ms))
            {
                held = (uint16_t) (held | bit);
            }
        }
        else
        {
            g_r_app_iopin.active_elapsed_ms[index] = 0U;
        }
    }

    g_r_app_iopin.held_mask = held;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_IOPIN)
 **********************************************************************************************************************/
