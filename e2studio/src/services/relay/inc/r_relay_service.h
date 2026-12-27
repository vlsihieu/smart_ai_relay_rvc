/*******************************************************************************************************************//**
 * @file r_relay_service.h
 * @brief Public interface for the R_RELAY_SVC 8-channel relay control service layer.
 *
 * @details
 * Wraps R_RELAY with board-owned static configuration, non-blocking timed pulse countdowns, structured command
 * dispatch, per-channel OFF -> ON actuation cycle counters, and consolidated status snapshots.
 *
 * @req RRELAY-CR-018, RRELAY-CR-019, RRELAY-CR-020, RRELAY-CR-021, RRELAY-CR-022, RRELAY-CR-026, RRELAY-CR-028
 **********************************************************************************************************************/

#ifndef R_RELAY_SERVICE_H_
#define R_RELAY_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_relay.h"
#include "r_relay_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_RELAY_SVC R_RELAY Output Control Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RRELAY-CR-018] Converts a valid r_relay_id_t index into its bitmask position. */
#define R_RELAY_SVC_CHANNEL_MASK(channel_id)  ((uint32_t) 1UL << (uint32_t) (channel_id))

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Semantic relay control commands accepted by R_RELAY_SVC_Execute().
 * @req RRELAY-CR-019
 */
typedef enum e_r_relay_svc_cmd
{
    R_RELAY_SVC_CMD_NONE       = 0U, /**< No operation. */
    R_RELAY_SVC_CMD_ON         = 1U, /**< Energize single channel_id (cancels any active pulse on it). */
    R_RELAY_SVC_CMD_OFF        = 2U, /**< Release single channel_id (cancels any active pulse on it). */
    R_RELAY_SVC_CMD_TOGGLE     = 3U, /**< Invert single channel_id (cancels any active pulse on it). */
    R_RELAY_SVC_CMD_PULSE      = 4U, /**< Energize channel_id for duration_ms, then auto-release in Process(). */
    R_RELAY_SVC_CMD_ALL_ON     = 5U, /**< Energize all 8 channels. */
    R_RELAY_SVC_CMD_ALL_OFF    = 6U, /**< Immediately release all 8 channels and cancel all pulses. */
    R_RELAY_SVC_CMD_APPLY_MASK = 7U  /**< Update channels selected by update_mask to match state_mask. */
} r_relay_svc_cmd_t;

/**
 * @brief Command request descriptor passed to R_RELAY_SVC_Execute().
 * @req RRELAY-CR-019
 */
typedef struct st_r_relay_svc_request
{
    r_relay_svc_cmd_t cmd;         /**< Command operation code. */
    r_relay_id_t      channel_id;  /**< Target channel (ON, OFF, TOGGLE, PULSE). */
    uint32_t          duration_ms; /**< Pulse ON duration in ms (PULSE: 1..R_RELAY_SVC_MAX_PULSE_DURATION_MS). */
    uint32_t          state_mask;  /**< Target bitmask (APPLY_MASK). */
    uint32_t          update_mask; /**< Channel selection mask (APPLY_MASK). */
} r_relay_svc_request_t;

/**
 * @brief Consolidated runtime status snapshot returned by R_RELAY_SVC_Process() / R_RELAY_SVC_GetStatus().
 * @req RRELAY-CR-020
 */
typedef struct st_r_relay_svc_status
{
    uint32_t active_mask;                 /**< Bitmask of channels currently energized (ON). */
    uint32_t pulsing_mask;                /**< Bitmask of channels currently running a timed pulse. */
    uint32_t changed_mask;                /**< Bitmask of channels changed during this Process() tick. */
    uint32_t cycle_count[R_RELAY_CH_MAX]; /**< Cumulative OFF -> ON actuation count per channel. */
} r_relay_svc_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_RELAY_SVC_Init(void);
fsp_err_t R_RELAY_SVC_Close(void);
bool      R_RELAY_SVC_IsReady(void);
fsp_err_t R_RELAY_SVC_Process(uint32_t elapsed_ms, r_relay_svc_status_t * const p_status);
fsp_err_t R_RELAY_SVC_Execute(r_relay_svc_request_t const * const p_request);

fsp_err_t R_RELAY_SVC_SetChannel(r_relay_id_t channel_id, bool energize);
fsp_err_t R_RELAY_SVC_ToggleChannel(r_relay_id_t channel_id);
fsp_err_t R_RELAY_SVC_PulseChannel(r_relay_id_t channel_id, uint32_t duration_ms);
fsp_err_t R_RELAY_SVC_SetMask(uint32_t state_mask, uint32_t update_mask);
fsp_err_t R_RELAY_SVC_AllOn(void);
fsp_err_t R_RELAY_SVC_AllOff(void);

fsp_err_t R_RELAY_SVC_IsEnergized(r_relay_id_t channel_id, bool * const p_energized);
fsp_err_t R_RELAY_SVC_GetMask(uint32_t * const p_active_mask);
fsp_err_t R_RELAY_SVC_GetStatus(r_relay_svc_status_t * const p_status);

/*******************************************************************************************************************//**
 * @} (end defgroup R_RELAY_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_RELAY_SERVICE_H_ */
