/*******************************************************************************************************************//**
 * @file r_iopin.c
 * @brief Implementation of the R_IOPIN 12-channel opto-isolated digital input driver using Renesas FSP IOPORT.
 *
 * @details
 * Implements non-blocking GPIO polling, software debouncing, rising/falling edge latching, 12-bit active state
 * mask reading, and saturating rising-edge pulse counting for channels X1..X12 on Renesas RA6M5 MCUs.
 *
 * @req RIOPIN-CR-004, RIOPIN-CR-005, RIOPIN-CR-006, RIOPIN-CR-007, RIOPIN-CR-008, RIOPIN-CR-009,
 *      RIOPIN-CR-010, RIOPIN-CR-011, RIOPIN-CR-012, RIOPIN-CR-013, RIOPIN-CR-014, RIOPIN-CR-015,
 *      RIOPIN-CR-016, RIOPIN-CR-017, RIOPIN-CR-018
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "hal_data.h"
#include "r_iopin.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Internal runtime state tracked for each digital input channel.
 * @req RIOPIN-CR-006, RIOPIN-CR-011, RIOPIN-CR-012, RIOPIN-CR-018
 */
typedef struct st_r_iopin_runtime
{
    bool     raw_active;          /**< Most recent raw logical state sampled from GPIO. */
    bool     stable_active;       /**< Confirmed debounced logical state (true = active/energized). */
    uint32_t debounce_elapsed_ms; /**< Accumulated ms raw_active has differed from stable_active. */
    uint32_t pending_events;      /**< OR-latched bitmask of r_iopin_event_t edge flags. */
    uint32_t pulse_count;         /**< Saturating count of debounced RISING transitions. */
} r_iopin_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static fsp_err_t r_iopin_read_pin_logical(r_iopin_id_t channel_id, bool * const p_active);
static bool      r_iopin_id_is_valid(r_iopin_id_t channel_id);
static bool      r_iopin_event_is_valid(r_iopin_event_t event);
static bool      r_iopin_pin_cfg_is_valid(r_iopin_pin_cfg_t const * const p_pins, uint32_t channel_count);
static uint32_t  r_iopin_saturating_add(uint32_t value, uint32_t increment);
static void      r_iopin_event_set(r_iopin_runtime_t * const p_runtime, r_iopin_event_t event);
static void      r_iopin_runtime_reset_all(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_iopin_cfg_t const * gp_r_iopin_cfg = NULL;
static r_iopin_runtime_t     g_r_iopin_runtime[R_IOPIN_ID_MAX];
static bool                  g_r_iopin_opened = false;

/*******************************************************************************************************************//**
 * @addtogroup R_IOPIN
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_IOPIN driver and atomically samples initial GPIO states for all 12 channels.
 *
 * @req RIOPIN-CR-004, RIOPIN-CR-005, RIOPIN-CR-006
 *
 * @pre  FSP IOPORT (&g_ioport_ctrl) and X1..X12 input pins (with pull-up for PC847) are configured by BSP startup.
 * @pre  p_cfg and p_cfg->p_pins remain persistent in memory until R_IOPIN_Close() is called.
 * @post On FSP_SUCCESS: g_r_iopin_opened == true, all channels initialized with no pending edges and zero pulse count.
 * @post On failure: atomic rollback leaves driver closed (g_r_iopin_opened == false, gp_r_iopin_cfg == NULL).
 *
 * @param[in] p_cfg Pointer to persistent R_IOPIN configuration structure.
 *
 * @retval FSP_SUCCESS              Driver initialized successfully.
 * @retval FSP_ERR_ALREADY_OPEN     Driver is already initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT Configuration pointer, pin array, count, debounce time, or active level is invalid.
 * @return Any FSP error code propagated from R_IOPORT_PinRead().
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_Open(r_iopin_cfg_t const * const p_cfg)
{
    fsp_err_t err;
    uint32_t  index;
    bool      initial_active[R_IOPIN_ID_MAX];

    /* [RIOPIN-CR-004] Prevent double initialization. */
    if (g_r_iopin_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RIOPIN-CR-005] Validate configuration structure and all 12 pin polarity entries. */
    if ((NULL == p_cfg) ||
        (NULL == p_cfg->p_pins) ||
        ((uint32_t) R_IOPIN_ID_MAX != p_cfg->channel_count) ||
        (0U == p_cfg->debounce_time_ms) ||
        (!r_iopin_pin_cfg_is_valid(p_cfg->p_pins, p_cfg->channel_count)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    gp_r_iopin_cfg = p_cfg;

    /* [RIOPIN-CR-006] Sample all 12 channels into local buffer first for atomic commit/rollback. */
    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        err = r_iopin_read_pin_logical((r_iopin_id_t) index, &initial_active[index]);

        if (FSP_SUCCESS != err)
        {
            r_iopin_runtime_reset_all();
            gp_r_iopin_cfg   = NULL;
            g_r_iopin_opened = false;
            return err;
        }
    }

    /* [RIOPIN-CR-006] Commit clean initial runtime state for all 12 channels. */
    r_iopin_runtime_reset_all();

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        g_r_iopin_runtime[index].raw_active    = initial_active[index];
        g_r_iopin_runtime[index].stable_active = initial_active[index];
    }

    g_r_iopin_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief De-initializes the R_IOPIN driver and clears all internal runtime states.
 *
 * @req RIOPIN-CR-007
 *
 * @retval FSP_SUCCESS      Driver closed cleanly.
 * @retval FSP_ERR_NOT_OPEN Driver is not initialized.
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_Close(void)
{
    /* [RIOPIN-CR-007] Reject close when not open. */
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    r_iopin_runtime_reset_all();
    gp_r_iopin_cfg   = NULL;
    g_r_iopin_opened = false;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Polls all 12 digital inputs non-blockingly and advances debounce, edge detection, and pulse counters.
 *
 * @req RIOPIN-CR-008, RIOPIN-CR-009, RIOPIN-CR-010, RIOPIN-CR-011, RIOPIN-CR-012, RIOPIN-CR-013, RIOPIN-CR-018
 *
 * @param[in] elapsed_ms Milliseconds elapsed since previous R_IOPIN_Process() invocation (must be > 0U).
 *
 * @note Pulse counting is software-polled: a rising edge that returns low between two Process() calls (or is
 *       shorter than the debounce interval) cannot be observed. Use the super-loop period as the minimum
 *       guaranteed detectable pulse width.
 *
 * @retval FSP_SUCCESS              All 12 channels polled and updated.
 * @retval FSP_ERR_NOT_OPEN         Driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT elapsed_ms is 0U.
 * @return First FSP error from R_IOPORT_PinRead(); remaining channels are still polled.
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_Process(uint32_t elapsed_ms)
{
    fsp_err_t           err;
    fsp_err_t           first_err = FSP_SUCCESS;
    uint32_t            index;
    bool                active;
    r_iopin_runtime_t * p_rt;

    /* [RIOPIN-CR-008] Verify driver is open. */
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RIOPIN-CR-009] Reject zero elapsed period. */
    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        p_rt = &g_r_iopin_runtime[index];

        /* [RIOPIN-CR-010] Sample physical GPIO pin via FSP IOPORT and apply active polarity. */
        err = r_iopin_read_pin_logical((r_iopin_id_t) index, &active);

        if (FSP_SUCCESS != err)
        {
            /* Keep polling the remaining input channels; report the first read error after the loop. */
            if (FSP_SUCCESS == first_err)
            {
                first_err = err;
            }
            continue;
        }

        /* [RIOPIN-CR-011] Software debounce filter with saturating timer arithmetic. */
        if (active != p_rt->raw_active)
        {
            p_rt->raw_active          = active;
            p_rt->debounce_elapsed_ms = 0U;
        }
        else if (active != p_rt->stable_active)
        {
            /* [RIOPIN-CR-013] Overflow-safe debounce accumulation. */
            p_rt->debounce_elapsed_ms = r_iopin_saturating_add(p_rt->debounce_elapsed_ms, elapsed_ms);

            if (p_rt->debounce_elapsed_ms >= gp_r_iopin_cfg->debounce_time_ms)
            {
                p_rt->stable_active       = active;
                p_rt->debounce_elapsed_ms = 0U;

                if (active)
                {
                    /* [RIOPIN-CR-012, RIOPIN-CR-018] Latch RISING edge and increment saturating pulse counter. */
                    r_iopin_event_set(p_rt, R_IOPIN_EVENT_RISING);
                    p_rt->pulse_count = r_iopin_saturating_add(p_rt->pulse_count, 1U);
                }
                else
                {
                    /* [RIOPIN-CR-012] Latch FALLING edge on active -> inactive transition. */
                    r_iopin_event_set(p_rt, R_IOPIN_EVENT_FALLING);
                }
            }
        }
        else
        {
            p_rt->debounce_elapsed_ms = 0U;
        }
    }

    return first_err;
}

