/*******************************************************************************************************************//**
 * @file r_rtc_service.c
 * @brief Implementation of the R_RTC_SVC external DS1307 RTC service layer.
 *
 * @req RRTC-CR-019, RRTC-CR-020, RRTC-CR-021, RRTC-CR-022, RRTC-CR-023, RRTC-CR-024, RRTC-CR-025
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_rtc_service.h"

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void r_rtc_svc_write_2digits(char * const p_dst, uint8_t value);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static const uint8_t k_r_rtc_svc_magic[R_RTC_SVC_MAGIC_SIZE] = R_RTC_SVC_MAGIC_BYTES;

static r_rtc_t   g_r_rtc_svc_driver     = R_RTC_INSTANCE_INIT;
static bool      g_r_rtc_svc_opened     = false;
static bool      g_r_rtc_svc_time_valid = false;
static bool      g_r_rtc_svc_power_lost = false;
static fsp_err_t g_r_rtc_svc_last_fsp   = FSP_SUCCESS;

/*******************************************************************************************************************//**
 * @addtogroup R_RTC_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_RTC_SVC, probes DS1307 oscillator & CR2032 RAM signature, and configures SQW/OUT.
 *
 * @details
 * Atomic bring-up sequence:
 * 1. Opens R_RTC_Init() on &R_RTC_SVC_I2C_INSTANCE.
 * 2. Checks R_RTC_IsRunning(), reads the 4-byte SRAM magic signature, and reads current DateTime.
 * 3. If oscillator was halted, signature mismatched, or DateTime invalid: marks power_lost = true,
 *    time_valid = false, and loads fallback 2026-01-01 00:00:00 to start the 32.768 kHz oscillator.
 * 4. Sets R_RTC_SVC_DEFAULT_SQW_MODE.
 * Any I2C failure rolls back R_RTC_Close() cleanly leaving the service uninitialized.
 *
 * @req RRTC-CR-020, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_Init(void)
{
    fsp_err_t        fsp_err;
    r_rtc_status_t   status;
    bool             running    = false;
    bool             need_reset = false;
    uint8_t          ram_magic[R_RTC_SVC_MAGIC_SIZE];
    r_rtc_datetime_t dt;

    if (g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    fsp_err = R_RTC_Init(&g_r_rtc_svc_driver, &R_RTC_SVC_I2C_INSTANCE, R_RTC_SVC_TIMEOUT_MS);
    if (FSP_SUCCESS != fsp_err)
    {
        g_r_rtc_svc_last_fsp = fsp_err;
        return R_RTC_STATUS_FSP_ERROR;
    }

    /* [RRTC-CR-020] Check oscillator Clock-Halt status. */
    status = R_RTC_IsRunning(&g_r_rtc_svc_driver, &running);
    if (R_RTC_STATUS_OK != status)
    {
        g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);
        (void) R_RTC_Close(&g_r_rtc_svc_driver);
        return status;
    }

    /* [RRTC-CR-020] Check battery-backed SRAM signature for cold-boot / CR2032 replacement. */
    status = R_RTC_ReadRam(&g_r_rtc_svc_driver, 0U, ram_magic, R_RTC_SVC_MAGIC_SIZE);
    if (R_RTC_STATUS_OK != status)
    {
        g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);
        (void) R_RTC_Close(&g_r_rtc_svc_driver);
        return status;
    }

    if ((!running) || (0 != memcmp(ram_magic, k_r_rtc_svc_magic, R_RTC_SVC_MAGIC_SIZE)))
    {
        need_reset = true;
    }
    else
    {
        status = R_RTC_GetDateTime(&g_r_rtc_svc_driver, &dt);
        if (R_RTC_STATUS_INVALID_DATA == status)
        {
            need_reset = true;
        }
        else if (R_RTC_STATUS_OK != status)
        {
            g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);
            (void) R_RTC_Close(&g_r_rtc_svc_driver);
            return status;
        }
    }

    /* [RRTC-CR-020] On cold boot / battery loss, start oscillator with fallback time (time_valid remains false). */
    if (need_reset)
    {
        r_rtc_datetime_t const fallback =
        {
            .year        = R_RTC_SVC_FALLBACK_YEAR,
            .month       = R_RTC_SVC_FALLBACK_MONTH,
            .day         = R_RTC_SVC_FALLBACK_DAY,
            .day_of_week = R_RTC_SVC_FALLBACK_DOW,
            .hour        = R_RTC_SVC_FALLBACK_HOUR,
            .minute      = R_RTC_SVC_FALLBACK_MINUTE,
            .second      = R_RTC_SVC_FALLBACK_SECOND
        };

        status = R_RTC_SetDateTime(&g_r_rtc_svc_driver, &fallback);
        if (R_RTC_STATUS_OK != status)
        {
            g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);
            (void) R_RTC_Close(&g_r_rtc_svc_driver);
            return status;
        }

        g_r_rtc_svc_power_lost = true;
        g_r_rtc_svc_time_valid = false;
    }
    else
    {
        g_r_rtc_svc_power_lost = false;
        g_r_rtc_svc_time_valid = true;
    }

    /* [RRTC-CR-020] Apply deterministic SQW/OUT configuration. */
    status = R_RTC_SetSqwMode(&g_r_rtc_svc_driver, R_RTC_SVC_DEFAULT_SQW_MODE);
    if (R_RTC_STATUS_OK != status)
    {
        g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);
        (void) R_RTC_Close(&g_r_rtc_svc_driver);
        return status;
    }

    g_r_rtc_svc_last_fsp = FSP_SUCCESS;
    g_r_rtc_svc_opened   = true;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Closes R_RTC_SVC and underlying R_RTC I2C driver.
 * @req RRTC-CR-021
 **********************************************************************************************************************/
