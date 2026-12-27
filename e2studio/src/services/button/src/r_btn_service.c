/*******************************************************************************************************************//**
 * @file r_btn_service.c
 * @brief Implementation of the non-blocking R_BTN_SVC seven-button input service for the Smart Relay platform.
 *
 * @details
 * Configures the R_BTN driver for the seven active-low Smart Relay buttons, polls and drains low-level events
 * without blocking, aggregates per-event button bitmasks, and translates button events into UI actions:
 * - Direction buttons (UP, DOWN, LEFT, RIGHT): generate UI actions on R_BTN_EVENT_PRESSED and R_BTN_EVENT_REPEAT.
 * - Command buttons (OK, BACK, FRONT): generate UI actions immediately on R_BTN_EVENT_PRESSED.
 *
 * @req RBTN-CR-021, RBTN-CR-022, RBTN-CR-023, RBTN-CR-024, RBTN-CR-025,
 *      RBTN-CR-026, RBTN-CR-027, RBTN-CR-028, RBTN-CR-029, RBTN-CR-030
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "r_btn_service.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void     r_btn_svc_events_store(r_btn_id_t button_id, uint32_t events, r_btn_svc_output_t * const p_output);
static uint32_t r_btn_svc_action_get(r_btn_id_t button_id, uint32_t events);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

/** [RBTN-CR-023] Persistent board pin mapping table for all seven active-low Smart Relay buttons. */
static const r_btn_pin_cfg_t g_r_btn_svc_pin_cfg[R_BTN_ID_MAX] =
{
    [R_BTN_ID_UP]    = { .pin = R_BTN_SVC_UP_PIN,    .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_DOWN]  = { .pin = R_BTN_SVC_DOWN_PIN,  .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_LEFT]  = { .pin = R_BTN_SVC_LEFT_PIN,  .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_RIGHT] = { .pin = R_BTN_SVC_RIGHT_PIN, .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_OK]    = { .pin = R_BTN_SVC_OK_PIN,    .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_BACK]  = { .pin = R_BTN_SVC_BACK_PIN,  .active_level = R_BTN_SVC_ACTIVE_LEVEL },
    [R_BTN_ID_FRONT] = { .pin = R_BTN_SVC_FRONT_PIN, .active_level = R_BTN_SVC_ACTIVE_LEVEL }
};

/** [RBTN-CR-023] Persistent static R_BTN driver configuration owned by the service layer. */
static const r_btn_cfg_t g_r_btn_svc_cfg =
{
    .p_button_pins        = g_r_btn_svc_pin_cfg,
    .button_count         = (uint32_t) R_BTN_ID_MAX,
    .debounce_time_ms     = R_BTN_SVC_DEBOUNCE_TIME_MS,
    .long_press_time_ms   = R_BTN_SVC_LONG_PRESS_TIME_MS,
    .repeat_start_time_ms = R_BTN_SVC_REPEAT_START_TIME_MS,
    .repeat_period_ms     = R_BTN_SVC_REPEAT_PERIOD_MS
};

/*******************************************************************************************************************//**
 * @addtogroup R_BTN_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_BTN_SVC service and opens the underlying R_BTN driver with static board configuration.
 *
 * @req RBTN-CR-023
 *
 * @pre  R_IOPORT_Open() has already been executed during BSP startup (R_BSP_WarmStart()).
 * @post Underlying R_BTN driver is open with g_r_btn_svc_cfg on FSP_SUCCESS.
 *
 * @retval FSP_SUCCESS          Button service initialized successfully.
 * @retval FSP_ERR_ALREADY_OPEN Underlying R_BTN driver is already open.
 * @return Any other FSP error code propagated from R_BTN_Open().
 **********************************************************************************************************************/
fsp_err_t R_BTN_SVC_Init(void)
{
    /* [RBTN-CR-023] Open underlying driver with persistent static pin/timing configuration. */
    return R_BTN_Open(&g_r_btn_svc_cfg);
}

