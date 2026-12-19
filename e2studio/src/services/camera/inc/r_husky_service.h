/*******************************************************************************************************************//**
 * @file r_husky_service.h
 * @brief Public interface for the R_HUSKY_SVC AI camera service layer on the Smart Relay platform.
 *
 * @details
 * Encapsulates the board-bound r_husky_t driver instance and FSP UART descriptor behind a clean service boundary.
 * Performs bring-up initialization (UART open + Ping + default algorithm selection with atomic rollback on error),
 * dispatches frame/ID queries into structured snapshots, and exposes control/accessor APIs without any dependency
 * on debug printing (APP_PRINT).
 *
 * @req RHUSKY-CR-023, RHUSKY-CR-024, RHUSKY-CR-025, RHUSKY-CR-026, RHUSKY-CR-027, RHUSKY-CR-028
 **********************************************************************************************************************/

#ifndef R_HUSKY_SERVICE_H_
#define R_HUSKY_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_husky.h"
#include "r_husky_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_HUSKY_SVC R_HUSKY AI Camera Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Supported frame query modes for R_HUSKY_SVC_Update() and R_HUSKY_SVC_UpdateById().
 * @req RHUSKY-CR-024, RHUSKY-CR-027
 */
typedef enum e_r_husky_svc_query_mode
{
    R_HUSKY_SVC_QUERY_ALL = 0U,         /**< Query all blocks and arrows (or all types for ID). */
    R_HUSKY_SVC_QUERY_BLOCKS,           /**< Query block results only. */
    R_HUSKY_SVC_QUERY_ARROWS,           /**< Query arrow results only. */
    R_HUSKY_SVC_QUERY_LEARNED,          /**< Query learned blocks and arrows (Update only). */
    R_HUSKY_SVC_QUERY_BLOCKS_LEARNED,   /**< Query learned block results only (Update only). */
    R_HUSKY_SVC_QUERY_ARROWS_LEARNED    /**< Query learned arrow results only (Update only). */
} r_husky_svc_query_mode_t;

/**
 * @brief Aggregated camera frame snapshot returned by R_HUSKY_SVC_Update() / R_HUSKY_SVC_UpdateById().
 * @req RHUSKY-CR-024, RHUSKY-CR-027
 */
typedef struct st_r_husky_svc_snapshot
{
    r_husky_info_t      info;             /**< Decoded COMMAND_RETURN_INFO metadata (copied by value). */
    size_t              result_count;     /**< Number of decoded results stored in driver [0, R_HUSKY_MAX_RESULTS]. */
    r_husky_algorithm_t active_algorithm; /**< Currently configured AI algorithm tracked by the service. */
    r_husky_status_t    last_status;      /**< Protocol status returned by the underlying query transaction. */
    bool                is_pro;           /**< True if HuskyLens Pro capability was confirmed at init. */
} r_husky_svc_snapshot_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

r_husky_status_t         R_HUSKY_SVC_Init(void);
fsp_err_t                R_HUSKY_SVC_Close(void);
bool                     R_HUSKY_SVC_IsReady(void);

r_husky_status_t         R_HUSKY_SVC_Update(r_husky_svc_query_mode_t mode,
                                            r_husky_svc_snapshot_t * const p_snapshot);
r_husky_status_t         R_HUSKY_SVC_UpdateById(r_husky_svc_query_mode_t mode,
                                                uint16_t id,
                                                r_husky_svc_snapshot_t * const p_snapshot);

r_husky_status_t         R_HUSKY_SVC_SetAlgorithm(r_husky_algorithm_t algorithm);
r_husky_status_t         R_HUSKY_SVC_Learn(uint16_t id);
r_husky_status_t         R_HUSKY_SVC_Forget(void);
r_husky_status_t         R_HUSKY_SVC_SetCustomName(uint8_t id, char const * const p_name);
r_husky_status_t         R_HUSKY_SVC_SavePhoto(void);
r_husky_status_t         R_HUSKY_SVC_SaveScreenshot(void);
r_husky_status_t         R_HUSKY_SVC_SaveModel(uint16_t file_number);
r_husky_status_t         R_HUSKY_SVC_LoadModel(uint16_t file_number);
r_husky_status_t         R_HUSKY_SVC_IsPro(bool * const p_is_pro);

r_husky_result_t const * R_HUSKY_SVC_GetResult(size_t index);
fsp_err_t                R_HUSKY_SVC_GetLastFspError(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_HUSKY_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_HUSKY_SERVICE_H_ */
