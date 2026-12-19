/*******************************************************************************************************************//**
 * @file r_demo_rtc.c
 * @brief Standalone demo for driver 05: DS1307 RTC over IIC1 (R_RTC + R_RTC_SVC).
 *
 * @details
 *  - Initializes the DS1307 service and prints time-valid / power-lost flags.
 *  - If the chip was halted / battery was lost, writes a default date/time (R_DEMO_RTC_DEFAULT_* in r_app_config.h).
 *  - Reads/writes a 4-byte boot counter in the battery-backed NVRAM.
 *  - Polls the date/time every 200 ms and prints one ISO-8601 line per second plus the Unix timestamp.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include "r_app_config.h"
#include "r_demo.h"
#include "r_rtc_service.h"
#include "common_utils.h"

static void demo_rtc_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

void R_DEMO_Rtc_Run(void)
{
    r_rtc_status_t   status;
    r_rtc_datetime_t dt;
    r_rtc_datetime_t set_dt;
    r_rtc_datetime_t verify_dt;
    char             iso[R_RTC_SVC_ISO_STR_MIN_SIZE + 8U];
    uint32_t         unix_sec = 0U;
    uint8_t          nvram[4] = {0U, 0U, 0U, 0U};
    uint32_t         boot_count;
    uint8_t          prev_sec = 0xFFU;
    uint32_t         error_streak = 0U;

    APP_PRINT("[RTC] Initializing DS1307 on IIC1 (SDA=P511, SCL=P512, address 0x68)...\r\n");

    status = R_RTC_SVC_Init();
    if (R_RTC_STATUS_OK != status)
    {
        APP_PRINT("[RTC] R_RTC_SVC_Init failed: status=%d fsp=0x%X\r\n",
                  (int) status, (unsigned int) R_RTC_SVC_GetLastFspError());
        APP_PRINT("[RTC] Check DS1307 module on IIC1, 3.3 V, pull-ups and CR2032 coin cell. Halting.\r\n");
        demo_rtc_halt();
    }

    APP_PRINT("[RTC] Init OK: time_valid=%u power_lost=%u\r\n",
              (unsigned int) R_RTC_SVC_IsTimeValid(),
              (unsigned int) R_RTC_SVC_WasPowerLost());

    /* If the oscillator was halted or the backup battery was lost, program a known default time. */
    if ((!R_RTC_SVC_IsTimeValid()) || R_RTC_SVC_WasPowerLost())
    {
        set_dt.year        = (uint16_t) R_DEMO_RTC_DEFAULT_YEAR;
        set_dt.month       = (uint8_t) R_DEMO_RTC_DEFAULT_MONTH;
        set_dt.day         = (uint8_t) R_DEMO_RTC_DEFAULT_DAY;
        set_dt.day_of_week = (uint8_t) R_DEMO_RTC_DEFAULT_DOW;
        set_dt.hour        = (uint8_t) R_DEMO_RTC_DEFAULT_HOUR;
        set_dt.minute      = (uint8_t) R_DEMO_RTC_DEFAULT_MINUTE;
        set_dt.second      = (uint8_t) R_DEMO_RTC_DEFAULT_SECOND;

        status = R_RTC_SVC_SetDateTime(&set_dt);
        if (R_RTC_STATUS_OK == status)
        {
            APP_PRINT("[RTC] Clock was halted / power-lost -> wrote default time, status=OK\r\n");
        }
        else
        {
            APP_PRINT("[RTC] SetDateTime failed: status=%d fsp=0x%X\r\n",
                      (int) status, (unsigned int) R_RTC_SVC_GetLastFspError());
        }

        status = R_RTC_SVC_GetDateTime(&verify_dt);
        if (R_RTC_STATUS_OK == status)
        {
            char verify_iso[R_RTC_SVC_ISO_STR_MIN_SIZE + 8U];
            verify_iso[0] = '\0';
            (void) R_RTC_SVC_FormatIso8601(&verify_dt, verify_iso, sizeof(verify_iso));
            APP_PRINT("[RTC] Read-back time: %s\r\n", verify_iso);
        }
    }

    /* NVRAM boot counter (battery-backed, survives power cycles when CR2032 is fitted). */
    status = R_RTC_SVC_ReadNvRam(0U, nvram, sizeof(nvram));
    if (R_RTC_STATUS_OK == status)
    {
        boot_count = ((uint32_t) nvram[0]) |
                     ((uint32_t) nvram[1] << 8U) |
                     ((uint32_t) nvram[2] << 16U) |
                     ((uint32_t) nvram[3] << 24U);
        boot_count++;
        nvram[0] = (uint8_t) (boot_count & 0xFFU);
        nvram[1] = (uint8_t) ((boot_count >> 8U) & 0xFFU);
        nvram[2] = (uint8_t) ((boot_count >> 16U) & 0xFFU);
        nvram[3] = (uint8_t) ((boot_count >> 24U) & 0xFFU);
        status = R_RTC_SVC_WriteNvRam(0U, nvram, sizeof(nvram));
        APP_PRINT("[RTC] NVRAM boot counter = %u (write %s)\r\n",
                  (unsigned int) boot_count,
                  (R_RTC_STATUS_OK == status) ? "OK" : "FAILED");
    }
    else
    {
        APP_PRINT("[RTC] NVRAM read failed: status=%d fsp=0x%X\r\n",
                  (int) status, (unsigned int) R_RTC_SVC_GetLastFspError());
    }

    APP_PRINT("[RTC] Printing time once per second (ISO-8601 + Unix epoch)...\r\n");

    for (;;)
    {
        status = R_RTC_SVC_GetDateTime(&dt);
        if (R_RTC_STATUS_OK == status)
        {
            error_streak = 0U;
            if (dt.second != prev_sec)
            {
                prev_sec = dt.second;
                iso[0] = '\0';
                (void) R_RTC_SVC_FormatIso8601(&dt, iso, sizeof(iso));
                (void) R_RTC_DateTimeToUnix(&dt, &unix_sec);
                APP_PRINT("[RTC] %s  unix=%u  dow=%u\r\n",
                          iso,
                          (unsigned int) unix_sec,
                          (unsigned int) dt.day_of_week);
            }
        }
        else
        {
            error_streak++;
            if ((1U == error_streak) || (0U == (error_streak % 10U)))
            {
                APP_PRINT("[RTC] GetDateTime failed: status=%d fsp=0x%X\r\n",
                          (int) status, (unsigned int) R_RTC_SVC_GetLastFspError());
            }
        }

        R_BSP_SoftwareDelay(200U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