/*******************************************************************************************************************//**
 * @brief Polls all seven buttons non-blockingly and populates low-level event masks and semantic UI actions.
 *
 * @req RBTN-CR-025, RBTN-CR-026, RBTN-CR-027, RBTN-CR-028
 *
 * @pre  R_BTN_SVC_Init() has succeeded, elapsed_ms > 0U, and p_output != NULL.
 * @post On FSP_SUCCESS: *p_output contains all events and UI actions generated during this cycle, and all driver
 *       pending event latches are cleared.
 *
 * @param[in]  elapsed_ms Time elapsed since the previous R_BTN_SVC_Process() call, in milliseconds (must be > 0).
 * @param[out] p_output   Pointer to output structure receiving event bitmasks and semantic UI actions.
 *
 * @retval FSP_SUCCESS              Button processing completed successfully.
 * @retval FSP_ERR_INVALID_ARGUMENT p_output is NULL or elapsed_ms is zero.
 * @retval FSP_ERR_NOT_OPEN         Underlying R_BTN driver has not been initialized.
 * @return Any other FSP error code propagated from R_BTN_Process() or R_BTN_EventsGet().
 **********************************************************************************************************************/
fsp_err_t R_BTN_SVC_Process(uint32_t elapsed_ms, r_btn_svc_output_t * const p_output)
{
    fsp_err_t err;
    uint32_t  index;
    uint32_t  events;

    /* [RBTN-CR-025] Validate output pointer and non-zero elapsed period. */
    if ((NULL == p_output) || (0U == elapsed_ms))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBTN-CR-025] Zero-initialize output bitmasks prior to processing. */
    *p_output = (r_btn_svc_output_t) {0U};

    /* [RBTN-CR-025] Advance underlying R_BTN state machines for all seven buttons. */
    err = R_BTN_Process(elapsed_ms);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* [RBTN-CR-026, RBTN-CR-027, RBTN-CR-028] Drain driver events and build service output masks and UI actions. */
    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        err = R_BTN_EventsGet((r_btn_id_t) index, &events);

        if (FSP_SUCCESS != err)
        {
            return err;
        }

        r_btn_svc_events_store((r_btn_id_t) index, events, p_output);
        p_output->actions |= r_btn_svc_action_get((r_btn_id_t) index, events);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Queries the current debounced logical pressed state of one button through the service boundary.
 *
 * @req RBTN-CR-029
 *
 * @pre  R_BTN_SVC_Init() previously succeeded, button_id < R_BTN_ID_MAX, and p_pressed != NULL.
 * @post On FSP_SUCCESS: *p_pressed reflects the current debounced button state without modifying pending events.
 *
 * @param[in]  button_id Logical button identifier.
 * @param[out] p_pressed Pointer receiving the debounced state (true = pressed, false = released).
 *
 * @retval FSP_SUCCESS              Debounced button state returned successfully.
 * @retval FSP_ERR_NOT_OPEN         Underlying R_BTN driver is not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT button_id is out of range or p_pressed is NULL.
 **********************************************************************************************************************/
fsp_err_t R_BTN_SVC_IsPressed(r_btn_id_t button_id, bool * const p_pressed)
{
    /* [RBTN-CR-029] Delegate debounced state query to R_BTN driver to preserve strict layered access. */
    return R_BTN_IsPressed(button_id, p_pressed);
}

/*******************************************************************************************************************//**
 * @brief De-initializes the R_BTN_SVC service by closing the underlying R_BTN driver.
 *
 * @req RBTN-CR-024
 *
 * @pre  R_BTN_SVC_Init() previously succeeded.
 * @post Underlying R_BTN driver is closed and internal states are cleared.
 *
 * @retval FSP_SUCCESS      Button service closed successfully.
 * @retval FSP_ERR_NOT_OPEN Underlying R_BTN driver is not initialized.
 **********************************************************************************************************************/
