/*******************************************************************************************************************//**
 * @file r_app_camera.h
 * @brief Public interface for the R_APP_CAMERA application layer managing the HuskyLens AI camera.
 *
 * @details
 * Provides a periodic, caller-paced application controller above R_HUSKY_SVC. Features include configurable
 * polling decimation (e.g., 100 ms camera polls driven from a 10 ms system loop), optional target-ID filtering,
 * rising/falling target detection edge flags, consecutive error fault handling (READY / DEGRADED / FAULT),
 * and explicit recovery without any dependency on debug printing or blocking delays.
 *
 * @req RHUSKY-CR-029, RHUSKY-CR-030, RHUSKY-CR-031, RHUSKY-CR-032, RHUSKY-CR-033
 **********************************************************************************************************************/

#ifndef R_APP_CAMERA_H_
#define R_APP_CAMERA_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_husky_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_CAMERA R_APP_CAMERA HuskyLens Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RHUSKY-CR-029] Default camera polling interval in milliseconds when p_cfg is NULL. */
#define R_APP_CAMERA_DEFAULT_POLL_PERIOD_MS     (R_HUSKY_SVC_POLL_PERIOD_MS)

/** [RHUSKY-CR-029] Default consecutive error threshold before transitioning from DEGRADED to FAULT. */
#define R_APP_CAMERA_DEFAULT_MAX_ERRORS         (5U)

/** [RHUSKY-CR-029] Sentinel target ID indicating any detected object (no ID filter). */
#define R_APP_CAMERA_TARGET_ID_ANY              (0U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of the R_APP_CAMERA application controller.
 * @req RHUSKY-CR-029, RHUSKY-CR-030, RHUSKY-CR-032
 */
typedef enum e_r_app_camera_state
{
    R_APP_CAMERA_STATE_UNINITIALIZED = 0U, /**< Application controller and camera service are closed. */
    R_APP_CAMERA_STATE_READY,              /**< Operational with zero consecutive communication errors. */
    R_APP_CAMERA_STATE_DEGRADED,           /**< Experiencing transient errors below fault threshold. */
    R_APP_CAMERA_STATE_FAULT               /**< Error threshold reached; polling halted until Recover(). */
} r_app_camera_state_t;

/**
 * @brief Initialization configuration for the R_APP_CAMERA controller.
 * @req RHUSKY-CR-029, RHUSKY-CR-030
 */
typedef struct st_r_app_camera_cfg
{
    r_husky_algorithm_t      algorithm;              /**< Startup AI algorithm. */
    r_husky_svc_query_mode_t query_mode;             /**< Frame query mode (ALL, BLOCKS, ARROWS, LEARNED...). */
    uint32_t                 poll_period_ms;         /**< Minimum interval between camera UART polls (must be > 0). */
    uint16_t                 target_id;              /**< Target ID filter (0 = R_APP_CAMERA_TARGET_ID_ANY). */
    uint8_t                  max_consecutive_errors; /**< Fault threshold (must be > 0). */
} r_app_camera_cfg_t;

/**
 * @brief Cycle output reported by R_APP_Camera_Process().
 * @req RHUSKY-CR-029, RHUSKY-CR-031, RHUSKY-CR-032
 */
typedef struct st_r_app_camera_status
{
    r_app_camera_state_t   state;                /**< Current operational health state. */
    bool                   updated_this_cycle;   /**< True if a UART poll transaction ran on this tick. */
    bool                   has_target;           /**< True if at least one matching target is present. */
    bool                   target_detected_edge; /**< Rising edge: target transitioned absent -> present. */
    bool                   target_lost_edge;     /**< Falling edge: target transitioned present -> absent. */
    r_husky_svc_snapshot_t snapshot;             /**< Latest decoded service snapshot. */
    r_husky_result_t       primary_result;       /**< First detected matching Block/Arrow (valid if has_target). */
    uint32_t               consecutive_errors;   /**< Current consecutive error count. */
    uint32_t               frames_processed;     /**< Total successful polls since Init/Recover. */
} r_app_camera_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

r_husky_status_t     R_APP_Camera_Init(r_app_camera_cfg_t const * const p_cfg);
fsp_err_t            R_APP_Camera_Close(void);
r_husky_status_t     R_APP_Camera_Process(uint32_t elapsed_ms, r_app_camera_status_t * const p_status);
r_husky_status_t     R_APP_Camera_Recover(void);
r_husky_status_t     R_APP_Camera_SetMode(r_husky_algorithm_t algorithm, r_husky_svc_query_mode_t query_mode);
r_husky_status_t     R_APP_Camera_SetTargetId(uint16_t target_id);
r_husky_status_t     R_APP_Camera_LearnTarget(uint16_t id);
r_husky_status_t     R_APP_Camera_ForgetAll(void);
r_app_camera_state_t R_APP_Camera_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_CAMERA)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_CAMERA_H_ */
