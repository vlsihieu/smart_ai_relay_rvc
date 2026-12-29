/*******************************************************************************************************************//**
 * @file r_husky_service.c
 * @brief Implementation of the R_HUSKY_SVC AI camera service layer for the Smart Relay RA6M5 platform.
 *
 * @details
 * Owns the single board-bound r_husky_t driver instance, enforces lifecycle state guards, performs atomic rollback
 * if bring-up ping or default algorithm selection fails during R_HUSKY_SVC_Init(), and routes frame queries and
 * camera control commands cleanly through the service boundary without any debug-print dependency.
 *
 * @req RHUSKY-CR-023, RHUSKY-CR-024, RHUSKY-CR-025, RHUSKY-CR-026,
 *      RHUSKY-CR-027, RHUSKY-CR-028, RHUSKY-CR-034
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_husky_service.h"

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void r_husky_svc_fill_snapshot(r_husky_status_t status, r_husky_svc_snapshot_t * const p_snapshot);
static void r_husky_svc_control_timeout_enter(uint32_t * const p_saved_timeout_ms);
static void r_husky_svc_control_timeout_leave(uint32_t saved_timeout_ms);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

/** [RHUSKY-CR-025] Board-owned R_HUSKY driver instance encapsulated inside the service layer. */
static r_husky_t           g_r_husky_svc_driver     = R_HUSKY_INSTANCE_INIT;
static bool                g_r_husky_svc_opened     = false;
static bool                g_r_husky_svc_is_pro     = false;
static r_husky_algorithm_t g_r_husky_svc_algorithm  = R_HUSKY_SVC_DEFAULT_ALGORITHM;
static fsp_err_t           g_r_husky_svc_last_fsp   = FSP_SUCCESS;

/*******************************************************************************************************************//**
 * @addtogroup R_HUSKY_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_HUSKY_SVC service, verifies camera link via Ping, and sets the default AI algorithm.
 *
 * @req RHUSKY-CR-025, RHUSKY-CR-034
 *
 * @pre  BSP startup completed; R_HUSKY_SVC_UART_INSTANCE is dedicated to HuskyLens.
 * @post On R_HUSKY_STATUS_OK: g_r_husky_svc_opened == true and camera is configured for default algorithm.
 * @post On failure: g_r_husky_svc_opened == false and UART transport is rolled back via R_HUSKY_Close().
 *
 * @retval R_HUSKY_STATUS_OK               Service initialized and camera acknowledged.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT Service is already initialized.
 * @retval R_HUSKY_STATUS_FSP_ERROR        UART open/callbackSet failed (inspect R_HUSKY_SVC_GetLastFspError()).
 * @return Any protocol/timeout/busy status returned by R_HUSKY_Ping() or R_HUSKY_SetAlgorithm().
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_Init(void)
{
    fsp_err_t        fsp_err;
    r_husky_status_t status;
    bool             is_pro = false;

    /* [RHUSKY-CR-025] Prevent double initialization of the service. */
    if (g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-025] Step 1: Open underlying R_HUSKY UART transport. */
    fsp_err = R_HUSKY_Init(&g_r_husky_svc_driver,
                           &R_HUSKY_SVC_UART_INSTANCE,
                           R_HUSKY_SVC_TIMEOUT_MS);

    if (FSP_SUCCESS != fsp_err)
    {
        g_r_husky_svc_last_fsp = fsp_err;
        return R_HUSKY_STATUS_FSP_ERROR;
    }

    /* [RHUSKY-CR-025] Step 2: Verify UART link with bring-up knock sequence. */
    status = R_HUSKY_Ping(&g_r_husky_svc_driver);

    if (R_HUSKY_STATUS_OK != status)
    {
        g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);
        (void) R_HUSKY_Close(&g_r_husky_svc_driver);
        return status;
    }

    /* [RHUSKY-CR-025] Step 3: Select default startup AI algorithm. Algorithm reload can take >200 ms. */
    {
        uint32_t saved_timeout_ms;

        r_husky_svc_control_timeout_enter(&saved_timeout_ms);
        status = R_HUSKY_SetAlgorithm(&g_r_husky_svc_driver, R_HUSKY_SVC_DEFAULT_ALGORITHM);
        r_husky_svc_control_timeout_leave(saved_timeout_ms);
    }

    if (R_HUSKY_STATUS_OK != status)
    {
        g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);
        (void) R_HUSKY_Close(&g_r_husky_svc_driver);
        return status;
    }

    /* Best-effort Pro capability probe (non-fatal if standard firmware does not support IsPro). */
    if (R_HUSKY_STATUS_OK == R_HUSKY_IsPro(&g_r_husky_svc_driver, &is_pro))
    {
        g_r_husky_svc_is_pro = is_pro;
    }
    else
    {
        g_r_husky_svc_is_pro = false;
    }

    g_r_husky_svc_algorithm = R_HUSKY_SVC_DEFAULT_ALGORITHM;
    g_r_husky_svc_last_fsp  = FSP_SUCCESS;
    g_r_husky_svc_opened    = true;

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Closes the R_HUSKY_SVC service and releases the underlying R_HUSKY driver.
 *
 * @req RHUSKY-CR-026
 *
 * @retval FSP_SUCCESS      Service closed cleanly.
 * @retval FSP_ERR_NOT_OPEN Service is not currently initialized.
 * @return Any FSP close error propagated from R_HUSKY_Close().
 **********************************************************************************************************************/