fsp_err_t R_BTN_SVC_Close(void)
{
    /* [RBTN-CR-024] Delegate de-initialization to the R_BTN driver. */
    return R_BTN_Close();
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Projects low-level R_BTN event flags of one button into the corresponding per-event service output bitmasks.
 *
 * @req RBTN-CR-026, RBTN-CR-030
 *
 * @param[in]     button_id Logical button identifier in [0, R_BTN_ID_MAX - 1].
 * @param[in]     events    Bitmask of r_btn_event_t flags returned by R_BTN_EventsGet().
 * @param[in,out] p_output  Pointer to service output structure updated with R_BTN_SVC_BUTTON_MASK(button_id).
 **********************************************************************************************************************/
static void r_btn_svc_events_store(r_btn_id_t button_id, uint32_t events, r_btn_svc_output_t * const p_output)
{
    uint32_t button_mask;

    /* [RBTN-CR-030] Defensive validation of output pointer and button ID bounds. */
    if ((NULL == p_output) || (((uint32_t) button_id) >= (uint32_t) R_BTN_ID_MAX))
    {
        return;
    }

    button_mask = R_BTN_SVC_BUTTON_MASK(button_id);

    /* [RBTN-CR-026] Set button bit in each matching event category bitmask. */
    if (0U != (events & (uint32_t) R_BTN_EVENT_PRESSED))
    {
        p_output->pressed |= button_mask;
    }

    if (0U != (events & (uint32_t) R_BTN_EVENT_RELEASED))
    {
        p_output->released |= button_mask;
    }

    if (0U != (events & (uint32_t) R_BTN_EVENT_CLICKED))
    {
        p_output->clicked |= button_mask;
    }

    if (0U != (events & (uint32_t) R_BTN_EVENT_LONG_PRESSED))
    {
        p_output->long_pressed |= button_mask;
    }

    if (0U != (events & (uint32_t) R_BTN_EVENT_REPEAT))
    {
        p_output->repeated |= button_mask;
    }
}

/*******************************************************************************************************************//**
 * @brief Translates low-level R_BTN events for one button into a semantic Smart Relay UI action bitmask.
 *
 * @req RBTN-CR-027, RBTN-CR-028, RBTN-CR-030
 *
 * @param[in] button_id Logical button identifier.
 * @param[in] events    Bitmask of r_btn_event_t flags for this button.
 *
 * @return Bitmask containing one r_btn_svc_action_t value, or R_BTN_SVC_ACTION_NONE if no action applies.
 **********************************************************************************************************************/
static uint32_t r_btn_svc_action_get(r_btn_id_t button_id, uint32_t events)
{
    uint32_t       action           = (uint32_t) R_BTN_SVC_ACTION_NONE;
    uint32_t const direction_events = (uint32_t) R_BTN_EVENT_PRESSED | (uint32_t) R_BTN_EVENT_REPEAT;

    /* [RBTN-CR-027] Navigation buttons trigger UI actions on press and key-repeat. */
    if (0U != (events & direction_events))
    {
        switch (button_id)
        {
            case R_BTN_ID_UP:
                action = (uint32_t) R_BTN_SVC_ACTION_UP;
                break;

            case R_BTN_ID_DOWN:
                action = (uint32_t) R_BTN_SVC_ACTION_DOWN;
                break;

            case R_BTN_ID_LEFT:
                action = (uint32_t) R_BTN_SVC_ACTION_LEFT;
                break;

            case R_BTN_ID_RIGHT:
                action = (uint32_t) R_BTN_SVC_ACTION_RIGHT;
                break;

            default:
                break;
        }
    }

    /* [RBTN-CR-028] Command buttons trigger UI actions immediately on debounced press only. */
    if (0U != (events & (uint32_t) R_BTN_EVENT_PRESSED))
    {
        switch (button_id)
        {
            case R_BTN_ID_OK:
                action = (uint32_t) R_BTN_SVC_ACTION_SELECT;
                break;

            case R_BTN_ID_BACK:
                action = (uint32_t) R_BTN_SVC_ACTION_BACK;
                break;

            case R_BTN_ID_FRONT:
                action = (uint32_t) R_BTN_SVC_ACTION_FRONT;
                break;

            default:
                break;
        }
    }

    return action;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_BTN_SVC)
 **********************************************************************************************************************/