fsp_err_t R_RTC_SVC_Close(void)
{
    fsp_err_t err;

    if (!g_r_rtc_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err                    = R_RTC_Close(&g_r_rtc_svc_driver);
    g_r_rtc_svc_last_fsp   = err;
    g_r_rtc_svc_opened     = false;
    g_r_rtc_svc_time_valid = false;
    g_r_rtc_svc_power_lost = false;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_RTC_SVC is initialized.
 * @req RRTC-CR-020, RRTC-CR-021
 **********************************************************************************************************************/
bool R_RTC_SVC_IsReady(void)
{
    return g_r_rtc_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Returns true if DS1307 holds a valid synchronized date/time (battery intact or set via SetDateTime/Unix).
 * @req RRTC-CR-020, RRTC-CR-022
 **********************************************************************************************************************/
bool R_RTC_SVC_IsTimeValid(void)
{
    return g_r_rtc_svc_opened && g_r_rtc_svc_time_valid;
}

/*******************************************************************************************************************//**
 * @brief Returns true if oscillator halt or CR2032 battery loss was detected during R_RTC_SVC_Init().
 * @req RRTC-CR-020
 **********************************************************************************************************************/
bool R_RTC_SVC_WasPowerLost(void)
{
    return g_r_rtc_svc_opened && g_r_rtc_svc_power_lost;
}

/*******************************************************************************************************************//**
 * @brief Reads current calendar date and time from DS1307 through the service boundary.
 * @req RRTC-CR-022, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_GetDateTime(r_rtc_datetime_t * const p_dt)
{
    r_rtc_status_t status;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_dt)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status               = R_RTC_GetDateTime(&g_r_rtc_svc_driver, p_dt);
    g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Sets DS1307 date/time, stamps the 4-byte battery-backed magic signature, and marks time_valid = true.
 * @req RRTC-CR-022, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_SetDateTime(r_rtc_datetime_t const * const p_dt)
{
    r_rtc_status_t status;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_dt)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status               = R_RTC_SetDateTime(&g_r_rtc_svc_driver, p_dt);
    g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);

    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    /* [RRTC-CR-022] Commit battery-backed signature in SRAM 0..3 confirming valid sync. */
    status               = R_RTC_WriteRam(&g_r_rtc_svc_driver, 0U, k_r_rtc_svc_magic, R_RTC_SVC_MAGIC_SIZE);
    g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);

    if (R_RTC_STATUS_OK == status)
    {
        g_r_rtc_svc_time_valid = true;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Reads current DS1307 time as a 32-bit Unix epoch timestamp.
 * @req RRTC-CR-022, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_GetUnixTime(uint32_t * const p_unix_sec)
{
    r_rtc_status_t   status;
    r_rtc_datetime_t dt;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_unix_sec)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status = R_RTC_SVC_GetDateTime(&dt);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    return R_RTC_DateTimeToUnix(&dt, p_unix_sec);
}

/*******************************************************************************************************************//**
 * @brief Synchronizes DS1307 from a 32-bit Unix epoch timestamp (e.g., from Wi-Fi NTP or USB/RS485 host).
 * @req RRTC-CR-022, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_SetUnixTime(uint32_t unix_sec)
{
    r_rtc_status_t   status;
    r_rtc_datetime_t dt;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    status = R_RTC_UnixToDateTime(unix_sec, &dt);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    return R_RTC_SVC_SetDateTime(&dt);
}

/*******************************************************************************************************************//**
 * @brief Reads from the 52-byte user NV SRAM region (physically mapped past the 4-byte reserved header).
 * @req RRTC-CR-023, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_ReadNvRam(uint8_t user_offset, uint8_t * const p_data, size_t length)
{
    r_rtc_status_t status;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if ((NULL == p_data) ||
        (0U == length) ||
        ((size_t) user_offset >= R_RTC_SVC_USER_NVRAM_SIZE) ||
        (length > (R_RTC_SVC_USER_NVRAM_SIZE - (size_t) user_offset)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status               = R_RTC_ReadRam(&g_r_rtc_svc_driver,
                                         (uint8_t) (R_RTC_SVC_MAGIC_SIZE + user_offset),
                                         p_data,
                                         length);
    g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Writes into the 52-byte user NV SRAM region (physically mapped past the 4-byte reserved header).
 * @req RRTC-CR-023, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_WriteNvRam(uint8_t user_offset, uint8_t const * const p_data, size_t length)
{
    r_rtc_status_t status;

    if (!g_r_rtc_svc_opened)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if ((NULL == p_data) ||
        (0U == length) ||
        ((size_t) user_offset >= R_RTC_SVC_USER_NVRAM_SIZE) ||
        (length > (R_RTC_SVC_USER_NVRAM_SIZE - (size_t) user_offset)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status               = R_RTC_WriteRam(&g_r_rtc_svc_driver,
                                          (uint8_t) (R_RTC_SVC_MAGIC_SIZE + user_offset),
                                          p_data,
                                          length);
    g_r_rtc_svc_last_fsp = R_RTC_GetLastFspError(&g_r_rtc_svc_driver);

    return status;
}

/*******************************************************************************************************************//**
 * @brief Formats a validated date/time into "YYYY-MM-DD HH:MM:SS" without stdio/snprintf overhead.
 * @req RRTC-CR-024, RRTC-CR-025
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SVC_FormatIso8601(r_rtc_datetime_t const * const p_dt,
                                       char * const p_buf,
                                       size_t buf_size)
{
    if ((NULL == p_dt) || (NULL == p_buf) || (buf_size < R_RTC_SVC_ISO_STR_MIN_SIZE) ||
        (!R_RTC_ValidateDateTime(p_dt)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    r_rtc_svc_write_2digits(&p_buf[0], (uint8_t) (p_dt->year / 100U));
    r_rtc_svc_write_2digits(&p_buf[2], (uint8_t) (p_dt->year % 100U));
    p_buf[4] = '-';
    r_rtc_svc_write_2digits(&p_buf[5], p_dt->month);
    p_buf[7] = '-';
    r_rtc_svc_write_2digits(&p_buf[8], p_dt->day);
    p_buf[10] = ' ';
    r_rtc_svc_write_2digits(&p_buf[11], p_dt->hour);
    p_buf[13] = ':';
    r_rtc_svc_write_2digits(&p_buf[14], p_dt->minute);
    p_buf[16] = ':';
    r_rtc_svc_write_2digits(&p_buf[17], p_dt->second);
    p_buf[19] = '\0';

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Returns the most recent raw FSP error captured by R_RTC_SVC.
 * @req RRTC-CR-025
 **********************************************************************************************************************/
fsp_err_t R_RTC_SVC_GetLastFspError(void)
{
    return g_r_rtc_svc_last_fsp;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_rtc_svc_write_2digits(char * const p_dst, uint8_t value)
{
    p_dst[0] = (char) ('0' + (value / 10U));
    p_dst[1] = (char) ('0' + (value % 10U));
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RTC_SVC)
 **********************************************************************************************************************/
