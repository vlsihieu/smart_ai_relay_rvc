/*******************************************************************************************************************//**
 * @file app_error.c
 * @brief Implementation of centralized error reporting, string lookup, and trap handling for Smart Relay v2.
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "app_error.h"
#include "app_log.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

static char const * const gp_app_module_names[APP_MOD_MAX] =
{
    [APP_MOD_PLATFORM] = "PLATFORM",
    [APP_MOD_RELAY]    = "RELAY",
    [APP_MOD_BTN]      = "BTN",
    [APP_MOD_RS485]    = "RS485",
    [APP_MOD_USB]      = "USB",
    [APP_MOD_BRIDGE]   = "BRIDGE",
    [APP_MOD_DISPLAY]  = "DISPLAY",
    [APP_MOD_HUSKY]    = "HUSKY",
    [APP_MOD_WIFI]     = "WIFI",
    [APP_MOD_RTC]      = "RTC"
};

/***********************************************************************************************************************
 * Global variables
 **********************************************************************************************************************/

volatile app_error_record_t g_app_last_error =
{
    .err_code    = FSP_SUCCESS,
    .module_id   = APP_MOD_PLATFORM,
    .line        = 0U,
    .total_count = 0U,
    .p_file      = NULL
};

/*******************************************************************************************************************//**
 * @addtogroup PLATFORM_APP_ERROR
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Converts an FSP error code to its symbolic name string.
 **********************************************************************************************************************/

char const * App_Error_ToString(fsp_err_t err)
{
    switch (err)
    {
        case FSP_SUCCESS:              return "FSP_SUCCESS";
        case FSP_ERR_ASSERTION:        return "FSP_ERR_ASSERTION";
        case FSP_ERR_INVALID_POINTER:  return "FSP_ERR_INVALID_POINTER";
        case FSP_ERR_INVALID_ARGUMENT: return "FSP_ERR_INVALID_ARGUMENT";
        case FSP_ERR_NOT_OPEN:         return "FSP_ERR_NOT_OPEN";
        case FSP_ERR_ALREADY_OPEN:     return "FSP_ERR_ALREADY_OPEN";
        case FSP_ERR_IN_USE:           return "FSP_ERR_IN_USE";
        case FSP_ERR_TIMEOUT:          return "FSP_ERR_TIMEOUT";
        case FSP_ERR_ABORTED:          return "FSP_ERR_ABORTED";
        case FSP_ERR_UNSUPPORTED:      return "FSP_ERR_UNSUPPORTED";
        case FSP_ERR_OVERFLOW:         return "FSP_ERR_OVERFLOW";
        case FSP_ERR_UNDERFLOW:        return "FSP_ERR_UNDERFLOW";
        case FSP_ERR_INTERNAL:         return "FSP_ERR_INTERNAL";
        default:                       return "FSP_ERR_UNKNOWN";
    }
}

/*******************************************************************************************************************//**
 * @brief Returns the module name string for a module ID.
 **********************************************************************************************************************/

char const * App_Error_ModuleName(app_module_id_t module_id)
{
    if (((uint32_t) module_id) < (uint32_t) APP_MOD_MAX)
    {
        return gp_app_module_names[(uint32_t) module_id];
    }

    return "UNKNOWN";
}

fsp_err_t App_Error_Report(app_module_id_t module_id,
                           fsp_err_t err,
                           char const * const p_file,
                           uint32_t line)
{
    if (FSP_SUCCESS == err)
    {
        return FSP_SUCCESS;
    }

    g_app_last_error.err_code  = err;
    g_app_last_error.module_id = module_id;
    g_app_last_error.line      = line;
    g_app_last_error.p_file    = p_file;

    if (g_app_last_error.total_count < UINT32_MAX)
    {
        g_app_last_error.total_count++;
    }

    APP_LOG_ERROR(App_Error_ModuleName(module_id),
                  "%s (0x%08X) at %s:%lu",
                  App_Error_ToString(err),
                  (unsigned int) err,
                  (NULL != p_file) ? p_file : "?",
                  (unsigned long) line);

    return err;
}

void App_Error_Trap(app_module_id_t module_id,
                    fsp_err_t err,
                    char const * const p_file,
                    uint32_t line)
{
    if (FSP_SUCCESS == err)
    {
        return;
    }

    (void) App_Error_Report(module_id, err, p_file, line);
    APP_ERR_TRAP(err);
}

/*******************************************************************************************************************//**
 * @brief Copies the last recorded error record into p_record.
 **********************************************************************************************************************/

void App_Error_GetLast(app_error_record_t * const p_record)
{
    if (NULL == p_record)
    {
        return;
    }

    p_record->err_code    = g_app_last_error.err_code;
    p_record->module_id   = g_app_last_error.module_id;
    p_record->line        = g_app_last_error.line;
    p_record->total_count = g_app_last_error.total_count;
    p_record->p_file      = g_app_last_error.p_file;
}

/*******************************************************************************************************************//**
 * @brief Clears the last recorded error record.
 **********************************************************************************************************************/

void App_Error_Clear(void)
{
    g_app_last_error.err_code    = FSP_SUCCESS;
    g_app_last_error.module_id   = APP_MOD_PLATFORM;
    g_app_last_error.line        = 0U;
    g_app_last_error.total_count = 0U;
    g_app_last_error.p_file      = NULL;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup PLATFORM_APP_ERROR)
 **********************************************************************************************************************/
