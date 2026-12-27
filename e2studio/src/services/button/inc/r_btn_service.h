/*******************************************************************************************************************//**
 * @file r_btn_service.h
 * @brief Public interface for the R_BTN_SVC push-button input service layer of the Smart Relay system.
 *
 * @details
 * Provides a purely non-blocking service abstraction above the R_BTN driver. Owns board-specific configuration,
 * aggregates low-level button events into per-event button bitmasks, and maps button events to Smart Relay UI
 * semantic actions without any dependency on debug printing or blocking delays.
 *
 * @req RBTN-CR-021, RBTN-CR-022, RBTN-CR-023, RBTN-CR-024, RBTN-CR-025, RBTN-CR-029
 **********************************************************************************************************************/

#ifndef R_BTN_SERVICE_H_
#define R_BTN_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_btn.h"
#include "r_btn_service_cfg.h"

/*******************************************************************************************************************//**
 * @defgroup R_BTN_SVC R_BTN Input Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RBTN-CR-021] Converts a valid r_btn_id_t index into its bitmask position in r_btn_svc_output_t fields. */
#define R_BTN_SVC_BUTTON_MASK(button_id)  ((uint32_t) 1UL << (uint32_t) (button_id))

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Semantic UI actions consumed by the Smart Relay HMI/UI layer. Multiple actions may be set per cycle.
 * @req RBTN-CR-022
 */
typedef enum e_r_btn_svc_action
{
    R_BTN_SVC_ACTION_NONE   = 0x00000000U,           /**< No UI action generated in this cycle. */
    R_BTN_SVC_ACTION_UP     = 0x00000001U,           /**< Navigate Up (S1 pressed or repeated). */
    R_BTN_SVC_ACTION_DOWN   = 0x00000002U,           /**< Navigate Down (S2 pressed or repeated). */
    R_BTN_SVC_ACTION_LEFT   = 0x00000004U,           /**< Navigate Left (S3 pressed or repeated). */
    R_BTN_SVC_ACTION_RIGHT  = 0x00000008U,           /**< Navigate Right (S4 pressed or repeated). */
    R_BTN_SVC_ACTION_SELECT = 0x00000010U,           /**< Confirm / Select (S5 pressed). */
    R_BTN_SVC_ACTION_BACK   = 0x00000020U,           /**< Back / Cancel (S6 pressed). */
    R_BTN_SVC_ACTION_FRONT  = 0x00000040U,           /**< Front / Home screen (S7 pressed). */
    R_BTN_SVC_ACTION_HOME   = R_BTN_SVC_ACTION_FRONT /**< Compatibility alias for R_BTN_SVC_ACTION_FRONT. */
} r_btn_svc_action_t;

/**
 * @brief Aggregated button event bitmasks and UI action mask returned after each R_BTN_SVC_Process() cycle.
 * @req RBTN-CR-022
 */
typedef struct st_r_btn_svc_output
{
    uint32_t actions;      /**< Bitmask of r_btn_svc_action_t semantic UI actions. */
    uint32_t pressed;      /**< Button bitmask (R_BTN_SVC_BUTTON_MASK) for R_BTN_EVENT_PRESSED. */
    uint32_t released;     /**< Button bitmask (R_BTN_SVC_BUTTON_MASK) for R_BTN_EVENT_RELEASED. */
    uint32_t clicked;      /**< Button bitmask (R_BTN_SVC_BUTTON_MASK) for R_BTN_EVENT_CLICKED. */
    uint32_t long_pressed; /**< Button bitmask (R_BTN_SVC_BUTTON_MASK) for R_BTN_EVENT_LONG_PRESSED. */
    uint32_t repeated;     /**< Button bitmask (R_BTN_SVC_BUTTON_MASK) for R_BTN_EVENT_REPEAT. */
} r_btn_svc_output_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_BTN_SVC_Init(void);
fsp_err_t R_BTN_SVC_Process(uint32_t elapsed_ms, r_btn_svc_output_t * const p_output);
fsp_err_t R_BTN_SVC_IsPressed(r_btn_id_t button_id, bool * const p_pressed);
fsp_err_t R_BTN_SVC_Close(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_BTN_SVC)
 **********************************************************************************************************************/

#endif /* R_BTN_SERVICE_H_ */
