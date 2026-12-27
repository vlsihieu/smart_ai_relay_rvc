/*******************************************************************************************************************//**
 * @file r_relay_service.c
 * @brief Implementation of the non-blocking R_RELAY_SVC 8-channel relay control service for Smart Relay v2.
 *
 * @req RRELAY-CR-018, RRELAY-CR-019, RRELAY-CR-020, RRELAY-CR-021, RRELAY-CR-022,
 *      RRELAY-CR-023, RRELAY-CR-024, RRELAY-CR-025, RRELAY-CR-026, RRELAY-CR-027, RRELAY-CR-028, RRELAY-CR-029
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_relay_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_relay_svc_runtime
{
    bool     pulse_active[R_RELAY_CH_MAX];
    uint32_t pulse_remaining_ms[R_RELAY_CH_MAX];
    uint32_t cycle_count[R_RELAY_CH_MAX];
    uint32_t last_known_mask;
} r_relay_svc_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void     r_relay_svc_runtime_reset(void);
static void     r_relay_svc_cancel_pulse_mask(uint32_t channel_mask);
static uint32_t r_relay_svc_saturating_add(uint32_t value, uint32_t increment);
static void     r_relay_svc_sync_transitions(uint32_t new_mask, uint32_t * const p_changed_mask);
static void     r_relay_svc_fill_status(uint32_t active_mask,
                                        uint32_t changed_mask,
                                        r_relay_svc_status_t * const p_status);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

static const r_relay_pin_cfg_t g_r_relay_svc_pin_cfg[R_RELAY_CH_MAX] =
{
    [R_RELAY_CH_1] = { .pin = R_RELAY_SVC_Y1_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_2] = { .pin = R_RELAY_SVC_Y2_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_3] = { .pin = R_RELAY_SVC_Y3_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_4] = { .pin = R_RELAY_SVC_Y4_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_5] = { .pin = R_RELAY_SVC_Y5_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_6] = { .pin = R_RELAY_SVC_Y6_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_7] = { .pin = R_RELAY_SVC_Y7_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL },
    [R_RELAY_CH_8] = { .pin = R_RELAY_SVC_Y8_PIN, .active_level = R_RELAY_SVC_ACTIVE_LEVEL }
};

static const r_relay_cfg_t g_r_relay_svc_cfg =
{
    .p_relay_pins           = g_r_relay_svc_pin_cfg,
    .relay_count            = (uint32_t) R_RELAY_CH_MAX,
    .initial_state_mask     = R_RELAY_SVC_INITIAL_STATE_MASK,
    .safe_state_mask        = R_RELAY_SVC_SAFE_STATE_MASK,
    .min_switch_interval_ms = R_RELAY_SVC_MIN_SWITCH_INTERVAL_MS
};

static r_relay_svc_runtime_t g_r_relay_svc_rt     = {0};
static bool                  g_r_relay_svc_opened = false;

/*******************************************************************************************************************//**
 * @addtogroup R_RELAY_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Opens the relay service/driver and applies the initial mask.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_Init(void)
{
    fsp_err_t err;

    if (g_r_relay_svc_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    r_relay_svc_runtime_reset();

    err = R_RELAY_Open(&g_r_relay_svc_cfg);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_relay_svc_rt.last_known_mask = (R_RELAY_SVC_INITIAL_STATE_MASK & R_RELAY_ALL_MASK);
    g_r_relay_svc_opened             = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the relay service and the underlying driver.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_Close(void)
{
    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    r_relay_svc_runtime_reset();
    g_r_relay_svc_opened = false;

    return R_RELAY_Close();
}

/*******************************************************************************************************************//**
 * @brief Returns true when the relay service is open.
 **********************************************************************************************************************/

