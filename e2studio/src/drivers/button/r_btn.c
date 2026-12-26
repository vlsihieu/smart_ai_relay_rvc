/*******************************************************************************************************************//**
 * @file r_btn.c
 * @brief Implementation of the R_BTN push-button driver using the Renesas FSP IOPORT interface.
 *
 * @details
 * Implements non-blocking GPIO polling, software debouncing, press/release edge detection, short-click detection,
 * one-shot long-press detection, and periodic key-repeat generation for R_BTN_COUNT buttons on Renesas RA MCUs.
 *
 * @req RBTN-CR-004, RBTN-CR-005, RBTN-CR-006, RBTN-CR-007, RBTN-CR-008, RBTN-CR-009, RBTN-CR-010,
 *      RBTN-CR-011, RBTN-CR-012, RBTN-CR-013, RBTN-CR-014, RBTN-CR-015, RBTN-CR-016, RBTN-CR-017,
 *      RBTN-CR-018, RBTN-CR-019, RBTN-CR-020
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "r_btn.h"
#include "hal_data.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Internal runtime state tracked for each individual push button.
 * @req RBTN-CR-006, RBTN-CR-011, RBTN-CR-012, RBTN-CR-014, RBTN-CR-015
 */
typedef struct st_r_btn_runtime
{
    bool     raw_pressed;         /**< Most recent raw logical state sampled from GPIO. */
    bool     stable_pressed;      /**< Current debounced logical state (true = pressed, false = released). */
    bool     long_press_reported; /**< Guard flag ensuring one R_BTN_EVENT_LONG_PRESSED per press cycle. */
    bool     repeat_started;      /**< Indicates whether the initial repeat event has been emitted. */
    uint32_t debounce_elapsed_ms; /**< Accumulated time (ms) raw_pressed has differed from stable_pressed. */
    uint32_t pressed_elapsed_ms;  /**< Accumulated continuous pressed duration (ms). */
    uint32_t repeat_elapsed_ms;   /**< Accumulated time (ms) since the previous repeat event. */
    uint32_t pending_events;      /**< Latched bitmask of unconsumed r_btn_event_t flags. */
} r_btn_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static fsp_err_t r_btn_read_pressed(r_btn_id_t button_id, bool * const p_pressed);
static bool      r_btn_id_is_valid(r_btn_id_t button_id);
static bool      r_btn_event_is_valid(r_btn_event_t event);
static bool      r_btn_pin_cfg_is_valid(r_btn_pin_cfg_t const * const p_button_pins, uint32_t button_count);
static uint32_t  r_btn_saturating_add(uint32_t value, uint32_t increment);
static void      r_btn_event_set(r_btn_runtime_t * const p_runtime, r_btn_event_t event);
static void      r_btn_runtime_reset_all(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_btn_cfg_t const * gp_r_btn_cfg = NULL;
static r_btn_runtime_t     g_r_btn_runtime[R_BTN_ID_MAX];
static bool                g_r_btn_opened = false;

/*******************************************************************************************************************//**
 * @addtogroup R_BTN
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_BTN driver and captures initial GPIO button states atomically.
 *
 * @req RBTN-CR-004, RBTN-CR-005, RBTN-CR-006
 *
 * @pre  The FSP IOPORT instance (&g_ioport_ctrl) and button pins must already be initialized by BSP startup.
 * @pre  p_cfg and p_cfg->p_button_pins must remain valid in memory until R_BTN_Close() is called.
 * @post On FSP_SUCCESS: g_r_btn_opened == true, gp_r_btn_cfg == p_cfg, and all buttons start with no pending events.
 * @post On failure: driver remains closed (g_r_btn_opened == false, gp_r_btn_cfg == NULL) with clean runtime state.
 *
 * @param[in] p_cfg Pointer to the persistent R_BTN configuration structure.
 *
 * @retval FSP_SUCCESS              Button driver initialized successfully.
 * @retval FSP_ERR_ALREADY_OPEN     Button driver is already initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT Configuration pointer, pin array, count, debounce time, or active level is invalid.
 * @return Any other FSP error code propagated from R_IOPORT_PinRead().
 **********************************************************************************************************************/
fsp_err_t R_BTN_Open(r_btn_cfg_t const * const p_cfg)
{
    fsp_err_t err;
    uint32_t  index;
    bool      initial_pressed[R_BTN_ID_MAX];

    /* [RBTN-CR-004] Prevent double initialization. */
    if (g_r_btn_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RBTN-CR-005] Validate configuration structure and pin table parameters. */
    if ((NULL == p_cfg) ||
        (NULL == p_cfg->p_button_pins) ||
        ((uint32_t) R_BTN_ID_MAX != p_cfg->button_count) ||
        (0U == p_cfg->debounce_time_ms) ||
        (!r_btn_pin_cfg_is_valid(p_cfg->p_button_pins, p_cfg->button_count)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    gp_r_btn_cfg = p_cfg;

    /* [RBTN-CR-006] Read all initial pin states first to ensure atomic initialization. */
    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        err = r_btn_read_pressed((r_btn_id_t) index, &initial_pressed[index]);

        if (FSP_SUCCESS != err)
        {
            /* [RBTN-CR-006] Roll back configuration and runtime state on hardware read failure. */
            r_btn_runtime_reset_all();
            gp_r_btn_cfg   = NULL;
            g_r_btn_opened = false;
            return err;
        }
    }

    /* [RBTN-CR-006] Commit initial runtime state for all buttons. */
    r_btn_runtime_reset_all();

    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        g_r_btn_runtime[index].raw_pressed    = initial_pressed[index];
        g_r_btn_runtime[index].stable_pressed = initial_pressed[index];
    }

    g_r_btn_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief De-initializes the R_BTN driver and clears all internal runtime states.
 *
 * @req RBTN-CR-007
 *
 * @pre  R_BTN_Open() has succeeded (g_r_btn_opened == true).
 * @post g_r_btn_opened == false, gp_r_btn_cfg == NULL, and all runtime structures are zero-initialized.
 *
 * @retval FSP_SUCCESS      Button driver closed successfully.
 * @retval FSP_ERR_NOT_OPEN Button driver is not initialized.
 **********************************************************************************************************************/
fsp_err_t R_BTN_Close(void)
{
    /* [RBTN-CR-007] Reject close request when driver is not open. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-007] Reset all per-button runtime records and release configuration reference. */
    r_btn_runtime_reset_all();
    gp_r_btn_cfg   = NULL;
    g_r_btn_opened = false;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Polls all configured push-button GPIOs and advances debounce, hold, and repeat state machines.
 *
 * @req RBTN-CR-008, RBTN-CR-009, RBTN-CR-010, RBTN-CR-011, RBTN-CR-012,
 *      RBTN-CR-013, RBTN-CR-014, RBTN-CR-015, RBTN-CR-016
 *
 * @pre  Driver is initialized (g_r_btn_opened == true) and elapsed_ms > 0U.
 * @post Debounced states, internal timers, and pending_events bitmasks are updated for all processed buttons.
 *
 * @param[in] elapsed_ms Elapsed time since the previous R_BTN_Process() call, in milliseconds (must be > 0).
 *
 * @retval FSP_SUCCESS              All button state machines updated successfully.
 * @retval FSP_ERR_NOT_OPEN         Button driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT elapsed_ms is zero.
 * @return Any other FSP error code propagated from R_IOPORT_PinRead().
 **********************************************************************************************************************/
fsp_err_t R_BTN_Process(uint32_t elapsed_ms)
{
    fsp_err_t         err;
    fsp_err_t         first_err = FSP_SUCCESS;
    uint32_t          index;
    bool              pressed;
    r_btn_runtime_t * p_runtime;

    /* [RBTN-CR-008] Verify driver is open before polling. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-009] Reject zero elapsed time to prevent stalled timers. */
    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        p_runtime = &g_r_btn_runtime[index];

        /* [RBTN-CR-010] Sample physical GPIO pin and translate to logical pressed state. */
        err = r_btn_read_pressed((r_btn_id_t) index, &pressed);

        if (FSP_SUCCESS != err)
        {
            /* Keep polling the remaining buttons; report the first read error after the loop. */
            if (FSP_SUCCESS == first_err)
            {
                first_err = err;
            }
            continue;
        }

        /* [RBTN-CR-011] Software debounce filter: restart timer on raw edge; accumulate while differing from stable. */
        if (pressed != p_runtime->raw_pressed)
        {
            p_runtime->raw_pressed         = pressed;
            p_runtime->debounce_elapsed_ms = 0U;
        }
        else if (pressed != p_runtime->stable_pressed)
        {
            /* [RBTN-CR-016] Accumulate debounce time with saturation protection. */
            p_runtime->debounce_elapsed_ms = r_btn_saturating_add(p_runtime->debounce_elapsed_ms, elapsed_ms);

            /* [RBTN-CR-011] Commit transition once raw state holds steady for debounce_time_ms. */
            if (p_runtime->debounce_elapsed_ms >= gp_r_btn_cfg->debounce_time_ms)
            {
                p_runtime->stable_pressed      = pressed;
                p_runtime->debounce_elapsed_ms = 0U;

                if (pressed)
                {
                    /* [RBTN-CR-012] Transition to PRESSED: reset hold/repeat tracking and emit PRESSED event. */
                    p_runtime->pressed_elapsed_ms  = 0U;
                    p_runtime->repeat_elapsed_ms   = 0U;
                    p_runtime->long_press_reported = false;
                    p_runtime->repeat_started      = false;
                    r_btn_event_set(p_runtime, R_BTN_EVENT_PRESSED);
                }
                else
                {
                    /* [RBTN-CR-012] Transition to RELEASED: emit RELEASED event. */
                    r_btn_event_set(p_runtime, R_BTN_EVENT_RELEASED);

                    /* [RBTN-CR-013] Emit CLICKED only if released before long-press event occurred. */
                    if (!p_runtime->long_press_reported)
                    {
                        r_btn_event_set(p_runtime, R_BTN_EVENT_CLICKED);
                    }

                    /* [RBTN-CR-012] Clear hold/repeat tracking on release. */
                    p_runtime->pressed_elapsed_ms  = 0U;
                    p_runtime->repeat_elapsed_ms   = 0U;
                    p_runtime->long_press_reported = false;
                    p_runtime->repeat_started      = false;
                }
            }
        }
        else
        {
            /* [RBTN-CR-011] Raw matches stable state; keep debounce timer reset. */
            p_runtime->debounce_elapsed_ms = 0U;
        }

        /* Evaluate continuous-hold timers only while the raw and debounced states both remain pressed.
         * Freezing them during release debounce prevents spurious LONG_PRESSED/REPEAT after the key is released. */
        if (p_runtime->stable_pressed && pressed)
        {
            /* [RBTN-CR-014, RBTN-CR-016] Accumulate continuous pressed time with saturation protection. */
            p_runtime->pressed_elapsed_ms = r_btn_saturating_add(p_runtime->pressed_elapsed_ms, elapsed_ms);

            /* [RBTN-CR-014] Emit one-shot LONG_PRESSED when enabled (non-zero) and threshold reached. */
            if ((!p_runtime->long_press_reported) &&
                (0U != gp_r_btn_cfg->long_press_time_ms) &&
                (p_runtime->pressed_elapsed_ms >= gp_r_btn_cfg->long_press_time_ms))
            {
                p_runtime->long_press_reported = true;
                r_btn_event_set(p_runtime, R_BTN_EVENT_LONG_PRESSED);
            }

            /* [RBTN-CR-015] Emit initial REPEAT at repeat_start_time_ms, then periodically every repeat_period_ms. */
            if ((0U != gp_r_btn_cfg->repeat_start_time_ms) &&
                (0U != gp_r_btn_cfg->repeat_period_ms) &&
                (p_runtime->pressed_elapsed_ms >= gp_r_btn_cfg->repeat_start_time_ms))
            {
                if (!p_runtime->repeat_started)
                {
                    p_runtime->repeat_started = true;
                    /* Carry the elapsed overshoot past the start threshold so the next repeat is aligned to it. */
                    p_runtime->repeat_elapsed_ms =
                        p_runtime->pressed_elapsed_ms - gp_r_btn_cfg->repeat_start_time_ms;
                    r_btn_event_set(p_runtime, R_BTN_EVENT_REPEAT);
                }
                else
                {
                    /* [RBTN-CR-015, RBTN-CR-016] Accumulate repeat period with saturation and modulo remainder. */
                    p_runtime->repeat_elapsed_ms = r_btn_saturating_add(p_runtime->repeat_elapsed_ms, elapsed_ms);

                    if (p_runtime->repeat_elapsed_ms >= gp_r_btn_cfg->repeat_period_ms)
                    {
                        p_runtime->repeat_elapsed_ms %= gp_r_btn_cfg->repeat_period_ms;
                        r_btn_event_set(p_runtime, R_BTN_EVENT_REPEAT);
                    }
                }
            }
        }
    }

    return first_err;
}

/*******************************************************************************************************************//**
 * @brief Returns the current debounced logical state of the specified push button.
 *
 * @req RBTN-CR-008, RBTN-CR-017
 *
 * @pre  Driver is initialized (g_r_btn_opened == true), button_id < R_BTN_ID_MAX, and p_pressed != NULL.
 * @post *p_pressed holds true if the button is currently in debounced pressed state, else false.
 *
 * @param[in]  button_id Logical button identifier.
 * @param[out] p_pressed Pointer receiving the debounced state (true = pressed, false = released).
 *
 * @retval FSP_SUCCESS              Debounced button state returned successfully.
 * @retval FSP_ERR_NOT_OPEN         Button driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id is out of range or p_pressed is NULL.
 **********************************************************************************************************************/
fsp_err_t R_BTN_IsPressed(r_btn_id_t button_id, bool * const p_pressed)
{
    /* [RBTN-CR-008] Verify driver is open. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-017] Validate button ID and output pointer. */
    if ((!r_btn_id_is_valid(button_id)) || (NULL == p_pressed))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-017] Return debounced state without modifying pending events. */
    *p_pressed = g_r_btn_runtime[(uint32_t) button_id].stable_pressed;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Queries and consumes a single pending event flag for the specified button.
 *
 * @req RBTN-CR-008, RBTN-CR-018
 *
 * @pre  Driver is initialized, button_id < R_BTN_ID_MAX, p_detected != NULL, and event is one valid event bit.
 * @post *p_detected is set to true if the event was pending (and that single bit is cleared), else false.
 *
 * @param[in]  button_id  Logical button identifier.
 * @param[in]  event      Single event flag from r_btn_event_t (must not be R_BTN_EVENT_NONE or combined mask).
 * @param[out] p_detected Pointer receiving true if the event was pending, false otherwise.
 *
 * @retval FSP_SUCCESS              Event status returned (and cleared if pending).
 * @retval FSP_ERR_NOT_OPEN         Button driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id, event, or p_detected is invalid.
 **********************************************************************************************************************/
fsp_err_t R_BTN_EventGet(r_btn_id_t button_id, r_btn_event_t event, bool * const p_detected)
{
    uint32_t   event_mask;
    uint32_t * p_pending_events;

    /* [RBTN-CR-008] Verify driver is open. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-018] Validate button ID, output pointer, and single defined event bit. */
    if ((!r_btn_id_is_valid(button_id)) ||
        (NULL == p_detected) ||
        (!r_btn_event_is_valid(event)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-018] Test and atomically clear only the requested event bit. */
    event_mask       = (uint32_t) event;
    p_pending_events = &g_r_btn_runtime[(uint32_t) button_id].pending_events;
    *p_detected      = (0U != (*p_pending_events & event_mask));

    if (*p_detected)
    {
        *p_pending_events &= ~event_mask;
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Retrieves and clears all pending events for the specified button.
 *
 * @req RBTN-CR-008, RBTN-CR-019
 *
 * @pre  Driver is initialized, button_id < R_BTN_ID_MAX, and p_events != NULL.
 * @post *p_events holds the prior pending_events bitmask and pending_events is reset to R_BTN_EVENT_NONE.
 *
 * @param[in]  button_id Logical button identifier.
 * @param[out] p_events  Pointer receiving the bitmask of r_btn_event_t flags.
 *
 * @retval FSP_SUCCESS              Pending event bitmask returned and cleared.
 * @retval FSP_ERR_NOT_OPEN         Button driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id is out of range or p_events is NULL.
 **********************************************************************************************************************/
fsp_err_t R_BTN_EventsGet(r_btn_id_t button_id, uint32_t * const p_events)
{
    /* [RBTN-CR-008] Verify driver is open. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-019] Validate button ID and output pointer. */
    if ((!r_btn_id_is_valid(button_id)) || (NULL == p_events))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-019] Copy and clear all pending event flags for this button. */
    *p_events = g_r_btn_runtime[(uint32_t) button_id].pending_events;
    g_r_btn_runtime[(uint32_t) button_id].pending_events = (uint32_t) R_BTN_EVENT_NONE;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Clears all pending events for the specified button without returning them.
 *
 * @req RBTN-CR-008, RBTN-CR-020
 *
 * @pre  Driver is initialized and button_id < R_BTN_ID_MAX.
 * @post pending_events for button_id is set to R_BTN_EVENT_NONE.
 *
 * @param[in] button_id Logical button identifier.
 *
 * @retval FSP_SUCCESS              Pending events cleared successfully.
 * @retval FSP_ERR_NOT_OPEN         Button driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id is out of range.
 **********************************************************************************************************************/
fsp_err_t R_BTN_EventsClear(r_btn_id_t button_id)
{
    /* [RBTN-CR-008] Verify driver is open. */
    if (!g_r_btn_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RBTN-CR-020] Validate button ID. */
    if (!r_btn_id_is_valid(button_id))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-020] Reset pending event bitmask. */
    g_r_btn_runtime[(uint32_t) button_id].pending_events = (uint32_t) R_BTN_EVENT_NONE;

    return FSP_SUCCESS;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Reads one GPIO pin via FSP IOPORT and maps its electrical level to a logical pressed state.
 *
 * @req RBTN-CR-006, RBTN-CR-010
 *
 * @param[in]  button_id Logical button identifier.
 * @param[out] p_pressed Pointer receiving the logical pressed state (true = pressed, false = released).
 *
 * @retval FSP_SUCCESS              GPIO pin read and polarity conversion succeeded.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id, p_pressed, or gp_r_btn_cfg is invalid.
 * @return Any other FSP error code returned by R_IOPORT_PinRead().
 **********************************************************************************************************************/
static fsp_err_t r_btn_read_pressed(r_btn_id_t button_id, bool * const p_pressed)
{
    fsp_err_t      err;
    bsp_io_level_t pin_level;

    /* [RBTN-CR-010] Defensive validation of button ID, output pointer, and configuration pointer. */
    if ((!r_btn_id_is_valid(button_id)) ||
        (NULL == p_pressed) ||
        (NULL == gp_r_btn_cfg) ||
        (NULL == gp_r_btn_cfg->p_button_pins))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-010] Read electrical pin level using FSP IOPORT driver. */
    err = R_IOPORT_PinRead(&g_ioport_ctrl,
                           gp_r_btn_cfg->p_button_pins[(uint32_t) button_id].pin,
                           &pin_level);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* [RBTN-CR-010] Convert electrical level to logical pressed state using configured active polarity. */
    *p_pressed = (pin_level == gp_r_btn_cfg->p_button_pins[(uint32_t) button_id].active_level);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Checks whether a logical button identifier is within valid bounds [0, R_BTN_ID_MAX - 1].
 *
 * @req RBTN-CR-017, RBTN-CR-018, RBTN-CR-019, RBTN-CR-020
 *
 * @param[in] button_id Logical button identifier to validate.
 *
 * @retval true  button_id is valid.
 * @retval false button_id is out of range (including negative enum values).
 **********************************************************************************************************************/
static bool r_btn_id_is_valid(r_btn_id_t button_id)
{
    return (((uint32_t) button_id) < (uint32_t) R_BTN_ID_MAX);
}

/*******************************************************************************************************************//**
 * @brief Checks whether an event argument represents exactly one defined non-zero r_btn_event_t flag.
 *
 * @req RBTN-CR-002, RBTN-CR-018
 *
 * @param[in] event Event value to validate.
 *
 * @retval true  event is exactly one defined bit within R_BTN_EVENT_VALID_MASK.
 * @retval false event is R_BTN_EVENT_NONE, contains undefined bits, or has multiple bits set.
 **********************************************************************************************************************/
static bool r_btn_event_is_valid(r_btn_event_t event)
{
    uint32_t const event_mask = (uint32_t) event;

    /* [RBTN-CR-018] Must be non-zero, subset of R_BTN_EVENT_VALID_MASK, and strictly a single bit (power of two). */
    return ((0U != event_mask) &&
            (0U == (event_mask & (~R_BTN_EVENT_VALID_MASK))) &&
            (0U == (event_mask & (event_mask - 1U))));
}

/*******************************************************************************************************************//**
 * @brief Validates that every pin entry in the configuration array uses a valid electrical active level.
 *
 * @req RBTN-CR-005
 *
 * @param[in] p_button_pins Pointer to the pin configuration array.
 * @param[in] button_count  Number of entries to inspect.
 *
 * @retval true  All entries have active_level equal to BSP_IO_LEVEL_LOW or BSP_IO_LEVEL_HIGH.
 * @retval false Pointer is NULL or any entry has an invalid active_level.
 **********************************************************************************************************************/
static bool r_btn_pin_cfg_is_valid(r_btn_pin_cfg_t const * const p_button_pins, uint32_t button_count)
{
    uint32_t       index;
    bsp_io_level_t level;

    if (NULL == p_button_pins)
    {
        return false;
    }

    for (index = 0U; index < button_count; index++)
    {
        level = p_button_pins[index].active_level;

        if ((BSP_IO_LEVEL_LOW != level) && (BSP_IO_LEVEL_HIGH != level))
        {
            return false;
        }
    }

    return true;
}

/*******************************************************************************************************************//**
 * @brief Performs unsigned 32-bit saturating addition to prevent millisecond timer overflow.
 *
 * @req RBTN-CR-016
 *
 * @param[in] value     Current accumulated millisecond counter value.
 * @param[in] increment Elapsed milliseconds to add.
 *
 * @return Saturated sum, clamped at UINT32_MAX upon overflow.
 **********************************************************************************************************************/
static uint32_t r_btn_saturating_add(uint32_t value, uint32_t increment)
{
    /* [RBTN-CR-016] Clamp to UINT32_MAX if addition would wrap around. */
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

/*******************************************************************************************************************//**
 * @brief Sets one event flag bit in the target button's pending_events bitmask.
 *
 * @req RBTN-CR-012, RBTN-CR-013, RBTN-CR-014, RBTN-CR-015
 *
 * @param[in,out] p_runtime Pointer to the button's internal runtime state record.
 * @param[in]     event     Event flag to latch.
 **********************************************************************************************************************/
static void r_btn_event_set(r_btn_runtime_t * const p_runtime, r_btn_event_t event)
{
    if (NULL != p_runtime)
    {
        p_runtime->pending_events |= (uint32_t) event;
    }
}

/*******************************************************************************************************************//**
 * @brief Resets all internal per-button runtime records to their clean default state.
 *
 * @req RBTN-CR-006, RBTN-CR-007
 **********************************************************************************************************************/
static void r_btn_runtime_reset_all(void)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        g_r_btn_runtime[index].raw_pressed         = false;
        g_r_btn_runtime[index].stable_pressed      = false;
        g_r_btn_runtime[index].long_press_reported = false;
        g_r_btn_runtime[index].repeat_started      = false;
        g_r_btn_runtime[index].debounce_elapsed_ms = 0U;
        g_r_btn_runtime[index].pressed_elapsed_ms  = 0U;
        g_r_btn_runtime[index].repeat_elapsed_ms   = 0U;
        g_r_btn_runtime[index].pending_events      = (uint32_t) R_BTN_EVENT_NONE;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_BTN)
 **********************************************************************************************************************/
