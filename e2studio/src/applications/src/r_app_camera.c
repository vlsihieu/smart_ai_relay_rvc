/*******************************************************************************************************************//**
 * @file r_app_camera.c
 * @brief Implementation of the R_APP_CAMERA HuskyLens application controller for the Smart Relay platform.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_HUSKY_SVC directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @details
 * Drives R_HUSKY_SVC on a decimated periodic cadence, tracks target presence and detected/lost edges, maintains
 * health state transitions (UNINITIALIZED -> READY <-> DEGRADED -> FAULT), and supports explicit fault recovery.
 *
 * @req RHUSKY-CR-029, RHUSKY-CR-030, RHUSKY-CR-031, RHUSKY-CR-032, RHUSKY-CR-033, RHUSKY-CR-034
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_camera.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Internal runtime control context for R_APP_CAMERA.
 * @req RHUSKY-CR-030, RHUSKY-CR-031, RHUSKY-CR-032
 */
typedef struct st_r_app_camera_runtime
{
    r_app_camera_state_t   state;
    r_app_camera_cfg_t     cfg;
    uint32_t               poll_elapsed_ms;
    uint32_t               consecutive_errors;
    uint32_t               frames_processed;
    bool                   prev_has_target;
    bool                   has_target;
    r_husky_svc_snapshot_t last_snapshot;
    r_husky_result_t       primary_result;
} r_app_camera_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_camera_saturating_add(uint32_t value, uint32_t increment);
static void     r_app_camera_reset_runtime(void);
static bool     r_app_camera_select_primary(size_t result_count,
                                            uint16_t target_id,
                                            r_husky_result_t * const p_primary);