bool R_RELAY_SVC_IsReady(void)
{
    return g_r_relay_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Advances pulses and dwell timers and refreshes relay status.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_Process(uint32_t elapsed_ms, r_relay_svc_status_t * const p_status)
{
    fsp_err_t err;
    uint32_t  index;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_RELAY_Process(elapsed_ms);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        if (g_r_relay_svc_rt.pulse_active[index])
        {
            if (elapsed_ms >= g_r_relay_svc_rt.pulse_remaining_ms[index])
            {
                err = R_RELAY_Write((r_relay_id_t) index, false);

                if (FSP_SUCCESS == err)
                {
                    g_r_relay_svc_rt.pulse_active[index]       = false;
                    g_r_relay_svc_rt.pulse_remaining_ms[index] = 0U;
                }
                else if (FSP_ERR_IN_USE == err)
                {
                    g_r_relay_svc_rt.pulse_remaining_ms[index] = 0U;
                }
                else
                {
                    return err;
                }
            }
            else
            {
                g_r_relay_svc_rt.pulse_remaining_ms[index] -= elapsed_ms;
            }
        }
    }

    err = R_RELAY_ReadMask(&active_mask);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_relay_svc_sync_transitions(active_mask, &changed_mask);

    if (NULL != p_status)
    {
        r_relay_svc_fill_status(active_mask, changed_mask, p_status);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Executes a relay service request (on/off/toggle/pulse/mask).
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_Execute(r_relay_svc_request_t const * const p_request)
{
    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_request)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    switch (p_request->cmd)
    {
        case R_RELAY_SVC_CMD_NONE:       return FSP_SUCCESS;
        case R_RELAY_SVC_CMD_ON:         return R_RELAY_SVC_SetChannel(p_request->channel_id, true);
        case R_RELAY_SVC_CMD_OFF:        return R_RELAY_SVC_SetChannel(p_request->channel_id, false);
        case R_RELAY_SVC_CMD_TOGGLE:     return R_RELAY_SVC_ToggleChannel(p_request->channel_id);
        case R_RELAY_SVC_CMD_PULSE:      return R_RELAY_SVC_PulseChannel(p_request->channel_id, p_request->duration_ms);
        case R_RELAY_SVC_CMD_ALL_ON:     return R_RELAY_SVC_AllOn();
        case R_RELAY_SVC_CMD_ALL_OFF:    return R_RELAY_SVC_AllOff();
        case R_RELAY_SVC_CMD_APPLY_MASK: return R_RELAY_SVC_SetMask(p_request->state_mask, p_request->update_mask);
        default:                         return FSP_ERR_INVALID_ARGUMENT;
    }
}

/*******************************************************************************************************************//**
 * @brief Sets one relay channel on/off and cancels its pending pulse.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_SetChannel(r_relay_id_t channel_id, bool energize)
{
    fsp_err_t err;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (((uint32_t) channel_id) >= (uint32_t) R_RELAY_CH_MAX)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_RELAY_Write(channel_id, energize);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_relay_svc_cancel_pulse_mask(R_RELAY_SVC_CHANNEL_MASK(channel_id));

    if (FSP_SUCCESS == R_RELAY_ReadMask(&active_mask))
    {
        r_relay_svc_sync_transitions(active_mask, &changed_mask);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Toggles one relay channel through the service.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_ToggleChannel(r_relay_id_t channel_id)
{
    fsp_err_t err;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (((uint32_t) channel_id) >= (uint32_t) R_RELAY_CH_MAX)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_RELAY_Toggle(channel_id);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_relay_svc_cancel_pulse_mask(R_RELAY_SVC_CHANNEL_MASK(channel_id));

    if (FSP_SUCCESS == R_RELAY_ReadMask(&active_mask))
    {
        r_relay_svc_sync_transitions(active_mask, &changed_mask);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Starts a timed pulse on one relay channel.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_PulseChannel(r_relay_id_t channel_id, uint32_t duration_ms)
{
    fsp_err_t err;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((((uint32_t) channel_id) >= (uint32_t) R_RELAY_CH_MAX) ||
        (0U == duration_ms) ||
        (duration_ms > R_RELAY_SVC_MAX_PULSE_DURATION_MS))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Keep an already running pulse timer intact instead of restarting it on a duplicate request. */
    if (g_r_relay_svc_rt.pulse_active[(uint32_t) channel_id])
    {
        return FSP_ERR_IN_USE;
    }

    err = R_RELAY_Write(channel_id, true);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_relay_svc_rt.pulse_active[(uint32_t) channel_id]       = true;
    g_r_relay_svc_rt.pulse_remaining_ms[(uint32_t) channel_id] = duration_ms;

    if (FSP_SUCCESS == R_RELAY_ReadMask(&active_mask))
    {
        r_relay_svc_sync_transitions(active_mask, &changed_mask);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Applies a mask through the service (cancels pulses on changed channels).
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_SetMask(uint32_t state_mask, uint32_t update_mask)
{
    fsp_err_t err;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_RELAY_WriteMask(state_mask, update_mask);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_relay_svc_cancel_pulse_mask(update_mask);

    if (FSP_SUCCESS == R_RELAY_ReadMask(&active_mask))
    {
        r_relay_svc_sync_transitions(active_mask, &changed_mask);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Energizes all relay channels through the service.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_AllOn(void)
{
    return R_RELAY_SVC_SetMask(R_RELAY_ALL_MASK, R_RELAY_ALL_MASK);
}

/*******************************************************************************************************************//**
 * @brief De-energizes all relay channels through the service.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_AllOff(void)
{
    fsp_err_t err;
    uint32_t  active_mask;
    uint32_t  changed_mask = 0U;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    r_relay_svc_cancel_pulse_mask(R_RELAY_ALL_MASK);
    err = R_RELAY_AllOff();

    if (FSP_SUCCESS == R_RELAY_ReadMask(&active_mask))
    {
        r_relay_svc_sync_transitions(active_mask, &changed_mask);
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns the logical energized state of one relay channel.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_IsEnergized(r_relay_id_t channel_id, bool * const p_energized)
{
    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_RELAY_Read(channel_id, p_energized);
}

/*******************************************************************************************************************//**
 * @brief Returns the logical active relay mask.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_GetMask(uint32_t * const p_active_mask)
{
    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_RELAY_ReadMask(p_active_mask);
}

/*******************************************************************************************************************//**
 * @brief Copies the relay service status snapshot into p_status.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_GetStatus(r_relay_svc_status_t * const p_status)
{
    fsp_err_t err;
    uint32_t  active_mask;

    if (!g_r_relay_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_status)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_RELAY_ReadMask(&active_mask);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_relay_svc_fill_status(active_mask, 0U, p_status);

    return FSP_SUCCESS;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_relay_svc_runtime_reset(void)
{
    memset(&g_r_relay_svc_rt, 0, sizeof(g_r_relay_svc_rt));
}

static void r_relay_svc_cancel_pulse_mask(uint32_t channel_mask)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        if (0U != (channel_mask & R_RELAY_SVC_CHANNEL_MASK(index)))
        {
            g_r_relay_svc_rt.pulse_active[index]       = false;
            g_r_relay_svc_rt.pulse_remaining_ms[index] = 0U;
        }
    }
}

static uint32_t r_relay_svc_saturating_add(uint32_t value, uint32_t increment)
{
    return (increment > (UINT32_MAX - value)) ? UINT32_MAX : (value + increment);
}

static void r_relay_svc_sync_transitions(uint32_t new_mask, uint32_t * const p_changed_mask)
{
    uint32_t const diff_mask      = (new_mask ^ g_r_relay_svc_rt.last_known_mask) & R_RELAY_ALL_MASK;
    uint32_t const turned_on_mask = (new_mask & (~g_r_relay_svc_rt.last_known_mask)) & R_RELAY_ALL_MASK;
    uint32_t       index;

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        if (0U != (turned_on_mask & R_RELAY_SVC_CHANNEL_MASK(index)))
        {
            g_r_relay_svc_rt.cycle_count[index] = r_relay_svc_saturating_add(g_r_relay_svc_rt.cycle_count[index], 1U);
        }
    }

    g_r_relay_svc_rt.last_known_mask = (new_mask & R_RELAY_ALL_MASK);

    if (NULL != p_changed_mask)
    {
        *p_changed_mask |= diff_mask;
    }
}

static void r_relay_svc_fill_status(uint32_t active_mask,
                                    uint32_t changed_mask,
                                    r_relay_svc_status_t * const p_status)
{
    uint32_t index;
    uint32_t pulsing_mask = 0U;

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        if (g_r_relay_svc_rt.pulse_active[index])
        {
            pulsing_mask |= R_RELAY_SVC_CHANNEL_MASK(index);
        }

        p_status->cycle_count[index] = g_r_relay_svc_rt.cycle_count[index];
    }

    p_status->active_mask  = (active_mask & R_RELAY_ALL_MASK);
    p_status->pulsing_mask = pulsing_mask;
    p_status->changed_mask = (changed_mask & R_RELAY_ALL_MASK);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RELAY_SVC)
 **********************************************************************************************************************/
