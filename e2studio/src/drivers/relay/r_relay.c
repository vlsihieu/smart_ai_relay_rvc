/*******************************************************************************************************************//**
 * @file r_relay.c
 * @brief Implementation of the R_RELAY 8-channel relay driver using Renesas FSP IOPORT.
 *
 * @req RRELAY-CR-004, RRELAY-CR-005, RRELAY-CR-006, RRELAY-CR-007, RRELAY-CR-008, RRELAY-CR-009, RRELAY-CR-010,
 *      RRELAY-CR-011, RRELAY-CR-012, RRELAY-CR-013, RRELAY-CR-014, RRELAY-CR-015, RRELAY-CR-016, RRELAY-CR-017
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "r_relay.h"
#include "hal_data.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_relay_runtime
{
    bool     energized;        /**< Current logical coil state (true = ON, false = OFF). */
    uint32_t dwell_elapsed_ms; /**< Elapsed time (ms) since last committed state transition. */
} r_relay_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static fsp_err_t r_relay_hw_write(r_relay_id_t channel_id, bool energize);
static bool      r_relay_id_is_valid(r_relay_id_t channel_id);
static bool      r_relay_pin_cfg_is_valid(r_relay_pin_cfg_t const * const p_relay_pins, uint32_t relay_count);
static bool      r_relay_can_switch(r_relay_runtime_t const * const p_runtime);
static uint32_t  r_relay_saturating_add(uint32_t value, uint32_t increment);
static void      r_relay_runtime_reset_all(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_relay_cfg_t const * gp_r_relay_cfg = NULL;
static r_relay_runtime_t     g_r_relay_runtime[R_RELAY_CH_MAX];
static bool                  g_r_relay_opened = false;

/*******************************************************************************************************************//**
 * @addtogroup R_RELAY
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Opens the relay driver with p_cfg and applies the initial output mask.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Open(r_relay_cfg_t const * const p_cfg)
{
    fsp_err_t err;
    uint32_t  index;
    uint32_t  rollback;
    bool      energize;

    /* [RRELAY-CR-004] Prevent double initialization. */
    if (g_r_relay_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RRELAY-CR-005] Validate configuration structure, bitmasks, and pin polarities. */
    if ((NULL == p_cfg) ||
        (NULL == p_cfg->p_relay_pins) ||
        ((uint32_t) R_RELAY_CH_MAX != p_cfg->relay_count) ||
        (0U != (p_cfg->initial_state_mask & (~R_RELAY_ALL_MASK))) ||
        (0U != (p_cfg->safe_state_mask & (~R_RELAY_ALL_MASK))) ||
        (!r_relay_pin_cfg_is_valid(p_cfg->p_relay_pins, p_cfg->relay_count)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    r_relay_runtime_reset_all();
    gp_r_relay_cfg = p_cfg;

    /* [RRELAY-CR-006] Drive initial_state_mask atomically with safe_state_mask rollback on failure. */
    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        energize = (0U != (p_cfg->initial_state_mask & R_RELAY_CH_MASK(index)));
        err      = r_relay_hw_write((r_relay_id_t) index, energize);

        if (FSP_SUCCESS != err)
        {
            for (rollback = 0U; rollback < index; rollback++)
            {
                bool const safe_on = (0U != (p_cfg->safe_state_mask & R_RELAY_CH_MASK(rollback)));
                (void) r_relay_hw_write((r_relay_id_t) rollback, safe_on);
            }

            r_relay_runtime_reset_all();
            gp_r_relay_cfg   = NULL;
            g_r_relay_opened = false;
            return err;
        }

        g_r_relay_runtime[index].energized        = energize;
        g_r_relay_runtime[index].dwell_elapsed_ms = p_cfg->min_switch_interval_ms;
    }

    g_r_relay_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Deinitializes relay outputs to their inactive level and clears driver state.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Close(void)
{
    fsp_err_t first_err = FSP_SUCCESS;
    fsp_err_t err;
    uint32_t  index;
    bool      safe_on;

    /* [RRELAY-CR-007] Reject close when not open. */
    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        safe_on = (0U != (gp_r_relay_cfg->safe_state_mask & R_RELAY_CH_MASK(index)));
        err     = r_relay_hw_write((r_relay_id_t) index, safe_on);

        if (FSP_SUCCESS == err)
        {
            /* Keep the logical state consistent with the pins that were actually driven. */
            if (g_r_relay_runtime[index].energized != safe_on)
            {
                g_r_relay_runtime[index].energized        = safe_on;
                g_r_relay_runtime[index].dwell_elapsed_ms = 0U;
            }
        }
        else if (FSP_SUCCESS == first_err)
        {
            first_err = err;
        }
        else
        {
            /* Continue putting remaining channels into their safe state. */
        }
    }

    /* If any safe-state write failed, stay open so the caller can retry R_RELAY_Close(). */
    if (FSP_SUCCESS != first_err)
    {
        return first_err;
    }

    r_relay_runtime_reset_all();
    gp_r_relay_cfg   = NULL;
    g_r_relay_opened = false;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Advances the anti-chatter dwell timers by elapsed_ms.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Process(uint32_t elapsed_ms)
{
    uint32_t index;

    /* [RRELAY-CR-008] Open guard. */
    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RRELAY-CR-009] Reject zero elapsed_ms. */
    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        g_r_relay_runtime[index].dwell_elapsed_ms =
            r_relay_saturating_add(g_r_relay_runtime[index].dwell_elapsed_ms, elapsed_ms);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Writes one relay channel, honouring anti-chatter dwell (FSP_ERR_IN_USE when too soon).
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Write(r_relay_id_t channel_id, bool energize)
{
    fsp_err_t           err;
    r_relay_runtime_t * p_runtime;

    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (!r_relay_id_is_valid(channel_id))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    p_runtime = &g_r_relay_runtime[(uint32_t) channel_id];

    /* [RRELAY-CR-011] Idempotent no-op. */
    if (p_runtime->energized == energize)
    {
        return FSP_SUCCESS;
    }

    /* [RRELAY-CR-012] Anti-chatter dwell protection. */
    if (!r_relay_can_switch(p_runtime))
    {
        return FSP_ERR_IN_USE;
    }

    /* [RRELAY-CR-010] Drive GPIO pin via IOPORT adapter. */
    err = r_relay_hw_write(channel_id, energize);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    p_runtime->energized        = energize;
    p_runtime->dwell_elapsed_ms = 0U;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Toggles one relay channel output (dwell applies).
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Toggle(r_relay_id_t channel_id)
{
    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (!r_relay_id_is_valid(channel_id))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RRELAY-CR-013] Invert state via R_RELAY_Write(). */
    return R_RELAY_Write(channel_id, !g_r_relay_runtime[(uint32_t) channel_id].energized);
}

/*******************************************************************************************************************//**
 * @brief Atomically applies state_mask to update_mask channels with dwell pre-check and rollback.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_WriteMask(uint32_t state_mask, uint32_t update_mask)
{
    fsp_err_t           err;
    uint32_t            index;
    uint32_t            rollback;
    uint32_t            ch_mask;
    uint32_t            written_mask = 0U;
    uint32_t            prev_dwell[R_RELAY_CH_MAX];
    bool                target_on;
    bool                prev_on[R_RELAY_CH_MAX];
    r_relay_runtime_t * p_runtime;

    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RRELAY-CR-014] Validate bitmasks against 8-channel range. */
    if ((0U != (state_mask & (~R_RELAY_ALL_MASK))) ||
        (0U != (update_mask & (~R_RELAY_ALL_MASK))))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (0U == update_mask)
    {
        return FSP_SUCCESS;
    }

    /* [RRELAY-CR-012, RRELAY-CR-014] Pre-check dwell readiness across all changing channels before writing. */
    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        ch_mask = R_RELAY_CH_MASK(index);

        if (0U != (update_mask & ch_mask))
        {
            target_on = (0U != (state_mask & ch_mask));
            p_runtime = &g_r_relay_runtime[index];

            if ((p_runtime->energized != target_on) && (!r_relay_can_switch(p_runtime)))
            {
                return FSP_ERR_IN_USE;
            }
        }
    }

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        ch_mask = R_RELAY_CH_MASK(index);

        if (0U != (update_mask & ch_mask))
        {
            target_on = (0U != (state_mask & ch_mask));
            p_runtime = &g_r_relay_runtime[index];

            if (p_runtime->energized != target_on)
            {
                prev_on[index]    = p_runtime->energized;
                prev_dwell[index] = p_runtime->dwell_elapsed_ms;

                err = r_relay_hw_write((r_relay_id_t) index, target_on);
                if (FSP_SUCCESS != err)
                {
                    /* Roll back channels already switched by this call so the mask update stays atomic. */
                    for (rollback = 0U; rollback < (uint32_t) R_RELAY_CH_MAX; rollback++)
                    {
                        if (0U != (written_mask & R_RELAY_CH_MASK(rollback)))
                        {
                            (void) r_relay_hw_write((r_relay_id_t) rollback, prev_on[rollback]);
                            g_r_relay_runtime[rollback].energized        = prev_on[rollback];
                            g_r_relay_runtime[rollback].dwell_elapsed_ms = prev_dwell[rollback];
                        }
                    }

                    return err;
                }

                written_mask                |= ch_mask;
                p_runtime->energized         = target_on;
                p_runtime->dwell_elapsed_ms  = 0U;
            }
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Energizes all relay channels.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_AllOn(void)
{
    return R_RELAY_WriteMask(R_RELAY_ALL_MASK, R_RELAY_ALL_MASK);
}

/*******************************************************************************************************************//**
 * @brief De-energizes all relay channels, bypassing dwell (fail-safe).
 **********************************************************************************************************************/

fsp_err_t R_RELAY_AllOff(void)
{
    fsp_err_t           first_err = FSP_SUCCESS;
    fsp_err_t           err;
    uint32_t            index;
    r_relay_runtime_t * p_runtime;

    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RRELAY-CR-015] Fail-safe all-off bypasses dwell interval to de-energize immediately. */
    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        p_runtime = &g_r_relay_runtime[index];
        err       = r_relay_hw_write((r_relay_id_t) index, false);

        if (FSP_SUCCESS == err)
        {
            if (p_runtime->energized)
            {
                p_runtime->energized        = false;
                p_runtime->dwell_elapsed_ms = 0U;
            }
        }
        else if (FSP_SUCCESS == first_err)
        {
            first_err = err;
        }
        else
        {
            /* Continue turning off remaining channels. */
        }
    }

    return first_err;
}