/*******************************************************************************************************************//**
 * @brief Reads the current debounced logical active state of one digital input channel.
 * @req RIOPIN-CR-008, RIOPIN-CR-014
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_Read(r_iopin_id_t channel_id, bool * const p_active)
{
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_iopin_id_is_valid(channel_id)) || (NULL == p_active))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_active = g_r_iopin_runtime[(uint32_t) channel_id].stable_active;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Performs a direct instantaneous GPIO read for one channel bypassing the debounce filter.
 * @req RIOPIN-CR-008, RIOPIN-CR-010, RIOPIN-CR-014
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_ReadRaw(r_iopin_id_t channel_id, bool * const p_active)
{
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_iopin_id_is_valid(channel_id)) || (NULL == p_active))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    return r_iopin_read_pin_logical(channel_id, p_active);
}

/*******************************************************************************************************************//**
 * @brief Returns the 12-bit debounced active-state bitmask across all channels (bit 0 = X1 .. bit 11 = X12).
 * @req RIOPIN-CR-008, RIOPIN-CR-014
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_ReadMask(uint16_t * const p_active_mask)
{
    uint32_t index;
    uint16_t mask = 0U;

    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_active_mask)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        if (g_r_iopin_runtime[index].stable_active)
        {
            mask = (uint16_t) (mask | R_IOPIN_CHANNEL_MASK(index));
        }
    }

    *p_active_mask = mask;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Tests and consumes one single pending edge event flag for the specified channel.
 * @req RIOPIN-CR-008, RIOPIN-CR-015
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_EventGet(r_iopin_id_t channel_id, r_iopin_event_t event, bool * const p_detected)
{
    uint32_t   event_mask;
    uint32_t * p_pending;

    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_iopin_id_is_valid(channel_id)) ||
        (NULL == p_detected) ||
        (!r_iopin_event_is_valid(event)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    event_mask  = (uint32_t) event;
    p_pending   = &g_r_iopin_runtime[(uint32_t) channel_id].pending_events;
    *p_detected = (0U != (*p_pending & event_mask));

    if (*p_detected)
    {
        *p_pending &= ~event_mask;
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Retrieves and clears all pending edge events for one digital input channel.
 * @req RIOPIN-CR-008, RIOPIN-CR-016
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_EventsGet(r_iopin_id_t channel_id, uint32_t * const p_events)
{
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_iopin_id_is_valid(channel_id)) || (NULL == p_events))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_events = g_r_iopin_runtime[(uint32_t) channel_id].pending_events;
    g_r_iopin_runtime[(uint32_t) channel_id].pending_events = (uint32_t) R_IOPIN_EVENT_NONE;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Clears all pending edge events for one channel without returning them.
 * @req RIOPIN-CR-008, RIOPIN-CR-017
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_EventsClear(r_iopin_id_t channel_id)
{
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (!r_iopin_id_is_valid(channel_id))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_iopin_runtime[(uint32_t) channel_id].pending_events = (uint32_t) R_IOPIN_EVENT_NONE;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Reads (and optionally resets) the debounced rising-edge pulse counter for one channel.
 * @req RIOPIN-CR-008, RIOPIN-CR-018
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_PulseCountGet(r_iopin_id_t channel_id, uint32_t * const p_count, bool reset_after_read)
{
    if (!g_r_iopin_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((!r_iopin_id_is_valid(channel_id)) || (NULL == p_count))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_count = g_r_iopin_runtime[(uint32_t) channel_id].pulse_count;

    if (reset_after_read)
    {
        g_r_iopin_runtime[(uint32_t) channel_id].pulse_count = 0U;
    }

    return FSP_SUCCESS;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Reads one GPIO pin via R_IOPORT_PinRead() and compares with active_level.
 * @req RIOPIN-CR-006, RIOPIN-CR-010
 **********************************************************************************************************************/