fsp_err_t R_HUSKY_SVC_Close(void)
{
    fsp_err_t fsp_err;

    /* [RHUSKY-CR-026] Reject close when service is not open. */
    if (!g_r_husky_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    fsp_err                 = R_HUSKY_Close(&g_r_husky_svc_driver);
    g_r_husky_svc_last_fsp  = fsp_err;
    g_r_husky_svc_opened    = false;
    g_r_husky_svc_is_pro    = false;
    g_r_husky_svc_algorithm = R_HUSKY_SVC_DEFAULT_ALGORITHM;

    return fsp_err;
}

/*******************************************************************************************************************//**
 * @brief Returns whether the R_HUSKY_SVC service is initialized and ready for queries.
 * @req RHUSKY-CR-025, RHUSKY-CR-026
 **********************************************************************************************************************/
bool R_HUSKY_SVC_IsReady(void)
{
    return g_r_husky_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Queries current camera detections according to mode and populates a structured snapshot.
 *
 * @req RHUSKY-CR-027, RHUSKY-CR-034
 *
 * @param[in]  mode       Frame query filter (ALL, BLOCKS, ARROWS, LEARNED, BLOCKS_LEARNED, ARROWS_LEARNED).
 * @param[out] p_snapshot Pointer to caller-allocated snapshot structure.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_Update(r_husky_svc_query_mode_t mode,
                                    r_husky_svc_snapshot_t * const p_snapshot)
{
    r_husky_status_t status;

    /* [RHUSKY-CR-034] Validate service state and output pointer. */
    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_snapshot)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-027] Dispatch query to corresponding R_HUSKY driver API. */
    switch (mode)
    {
        case R_HUSKY_SVC_QUERY_ALL:
            status = R_HUSKY_RequestAll(&g_r_husky_svc_driver);
            break;

        case R_HUSKY_SVC_QUERY_BLOCKS:
            status = R_HUSKY_RequestBlocks(&g_r_husky_svc_driver);
            break;

        case R_HUSKY_SVC_QUERY_ARROWS:
            status = R_HUSKY_RequestArrows(&g_r_husky_svc_driver);
            break;

        case R_HUSKY_SVC_QUERY_LEARNED:
            status = R_HUSKY_RequestLearned(&g_r_husky_svc_driver);
            break;

        case R_HUSKY_SVC_QUERY_BLOCKS_LEARNED:
            status = R_HUSKY_RequestBlocksLearned(&g_r_husky_svc_driver);
            break;

        case R_HUSKY_SVC_QUERY_ARROWS_LEARNED:
            status = R_HUSKY_RequestArrowsLearned(&g_r_husky_svc_driver);
            break;

        default:
            return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);
    r_husky_svc_fill_snapshot(status, p_snapshot);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Queries current detections matching a specific learned ID and populates a structured snapshot.
 *
 * @req RHUSKY-CR-027, RHUSKY-CR-034
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_UpdateById(r_husky_svc_query_mode_t mode,
                                        uint16_t id,
                                        r_husky_svc_snapshot_t * const p_snapshot)
{
    r_husky_status_t status;

    /* [RHUSKY-CR-034] Validate service state and output pointer. */
    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_snapshot)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-027] Dispatch ID-filtered query. */
    switch (mode)
    {
        case R_HUSKY_SVC_QUERY_ALL:
            status = R_HUSKY_RequestById(&g_r_husky_svc_driver, id);
            break;

        case R_HUSKY_SVC_QUERY_BLOCKS:
            status = R_HUSKY_RequestBlocksById(&g_r_husky_svc_driver, id);
            break;

        case R_HUSKY_SVC_QUERY_ARROWS:
            status = R_HUSKY_RequestArrowsById(&g_r_husky_svc_driver, id);
            break;

        default:
            return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);
    r_husky_svc_fill_snapshot(status, p_snapshot);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Switches the active HuskyLens AI algorithm and updates cached service state on success.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_SetAlgorithm(r_husky_algorithm_t algorithm)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_SetAlgorithm(&g_r_husky_svc_driver, algorithm);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    if (R_HUSKY_STATUS_OK == status)
    {
        g_r_husky_svc_algorithm = algorithm;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to learn the current target under the specified non-zero ID.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_Learn(uint16_t id)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_Learn(&g_r_husky_svc_driver, id);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to forget all learned objects in the active algorithm.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_Forget(void)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_Forget(&g_r_husky_svc_driver);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Assigns a custom name (1..20 ASCII chars) to a learned ID (1..255).
 * @req RHUSKY-CR-028, RHUSKY-CR-034
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_SetCustomName(uint8_t id, char const * const p_name)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_SetCustomName(&g_r_husky_svc_driver, id, p_name);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Requests HuskyLens to save a photo to its SD card.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_SavePhoto(void)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_SavePhoto(&g_r_husky_svc_driver);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Requests HuskyLens to save a UI screenshot to its SD card.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_SaveScreenshot(void)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_SaveScreenshot(&g_r_husky_svc_driver);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Saves the active algorithm model to an SD-card slot number.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_SaveModel(uint16_t file_number)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_SaveModel(&g_r_husky_svc_driver, file_number);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Loads an algorithm model from an SD-card slot number.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_LoadModel(uint16_t file_number)
{
    r_husky_status_t status;
    uint32_t         saved_timeout_ms;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    r_husky_svc_control_timeout_enter(&saved_timeout_ms);
    status                 = R_HUSKY_LoadModel(&g_r_husky_svc_driver, file_number);
    r_husky_svc_control_timeout_leave(saved_timeout_ms);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Queries HuskyLens Pro hardware capability and updates cached service state.
 * @req RHUSKY-CR-028, RHUSKY-CR-034
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SVC_IsPro(bool * const p_is_pro)
{
    r_husky_status_t status;

    if (!g_r_husky_svc_opened)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_is_pro)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    status                 = R_HUSKY_IsPro(&g_r_husky_svc_driver, p_is_pro);
    g_r_husky_svc_last_fsp = R_HUSKY_GetLastFspError(&g_r_husky_svc_driver);

    if (R_HUSKY_STATUS_OK == status)
    {
        g_r_husky_svc_is_pro = *p_is_pro;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Returns one decoded detection result by index through the service boundary.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
r_husky_result_t const * R_HUSKY_SVC_GetResult(size_t index)
{
    if (!g_r_husky_svc_opened)
    {
        return NULL;
    }

    return R_HUSKY_GetResult(&g_r_husky_svc_driver, index);
}

/*******************************************************************************************************************//**
 * @brief Returns the most recent raw FSP error captured by the service or underlying driver.
 * @req RHUSKY-CR-028
 **********************************************************************************************************************/
fsp_err_t R_HUSKY_SVC_GetLastFspError(void)
{
    return g_r_husky_svc_last_fsp;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Temporarily raises the driver timeout for a model-reloading control command.
 * @req RHUSKY-CR-023
 **********************************************************************************************************************/
static void r_husky_svc_control_timeout_enter(uint32_t * const p_saved_timeout_ms)
{
    *p_saved_timeout_ms             = g_r_husky_svc_driver.timeout_ms;
    g_r_husky_svc_driver.timeout_ms = R_HUSKY_SVC_CONTROL_TIMEOUT_MS;
}

/*******************************************************************************************************************//**
 * @brief Restores the short query timeout after a control command so unplug detection stays fast.
 * @req RHUSKY-CR-023
 **********************************************************************************************************************/
static void r_husky_svc_control_timeout_leave(uint32_t saved_timeout_ms)
{
    g_r_husky_svc_driver.timeout_ms = saved_timeout_ms;
}

/*******************************************************************************************************************//**
 * @brief Populates a caller-owned snapshot struct from the internal driver state after a query.
 * @req RHUSKY-CR-027, RHUSKY-CR-034
 **********************************************************************************************************************/
static void r_husky_svc_fill_snapshot(r_husky_status_t status, r_husky_svc_snapshot_t * const p_snapshot)
{
    r_husky_info_t const * p_info;

    if (NULL == p_snapshot)
    {
        return;
    }

    memset(p_snapshot, 0, sizeof(*p_snapshot));
    p_snapshot->active_algorithm = g_r_husky_svc_algorithm;
    p_snapshot->last_status      = status;
    p_snapshot->is_pro           = g_r_husky_svc_is_pro;

    if ((R_HUSKY_STATUS_OK == status) || (R_HUSKY_STATUS_OVERFLOW == status))
    {
        p_info = R_HUSKY_GetInfo(&g_r_husky_svc_driver);

        if (NULL != p_info)
        {
            p_snapshot->info = *p_info;
        }

        p_snapshot->result_count = R_HUSKY_GetResultCount(&g_r_husky_svc_driver);
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_HUSKY_SVC)
 **********************************************************************************************************************/