/*******************************************************************************************************************//**
 * @brief Reads back the logical state of one relay channel.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_Read(r_relay_id_t channel_id, bool * const p_energized)
{
    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_relay_id_is_valid(channel_id)) || (NULL == p_energized))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RRELAY-CR-016] Non-destructive channel query. */
    *p_energized = g_r_relay_runtime[(uint32_t) channel_id].energized;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Reads back the logical state mask of all relay channels.
 **********************************************************************************************************************/

fsp_err_t R_RELAY_ReadMask(uint32_t * const p_state_mask)
{
    uint32_t index;
    uint32_t mask = 0U;

    if (!g_r_relay_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_state_mask)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RRELAY-CR-017] Pack 8-bit logical state mask. */
    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        if (g_r_relay_runtime[index].energized)
        {
            mask |= R_RELAY_CH_MASK(index);
        }
    }

    *p_state_mask = mask;

    return FSP_SUCCESS;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static fsp_err_t r_relay_hw_write(r_relay_id_t channel_id, bool energize)
{
    bsp_io_level_t active_level;
    bsp_io_level_t target_level;

    if ((!r_relay_id_is_valid(channel_id)) ||
        (NULL == gp_r_relay_cfg) ||
        (NULL == gp_r_relay_cfg->p_relay_pins))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    active_level = gp_r_relay_cfg->p_relay_pins[(uint32_t) channel_id].active_level;

    if (energize)
    {
        target_level = active_level;
    }
    else
    {
        target_level = (BSP_IO_LEVEL_HIGH == active_level) ? BSP_IO_LEVEL_LOW : BSP_IO_LEVEL_HIGH;
    }

    return R_IOPORT_PinWrite(&g_ioport_ctrl,
                             gp_r_relay_cfg->p_relay_pins[(uint32_t) channel_id].pin,
                             target_level);
}