static fsp_err_t r_iopin_read_pin_logical(r_iopin_id_t channel_id, bool * const p_active)
{
    fsp_err_t      err;
    bsp_io_level_t level;

    if ((!r_iopin_id_is_valid(channel_id)) ||
        (NULL == p_active) ||
        (NULL == gp_r_iopin_cfg) ||
        (NULL == gp_r_iopin_cfg->p_pins))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_IOPORT_PinRead(&g_ioport_ctrl,
                           gp_r_iopin_cfg->p_pins[(uint32_t) channel_id].pin,
                           &level);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    *p_active = (level == gp_r_iopin_cfg->p_pins[(uint32_t) channel_id].active_level);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Validates channel_id lies within [0, R_IOPIN_ID_MAX - 1].
 * @req RIOPIN-CR-014, RIOPIN-CR-015, RIOPIN-CR-016, RIOPIN-CR-017, RIOPIN-CR-018
 **********************************************************************************************************************/
static bool r_iopin_id_is_valid(r_iopin_id_t channel_id)
{
    return (((uint32_t) channel_id) < (uint32_t) R_IOPIN_ID_MAX);
}

/*******************************************************************************************************************//**
 * @brief Validates that event is strictly one defined non-zero bit in R_IOPIN_EVENT_VALID_MASK.
 * @req RIOPIN-CR-002, RIOPIN-CR-015
 **********************************************************************************************************************/
static bool r_iopin_event_is_valid(r_iopin_event_t event)
{
    uint32_t const mask = (uint32_t) event;

    return ((0U != mask) &&
            (0U == (mask & (~R_IOPIN_EVENT_VALID_MASK))) &&
            (0U == (mask & (mask - 1U))));
}

/*******************************************************************************************************************//**
 * @brief Validates every pin entry specifies BSP_IO_LEVEL_LOW or BSP_IO_LEVEL_HIGH.
 * @req RIOPIN-CR-005
 **********************************************************************************************************************/
static bool r_iopin_pin_cfg_is_valid(r_iopin_pin_cfg_t const * const p_pins, uint32_t channel_count)
{
    uint32_t       index;
    bsp_io_level_t level;

    if (NULL == p_pins)
    {
        return false;
    }

    for (index = 0U; index < channel_count; index++)
    {
        level = p_pins[index].active_level;

        if ((BSP_IO_LEVEL_LOW != level) && (BSP_IO_LEVEL_HIGH != level))
        {
            return false;
        }
    }

    return true;
}

/*******************************************************************************************************************//**
 * @brief Performs overflow-safe 32-bit unsigned saturating addition.
 * @req RIOPIN-CR-013, RIOPIN-CR-018
 **********************************************************************************************************************/
static uint32_t r_iopin_saturating_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

/*******************************************************************************************************************//**
 * @brief Latches one event flag into p_runtime->pending_events.
 * @req RIOPIN-CR-012
 **********************************************************************************************************************/
static void r_iopin_event_set(r_iopin_runtime_t * const p_runtime, r_iopin_event_t event)
{
    if (NULL != p_runtime)
    {
        p_runtime->pending_events |= (uint32_t) event;
    }
}

/*******************************************************************************************************************//**
 * @brief Resets all 12 channel runtime records to clean defaults.
 * @req RIOPIN-CR-006, RIOPIN-CR-007
 **********************************************************************************************************************/
static void r_iopin_runtime_reset_all(void)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        g_r_iopin_runtime[index].raw_active          = false;
        g_r_iopin_runtime[index].stable_active       = false;
        g_r_iopin_runtime[index].debounce_elapsed_ms = 0U;
        g_r_iopin_runtime[index].pending_events      = (uint32_t) R_IOPIN_EVENT_NONE;
        g_r_iopin_runtime[index].pulse_count         = 0U;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_IOPIN)
 **********************************************************************************************************************/
