/*******************************************************************************************************************//**
 * @file r_rtc_service.h
 * @brief Public interface for the R_RTC_SVC external DS1307 RTC service layer.
 *
 * @details
 * Encapsulates the static r_rtc_t driver instance and FSP I2C binding, detects CR2032 power loss via oscillator
 * CH bit + battery-backed SRAM signature, manages 52-byte user NV SRAM safely past the reserved header, provides
 * Unix/ISO-8601 time helpers, and contains zero debug-print dependencies.
 *
 * @req RRTC-CR-019, RRTC-CR-020, RRTC-CR-021, RRTC-CR-022, RRTC-CR-023, RRTC-CR-024, RRTC-CR-025
 **********************************************************************************************************************/

#ifndef R_RTC_SERVICE_H_
#define R_RTC_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_rtc.h"
#include "r_rtc_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_RTC_SVC R_RTC External DS1307 Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

r_rtc_status_t R_RTC_SVC_Init(void);
fsp_err_t      R_RTC_SVC_Close(void);
bool           R_RTC_SVC_IsReady(void);
bool           R_RTC_SVC_IsTimeValid(void);
bool           R_RTC_SVC_WasPowerLost(void);

r_rtc_status_t R_RTC_SVC_GetDateTime(r_rtc_datetime_t * const p_dt);
r_rtc_status_t R_RTC_SVC_SetDateTime(r_rtc_datetime_t const * const p_dt);
r_rtc_status_t R_RTC_SVC_GetUnixTime(uint32_t * const p_unix_sec);
r_rtc_status_t R_RTC_SVC_SetUnixTime(uint32_t unix_sec);

r_rtc_status_t R_RTC_SVC_ReadNvRam(uint8_t user_offset, uint8_t * const p_data, size_t length);
r_rtc_status_t R_RTC_SVC_WriteNvRam(uint8_t user_offset, uint8_t const * const p_data, size_t length);
r_rtc_status_t R_RTC_SVC_FormatIso8601(r_rtc_datetime_t const * const p_dt,
                                       char * const p_buf,
                                       size_t buf_size);
fsp_err_t      R_RTC_SVC_GetLastFspError(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_RTC_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_RTC_SERVICE_H_ */
