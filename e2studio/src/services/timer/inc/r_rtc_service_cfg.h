/*******************************************************************************************************************//**
 * @file r_rtc_service_cfg.h
 * @brief Smart Relay v2 board configuration for the R_RTC_SVC DS1307 external RTC service.
 *
 * @details
 * Isolates the Renesas FSP I2C master instance (connected to U13 DS1307 via RTC_I2C_SCL / RTC_I2C_SDA with
 * R87/R88 pull-ups), transaction timeout, default fallback timestamp, SQW mode, and battery-backed RAM signature.
 *
 * @req RRTC-CR-019
 **********************************************************************************************************************/

#ifndef R_RTC_SERVICE_CFG_H_
#define R_RTC_SERVICE_CFG_H_

#include "hal_data.h"
#include "r_rtc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RRTC-CR-019] Dedicated FSP I2C master instance from hal_data.h (override via -D if named differently). */
#ifndef R_RTC_SVC_I2C_INSTANCE
#define R_RTC_SVC_I2C_INSTANCE           (g_i2c_master)
#endif

/** [RRTC-CR-019] I2C transaction timeout in milliseconds. */
#define R_RTC_SVC_TIMEOUT_MS             (R_RTC_DEFAULT_TIMEOUT_MS)

/** [RRTC-CR-019] Default SQW/OUT configuration applied during bring-up (not routed to MCU on Smart Relay v2). */
#define R_RTC_SVC_DEFAULT_SQW_MODE       (R_RTC_SQW_OFF_LOW)

/** [RRTC-CR-019] Fallback startup date/time loaded when CR2032 power loss or halted oscillator is detected. */
#define R_RTC_SVC_FALLBACK_YEAR          (2026U)
#define R_RTC_SVC_FALLBACK_MONTH         (1U)
#define R_RTC_SVC_FALLBACK_DAY           (1U)
#define R_RTC_SVC_FALLBACK_DOW           (5U)   /* 2026-01-01 = Thursday (Sun=1..Sat=7) */
#define R_RTC_SVC_FALLBACK_HOUR          (0U)
#define R_RTC_SVC_FALLBACK_MINUTE        (0U)
#define R_RTC_SVC_FALLBACK_SECOND        (0U)

/** [RRTC-CR-019] 4-byte magic signature reserved at DS1307 SRAM offset 0..3 to detect CR2032 power loss. */
#define R_RTC_SVC_MAGIC_BYTES            { 0x52U, 0x54U, 0x43U, 0x32U } /* "RTC2" */
#define R_RTC_SVC_MAGIC_SIZE             (4U)

/** [RRTC-CR-019] Available user NV SRAM capacity after the 4-byte service header (52 bytes: offsets 0..51). */
#define R_RTC_SVC_USER_NVRAM_SIZE        (R_RTC_RAM_SIZE_BYTES - R_RTC_SVC_MAGIC_SIZE)

/** [RRTC-CR-019] Minimum buffer size for ISO-8601 string "YYYY-MM-DD HH:MM:SS\0" (20 bytes). */
#define R_RTC_SVC_ISO_STR_MIN_SIZE       (20U)

#ifdef __cplusplus
}
#endif

#endif /* R_RTC_SERVICE_CFG_H_ */