static void     r_app_camera_handle_error(r_husky_status_t status);
static bool     r_app_camera_query_mode_is_valid(r_husky_svc_query_mode_t mode, uint16_t target_id);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_camera_runtime_t g_r_app_camera = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_CAMERA
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_CAMERA and brings up the underlying R_HUSKY_SVC service.
 *
 * @details
 * Accepts NULL for p_cfg to use default configuration (face recognition, QUERY_ALL, 100 ms poll period, any target,
 * 5 max consecutive errors). When a custom algorithm differs from R_HUSKY_SVC_DEFAULT_ALGORITHM, switches algorithm
 * immediately; rolls back service close if switching fails.
 *
 * @req RHUSKY-CR-030, RHUSKY-CR-034
 *
 * @param[in] p_cfg Optional configuration pointer (NULL selects built-in defaults).
 *
 * @retval R_HUSKY_STATUS_OK               Application controller initialized in READY state.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT Already initialized, or invalid poll_period/errors/mode/algorithm.
 * @return Any error status returned by R_HUSKY_SVC_Init() or R_HUSKY_SVC_SetAlgorithm().
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_Init(r_app_camera_cfg_t const * const p_cfg)
{
    r_app_camera_cfg_t effective_cfg;
    r_husky_status_t   status;

    /* [RHUSKY-CR-030] Prevent double initialization. */
    if (R_APP_CAMERA_STATE_UNINITIALIZED != g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-030, RHUSKY-CR-034] Build effective configuration and validate parameters. */
    if (NULL == p_cfg)
    {
        effective_cfg.algorithm              = R_HUSKY_SVC_DEFAULT_ALGORITHM;
        effective_cfg.query_mode             = R_HUSKY_SVC_DEFAULT_QUERY_MODE;
        effective_cfg.poll_period_ms         = R_APP_CAMERA_DEFAULT_POLL_PERIOD_MS;
        effective_cfg.target_id              = R_APP_CAMERA_TARGET_ID_ANY;
        effective_cfg.max_consecutive_errors = R_APP_CAMERA_DEFAULT_MAX_ERRORS;
    }
    else
    {
        effective_cfg = *p_cfg;

        if ((0U == effective_cfg.poll_period_ms) ||
            (0U == effective_cfg.max_consecutive_errors) ||
            ((uint32_t) effective_cfg.algorithm > (uint32_t) R_HUSKY_ALGO_OBJECT_CLASSIFICATION) ||
            (!r_app_camera_query_mode_is_valid(effective_cfg.query_mode, effective_cfg.target_id)))
        {
            return R_HUSKY_STATUS_INVALID_ARGUMENT;
        }
    }

    /* [RHUSKY-CR-030] Initialize underlying camera service layer. */
    status = R_HUSKY_SVC_Init();

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    /* [RHUSKY-CR-030] Apply requested startup algorithm if different from service default. */
    if (effective_cfg.algorithm != 0)
    {
        status = R_HUSKY_SVC_SetAlgorithm(effective_cfg.algorithm);

        if (R_HUSKY_STATUS_OK != status)
        {
            (void) R_HUSKY_SVC_Close();
            return status;
        }
    }

    r_app_camera_reset_runtime();
    g_r_app_camera.cfg             = effective_cfg;
    g_r_app_camera.poll_elapsed_ms = effective_cfg.poll_period_ms; /* Trigger immediate first poll. */
    g_r_app_camera.state           = R_APP_CAMERA_STATE_READY;

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_CAMERA, closes R_HUSKY_SVC, and resets all internal runtime state.
 *
 * @req RHUSKY-CR-030
 *
 * @retval FSP_SUCCESS      Application controller closed cleanly.
 * @retval FSP_ERR_NOT_OPEN Controller is not initialized.
 **********************************************************************************************************************/
fsp_err_t R_APP_Camera_Close(void)
{
    fsp_err_t err;

    /* [RHUSKY-CR-030] Reject close when uninitialized. */
    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_HUSKY_SVC_Close();
    r_app_camera_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Advances the periodic camera controller timer, polls HuskyLens on cadence, and outputs detection status.
 *
 * @details
 * Accumulates elapsed_ms using overflow-safe saturating addition. When poll_elapsed_ms >= poll_period_ms and state
 * is READY or DEGRADED, queries R_HUSKY_SVC_Update() (or UpdateById() when target_id != 0), updates primary target
 * and rising/falling presence edges, or updates fault state on communication error. When state is FAULT, no UART
 * transaction is issued until R_APP_Camera_Recover() succeeds.
 *
 * @req RHUSKY-CR-031, RHUSKY-CR-032, RHUSKY-CR-034
 *
 * @param[in]  elapsed_ms Time elapsed since previous R_APP_Camera_Process() call in milliseconds (must be > 0).
 * @param[out] p_status   Pointer receiving cycle status, snapshot, primary target, and edge flags.
 *
 * @retval R_HUSKY_STATUS_OK               Tick completed (or camera returned OVERFLOW handled as valid partial frame).
 * @retval R_HUSKY_STATUS_NOT_INITIALIZED  Controller is uninitialized.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT elapsed_ms is 0U or p_status is NULL.
 * @return Underlying camera error status if a poll transaction failed on this tick.
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_Process(uint32_t elapsed_ms, r_app_camera_status_t * const p_status)
{
    r_husky_status_t       status       = R_HUSKY_STATUS_OK;
    bool                   did_poll     = false;
    bool                   detected_now = false;
    bool                   edge_rise    = false;
    bool                   edge_fall    = false;
    r_husky_svc_snapshot_t snap;
    r_husky_result_t       primary;

    /* [RHUSKY-CR-034] Validate lifecycle state and arguments. */
    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-032] In FAULT state, report cached state without issuing UART traffic. */
    if (R_APP_CAMERA_STATE_FAULT != g_r_app_camera.state)
    {
        /* [RHUSKY-CR-031] Saturating periodic polling cadence accumulator. */
        g_r_app_camera.poll_elapsed_ms = r_app_camera_saturating_add(g_r_app_camera.poll_elapsed_ms, elapsed_ms);

        if (g_r_app_camera.poll_elapsed_ms >= g_r_app_camera.cfg.poll_period_ms)
        {
            g_r_app_camera.poll_elapsed_ms %= g_r_app_camera.cfg.poll_period_ms;
            did_poll = true;

            /* [RHUSKY-CR-031] Dispatch either unfiltered or ID-filtered service query. */
            if (R_APP_CAMERA_TARGET_ID_ANY == g_r_app_camera.cfg.target_id)
            {
                status = R_HUSKY_SVC_Update(g_r_app_camera.cfg.query_mode, &snap);
            }
            else
            {
                status = R_HUSKY_SVC_UpdateById(g_r_app_camera.cfg.query_mode,
                                                g_r_app_camera.cfg.target_id,
                                                &snap);
            }

            if ((R_HUSKY_STATUS_OK == status) || (R_HUSKY_STATUS_OVERFLOW == status))
            {
                /* [RHUSKY-CR-031, RHUSKY-CR-032] Valid frame received -> reset error counter and restore READY. */
                g_r_app_camera.consecutive_errors = 0U;
                g_r_app_camera.state              = R_APP_CAMERA_STATE_READY;
                g_r_app_camera.frames_processed   = r_app_camera_saturating_add(g_r_app_camera.frames_processed, 1U);
                g_r_app_camera.last_snapshot      = snap;

                memset(&primary, 0, sizeof(primary));
                detected_now = r_app_camera_select_primary(snap.result_count,
                                                           g_r_app_camera.cfg.target_id,
                                                           &primary);

                edge_rise = (detected_now && (!g_r_app_camera.prev_has_target));
                edge_fall = ((!detected_now) && g_r_app_camera.prev_has_target);

                g_r_app_camera.prev_has_target = detected_now;
                g_r_app_camera.has_target      = detected_now;
                g_r_app_camera.primary_result  = primary;
            }
            else
            {
                /* [RHUSKY-CR-032] Record error and evaluate READY -> DEGRADED -> FAULT transition. */
                r_app_camera_handle_error(status);
            }
        }
    }

    /* [RHUSKY-CR-031] Populate caller status output. */
    p_status->state                = g_r_app_camera.state;
    p_status->updated_this_cycle   = did_poll;
    p_status->has_target           = g_r_app_camera.has_target;
    p_status->target_detected_edge = edge_rise;
    p_status->target_lost_edge     = edge_fall;
    p_status->snapshot             = g_r_app_camera.last_snapshot;
    p_status->primary_result       = g_r_app_camera.primary_result;
    p_status->consecutive_errors   = g_r_app_camera.consecutive_errors;
    p_status->frames_processed     = g_r_app_camera.frames_processed;

    return status;
}

/*******************************************************************************************************************//**
 * @brief Attempts recovery from DEGRADED or FAULT state by re-initializing R_HUSKY_SVC with the saved configuration.
 *
 * @req RHUSKY-CR-032
 *
 * @retval R_HUSKY_STATUS_OK              Recovery succeeded and controller returned to READY state.
 * @retval R_HUSKY_STATUS_NOT_INITIALIZED Controller has not been initialized.
 * @return Error status if re-initialization failed (controller stays in FAULT state).
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_Recover(void)
{
    r_husky_status_t status;

    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    /* [RHUSKY-CR-032] Close and re-open underlying camera service cleanly. */
    if (R_HUSKY_SVC_IsReady())
    {
        (void) R_HUSKY_SVC_Close();
    }

    status = R_HUSKY_SVC_Init();

    if (R_HUSKY_STATUS_OK != status)
    {
        g_r_app_camera.state = R_APP_CAMERA_STATE_FAULT;
        return status;
    }

    if (g_r_app_camera.cfg.algorithm != 0)
    {
        status = R_HUSKY_SVC_SetAlgorithm(g_r_app_camera.cfg.algorithm);

        if (R_HUSKY_STATUS_OK != status)
        {
            (void) R_HUSKY_SVC_Close();
            g_r_app_camera.state = R_APP_CAMERA_STATE_FAULT;
            return status;
        }
    }

    g_r_app_camera.consecutive_errors = 0U;
    g_r_app_camera.poll_elapsed_ms    = g_r_app_camera.cfg.poll_period_ms;
    g_r_app_camera.has_target         = false;
    g_r_app_camera.prev_has_target    = false;
    g_r_app_camera.state              = R_APP_CAMERA_STATE_READY;

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Dynamically changes the active AI algorithm and query mode.
 * @req RHUSKY-CR-033, RHUSKY-CR-034
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_SetMode(r_husky_algorithm_t algorithm, r_husky_svc_query_mode_t query_mode)
{
    r_husky_status_t status;

    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if (((uint32_t) algorithm > (uint32_t) R_HUSKY_ALGO_OBJECT_CLASSIFICATION) ||
        (!r_app_camera_query_mode_is_valid(query_mode, g_r_app_camera.cfg.target_id)))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    status = R_HUSKY_SVC_SetAlgorithm(algorithm);

    if (R_HUSKY_STATUS_OK == status)
    {
        g_r_app_camera.cfg.algorithm  = algorithm;
        g_r_app_camera.cfg.query_mode = query_mode;
        g_r_app_camera.has_target     = false;
        g_r_app_camera.prev_has_target = false;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Updates the target ID filter (0U = any target; >0U requires query_mode in {ALL, BLOCKS, ARROWS}).
 * @req RHUSKY-CR-033, RHUSKY-CR-034
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_SetTargetId(uint16_t target_id)
{
    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if (!r_app_camera_query_mode_is_valid(g_r_app_camera.cfg.query_mode, target_id))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    g_r_app_camera.cfg.target_id   = target_id;
    g_r_app_camera.has_target      = false;
    g_r_app_camera.prev_has_target = false;

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to learn the currently framed object under the specified non-zero ID.
 * @req RHUSKY-CR-033
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_LearnTarget(uint16_t id)
{
    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    return R_HUSKY_SVC_Learn(id);
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to forget all learned objects for the active algorithm.
 * @req RHUSKY-CR-033
 **********************************************************************************************************************/
r_husky_status_t R_APP_Camera_ForgetAll(void)
{
    if (R_APP_CAMERA_STATE_UNINITIALIZED == g_r_app_camera.state)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    return R_HUSKY_SVC_Forget();
}

/*******************************************************************************************************************//**
 * @brief Returns the current operational health state of R_APP_CAMERA.
 * @req RHUSKY-CR-030, RHUSKY-CR-032
 **********************************************************************************************************************/
r_app_camera_state_t R_APP_Camera_GetState(void)
{
    return g_r_app_camera.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Performs unsigned 32-bit saturating addition to prevent timer/counter overflow.
 * @req RHUSKY-CR-031, RHUSKY-CR-034
 **********************************************************************************************************************/
static uint32_t r_app_camera_saturating_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

/*******************************************************************************************************************//**
 * @brief Resets all internal R_APP_CAMERA runtime fields to clean uninitialized defaults.
 * @req RHUSKY-CR-030
 **********************************************************************************************************************/
static void r_app_camera_reset_runtime(void)
{
    memset(&g_r_app_camera, 0, sizeof(g_r_app_camera));
    g_r_app_camera.state = R_APP_CAMERA_STATE_UNINITIALIZED;
}

/*******************************************************************************************************************//**
 * @brief Selects the first decoded result matching target_id (or index 0 when target_id == ANY).
 * @req RHUSKY-CR-031, RHUSKY-CR-034
 **********************************************************************************************************************/
static bool r_app_camera_select_primary(size_t result_count,
                                        uint16_t target_id,
                                        r_husky_result_t * const p_primary)
{
    size_t                   index;
    r_husky_result_t const * p_res;
    int16_t                  res_id;

    if ((NULL == p_primary) || (0U == result_count))
    {
        return false;
    }

    for (index = 0U; index < result_count; index++)
    {
        p_res = R_HUSKY_SVC_GetResult(index);

        if (NULL == p_res)
        {
            break;
        }

        if (R_APP_CAMERA_TARGET_ID_ANY == target_id)
        {
            *p_primary = *p_res;
            return true;
        }

        res_id = (R_HUSKY_RESULT_BLOCK == p_res->type) ? p_res->data.block.id : p_res->data.arrow.id;

        if ((res_id > 0) && ((uint16_t) res_id == target_id))
        {
            *p_primary = *p_res;
            return true;
        }
    }

    return false;
}

/*******************************************************************************************************************//**
 * @brief Increments consecutive error count and updates health state (DEGRADED -> FAULT at threshold).
 * @req RHUSKY-CR-032
 **********************************************************************************************************************/
static void r_app_camera_handle_error(r_husky_status_t status)
{
    g_r_app_camera.last_snapshot.last_status = status;
    g_r_app_camera.consecutive_errors        = r_app_camera_saturating_add(g_r_app_camera.consecutive_errors, 1U);

    if (g_r_app_camera.consecutive_errors >= (uint32_t) g_r_app_camera.cfg.max_consecutive_errors)
    {
        g_r_app_camera.state = R_APP_CAMERA_STATE_FAULT;
    }
    else
    {
        g_r_app_camera.state = R_APP_CAMERA_STATE_DEGRADED;
    }
}

/*******************************************************************************************************************//**
 * @brief Validates query_mode enum bounds and compatibility with target_id filtering.
 * @req RHUSKY-CR-030, RHUSKY-CR-033, RHUSKY-CR-034
 **********************************************************************************************************************/
static bool r_app_camera_query_mode_is_valid(r_husky_svc_query_mode_t mode, uint16_t target_id)
{
    if (R_APP_CAMERA_TARGET_ID_ANY == target_id)
    {
        return ((uint32_t) mode <= (uint32_t) R_HUSKY_SVC_QUERY_ARROWS_LEARNED);
    }

    return ((R_HUSKY_SVC_QUERY_ALL == mode) ||
            (R_HUSKY_SVC_QUERY_BLOCKS == mode) ||
            (R_HUSKY_SVC_QUERY_ARROWS == mode));
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_CAMERA)
 **********************************************************************************************************************/