static bool r_relay_id_is_valid(r_relay_id_t channel_id)
{
    return (((uint32_t) channel_id) < (uint32_t) R_RELAY_CH_MAX);
}

static bool r_relay_pin_cfg_is_valid(r_relay_pin_cfg_t const * const p_relay_pins, uint32_t relay_count)
{
    uint32_t       index;
    bsp_io_level_t level;

    if (NULL == p_relay_pins)
    {
        return false;
    }

    for (index = 0U; index < relay_count; index++)
    {
        uint32_t inner;

        level = p_relay_pins[index].active_level;

        if ((BSP_IO_LEVEL_LOW != level) && (BSP_IO_LEVEL_HIGH != level))
        {
            return false;
        }

        for (inner = index + 1U; inner < relay_count; inner++)
        {
            if (p_relay_pins[index].pin == p_relay_pins[inner].pin)
            {
                return false;
            }
        }
    }

    return true;
}

static bool r_relay_can_switch(r_relay_runtime_t const * const p_runtime)
{
    if ((NULL == p_runtime) || (NULL == gp_r_relay_cfg))
    {
        return false;
    }

    if (0U == gp_r_relay_cfg->min_switch_interval_ms)
    {
        return true;
    }

    return (p_runtime->dwell_elapsed_ms >= gp_r_relay_cfg->min_switch_interval_ms);
}

static uint32_t r_relay_saturating_add(uint32_t value, uint32_t increment)
{
    return (increment > (UINT32_MAX - value)) ? UINT32_MAX : (value + increment);
}

static void r_relay_runtime_reset_all(void)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t) R_RELAY_CH_MAX; index++)
    {
        g_r_relay_runtime[index].energized        = false;
        g_r_relay_runtime[index].dwell_elapsed_ms = 0U;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RELAY)
 **********************************************************************************************************************/
