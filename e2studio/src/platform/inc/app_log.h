/*******************************************************************************************************************//**
 * @file app_log.h
 * @brief Leveled logging interface for Smart Relay v2 built on top of common_utils.h (SEGGER RTT).
 *
 * @details
 * Supports compile-time log stripping (APP_LOG_COMPILE_LEVEL), runtime log-level filtering,
 * optional millisecond timestamps, and formatted hex dumps for RS485 / Modbus / USB CDC frames.
 **********************************************************************************************************************/

#ifndef APP_LOG_H_
#define APP_LOG_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "common_types.h"
#include "common_utils.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup PLATFORM_APP_LOG Platform Leveled Logger
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** Preprocessor-safe log severity numeric constants for #if compile-time stripping. */
#define APP_LOG_LEVEL_NONE_VAL      (0U)
#define APP_LOG_LEVEL_ERROR_VAL     (1U)
#define APP_LOG_LEVEL_WARN_VAL      (2U)
#define APP_LOG_LEVEL_INFO_VAL      (3U)
#define APP_LOG_LEVEL_DEBUG_VAL     (4U)

/** Compile-time maximum log verbosity (override via -DAPP_LOG_COMPILE_LEVEL=...). */
#ifndef APP_LOG_COMPILE_LEVEL
#define APP_LOG_COMPILE_LEVEL       (APP_LOG_LEVEL_DEBUG_VAL)
#endif

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Log severity levels in ascending verbosity order.
 */
typedef enum e_app_log_level
{
    APP_LOG_LEVEL_NONE  = APP_LOG_LEVEL_NONE_VAL,  /**< Disable all log output. */
    APP_LOG_LEVEL_ERROR = APP_LOG_LEVEL_ERROR_VAL, /**< Critical/hardware errors. */
    APP_LOG_LEVEL_WARN  = APP_LOG_LEVEL_WARN_VAL,  /**< Recoverable anomalies or rejected inputs. */
    APP_LOG_LEVEL_INFO  = APP_LOG_LEVEL_INFO_VAL,  /**< Normal lifecycle and state transitions. */
    APP_LOG_LEVEL_DEBUG = APP_LOG_LEVEL_DEBUG_VAL  /**< Verbose diagnostic traces. */
} app_log_level_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

void            App_Log_Init(app_log_level_t initial_level);
void            App_Log_SetLevel(app_log_level_t level);
app_log_level_t App_Log_GetLevel(void);
void            App_Log_SetTimestampMs(uint32_t now_ms);
uint32_t        App_Log_GetTimestampMs(void);
void            App_Log_Write(app_log_level_t level, char const * const p_tag, char const * const p_fmt, ...);
void            App_Log_HexDump(app_log_level_t level,
                                char const * const p_tag,
                                char const * const p_prefix,
                                uint8_t const * const p_data,
                                uint32_t length);

/***********************************************************************************************************************
 * Convenience Logging Macros (ISO C11 compliant, zero GNU extensions)
 **********************************************************************************************************************/

#if (APP_LOG_COMPILE_LEVEL >= APP_LOG_LEVEL_ERROR_VAL)
#define APP_LOG_ERROR(tag, ...)     App_Log_Write(APP_LOG_LEVEL_ERROR, (tag), __VA_ARGS__)
#else
#define APP_LOG_ERROR(tag, ...)     ((void) 0)
#endif

#if (APP_LOG_COMPILE_LEVEL >= APP_LOG_LEVEL_WARN_VAL)
#define APP_LOG_WARN(tag, ...)      App_Log_Write(APP_LOG_LEVEL_WARN, (tag), __VA_ARGS__)
#else
#define APP_LOG_WARN(tag, ...)      ((void) 0)
#endif

#if (APP_LOG_COMPILE_LEVEL >= APP_LOG_LEVEL_INFO_VAL)
#define APP_LOG_INFO(tag, ...)      App_Log_Write(APP_LOG_LEVEL_INFO, (tag), __VA_ARGS__)
#else
#define APP_LOG_INFO(tag, ...)      ((void) 0)
#endif

#if (APP_LOG_COMPILE_LEVEL >= APP_LOG_LEVEL_DEBUG_VAL)
#define APP_LOG_DEBUG(tag, ...)     App_Log_Write(APP_LOG_LEVEL_DEBUG, (tag), __VA_ARGS__)
#else
#define APP_LOG_DEBUG(tag, ...)     ((void) 0)
#endif

/*******************************************************************************************************************//**
 * @} (end defgroup PLATFORM_APP_LOG)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* APP_LOG_H_ */
