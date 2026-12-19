/*******************************************************************************************************************//**
 * @file app_error.h
 * @brief Centralized error recording, string conversion, and trap utilities for Smart Relay v2.
 *
 * @details
 * Captures the most recent error across all firmware modules into g_app_last_error for J-Link Live Watch
 * inspection, logs human-readable FSP error names via app_log, and provides uniform error-check macros.
 **********************************************************************************************************************/

#ifndef APP_ERROR_H_
#define APP_ERROR_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "hal_data.h"
#include "common_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup PLATFORM_APP_ERROR Platform Error Handler
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Diagnostic record of the most recently reported firmware error.
 */
typedef struct st_app_error_record
{
    fsp_err_t       err_code;    /**< Last non-FSP_SUCCESS error code recorded. */
    app_module_id_t module_id;   /**< Reporting module identifier. */
    uint32_t        line;        /**< Source line number where error was reported. */
    uint32_t        total_count; /**< Saturating cumulative count of reported errors. */
    char const    * p_file;      /**< Source file name pointer (__FILE__). */
} app_error_record_t;

/***********************************************************************************************************************
 * Global variables (for J-Link Live Watch / Expressions)
 **********************************************************************************************************************/

/** Live snapshot of the most recent reported error. */
extern volatile app_error_record_t g_app_last_error;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

char const * App_Error_ToString(fsp_err_t err);
char const * App_Error_ModuleName(app_module_id_t module_id);
fsp_err_t    App_Error_Report(app_module_id_t module_id,
                              fsp_err_t err,
                              char const * const p_file,
                              uint32_t line);
void         App_Error_Trap(app_module_id_t module_id,
                            fsp_err_t err,
                            char const * const p_file,
                            uint32_t line);
void         App_Error_GetLast(app_error_record_t * const p_record);
void         App_Error_Clear(void);

/***********************************************************************************************************************
 * Convenience Error-Handling Macros
 **********************************************************************************************************************/

/** Reports an error (if err != FSP_SUCCESS) and evaluates to err. */
#define APP_ERROR_REPORT(mod_id, err) \
    App_Error_Report((mod_id), (err), __FILE__, (uint32_t) __LINE__)

/** Evaluates expr; if != FSP_SUCCESS, logs/records error and returns it from the calling function. */
#define APP_ERROR_CHECK_RET(mod_id, expr) \
    do { \
        fsp_err_t const _app_err_ = (expr); \
        if (FSP_SUCCESS != _app_err_) \
        { \
            return App_Error_Report((mod_id), _app_err_, __FILE__, (uint32_t) __LINE__); \
        } \
    } while (0)

/** Reports an unrecoverable error and halts execution via APP_ERR_TRAP(). */
#define APP_ERROR_TRAP(mod_id, err) \
    App_Error_Trap((mod_id), (err), __FILE__, (uint32_t) __LINE__)

/*******************************************************************************************************************//**
 * @} (end defgroup PLATFORM_APP_ERROR)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* APP_ERROR_H_ */
