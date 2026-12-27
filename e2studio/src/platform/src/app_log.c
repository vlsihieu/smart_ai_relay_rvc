/*******************************************************************************************************************//**
 * @file app_log.c
 * @brief Implementation of the Smart Relay v2 leveled logger over common_utils.h (SEGGER RTT).
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdarg.h>
#include <stdio.h>
#include "app_log.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define APP_LOG_LINE_BUF_SIZE       (192U)
#define APP_LOG_HEX_BYTES_PER_LINE  (16U)

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static char const * app_log_level_tag(app_log_level_t level);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static app_log_level_t g_app_log_level        = APP_LOG_LEVEL_INFO;
static uint32_t        g_app_log_timestamp_ms = 0U;

/*******************************************************************************************************************//**
 * @addtogroup PLATFORM_APP_LOG
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the application logger with an initial level.
 **********************************************************************************************************************/

void App_Log_Init(app_log_level_t initial_level)
{
    g_app_log_timestamp_ms = 0U;
    App_Log_SetLevel(initial_level);
}

/*******************************************************************************************************************//**
 * @brief Sets the current log level threshold.
 **********************************************************************************************************************/

void App_Log_SetLevel(app_log_level_t level)
{
    if (level <= APP_LOG_LEVEL_DEBUG)
    {
        g_app_log_level = level;
    }
}

/*******************************************************************************************************************//**
 * @brief Returns the current log level threshold.
 **********************************************************************************************************************/

app_log_level_t App_Log_GetLevel(void)
{
    return g_app_log_level;
}

/*******************************************************************************************************************//**
 * @brief Stores the timestamp (ms) stamped onto subsequent log lines.
 **********************************************************************************************************************/

void App_Log_SetTimestampMs(uint32_t now_ms)
{
    g_app_log_timestamp_ms = now_ms;
}

/*******************************************************************************************************************//**
 * @brief Returns the last timestamp (ms) supplied to the logger.
 **********************************************************************************************************************/

uint32_t App_Log_GetTimestampMs(void)
{
    return g_app_log_timestamp_ms;
}

/*******************************************************************************************************************//**
 * @brief Emits a formatted log line at the given level/tag when the level is enabled.
 **********************************************************************************************************************/

void App_Log_Write(app_log_level_t level, char const * const p_tag, char const * const p_fmt, ...)
{
    char    msg_buf[APP_LOG_LINE_BUF_SIZE];
    va_list args;

    if ((APP_LOG_LEVEL_NONE == level) || (level > g_app_log_level) || (NULL == p_fmt))
    {
        return;
    }

    va_start(args, p_fmt);
    (void) vsnprintf(msg_buf, sizeof(msg_buf), p_fmt, args);
    va_end(args);

    msg_buf[sizeof(msg_buf) - 1U] = '\0';

    APP_PRINT("[%08lu][%s][%s] %s\r\n",
              (unsigned long) g_app_log_timestamp_ms,
              app_log_level_tag(level),
              (NULL != p_tag) ? p_tag : "SYS",
              msg_buf);
}

void App_Log_HexDump(app_log_level_t level,
                     char const * const p_tag,
                     char const * const p_prefix,
                     uint8_t const * const p_data,
                     uint32_t length)
{
    uint32_t offset = 0U;
    uint32_t idx;
    char     line_buf[APP_LOG_LINE_BUF_SIZE];
    int      pos;

    if ((APP_LOG_LEVEL_NONE == level) || (level > g_app_log_level) || (NULL == p_data) || (0U == length))
    {
        return;
    }

    while (offset < length)
    {
        uint32_t const chunk = ((length - offset) > APP_LOG_HEX_BYTES_PER_LINE) ?
                               APP_LOG_HEX_BYTES_PER_LINE : (length - offset);

        pos = snprintf(line_buf,
                       sizeof(line_buf),
                       "%s[%04lu]:",
                       (NULL != p_prefix) ? p_prefix : "HEX",
                       (unsigned long) offset);

        if (pos < 0)
        {
            break;
        }

        for (idx = 0U; (idx < chunk) && ((uint32_t) pos < (sizeof(line_buf) - 4U)); idx++)
        {
            int const written = snprintf(&line_buf[pos],
                                         sizeof(line_buf) - (size_t) pos,
                                         " %02X",
                                         (unsigned int) p_data[offset + idx]);
            if (written <= 0)
            {
                break;
            }
            pos += written;
        }

        line_buf[sizeof(line_buf) - 1U] = '\0';
        App_Log_Write(level, p_tag, "%s", line_buf);
        offset += chunk;
    }
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static char const * app_log_level_tag(app_log_level_t level)
{
    switch (level)
    {
        case APP_LOG_LEVEL_ERROR: return "ERR";
        case APP_LOG_LEVEL_WARN:  return "WRN";
        case APP_LOG_LEVEL_INFO:  return "INF";
        case APP_LOG_LEVEL_DEBUG: return "DBG";
        default:                  return "---";
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup PLATFORM_APP_LOG)
 **********************************************************************************************************************/
