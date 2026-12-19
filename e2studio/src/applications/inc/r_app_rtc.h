/*******************************************************************************************************************//**
 * @file r_app_rtc.h
 * @brief Public interface for the R_APP_RTC Smart Relay real-time clock and schedule controller.
 *
 * @details
 * Provides caller-paced periodic DS1307 polling decimation (default 1000 ms), single-tick second/minute change
 * edge flags, 4-slot daily HH:MM relay schedule alarm matching, consecutive I2C error health escalation
 * (READY / DEGRADED / FAULT), and explicit recovery without any debug-print or blocking-delay dependency.
 *
 * @req RRTC-CR-026, RRTC-CR-027, RRTC-CR-028, RRTC-CR-029, RRTC-CR-030, RRTC-CR-031
 **********************************************************************************************************************/

#ifndef R_APP_RTC_H_
#define R_APP_RTC_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_rtc_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_RTC R_APP_RTC Smart Relay Clock & Schedule Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RRTC-CR-026] Default DS1307 I2C polling cadence (ms) and consecutive fault threshold. */
#define R_APP_RTC_DEFAULT_POLL_PERIOD_MS      (1000U)
#define R_APP_RTC_DEFAULT_MAX_ERRORS          (3U)

/** [RRTC-CR-026] Number of daily HH:MM schedule alarm slots supported by R_APP_RTC. */
#define R_APP_RTC_SCHEDULE_SLOTS              (4U)

/** [RRTC-CR-026] Day-of-week bitmask covering all 7 days (bits 0..6 = Sun..Sat). */
#define R_APP_RTC_DOW_ALL_MASK                (0x7FU)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of R_APP_RTC.
 * @req RRTC-CR-026, RRTC-CR-027, RRTC-CR-030
 */
typedef enum e_r_app_rtc_state
{
    R_APP_RTC_STATE_UNINITIALIZED = 0U, /**< RTC service is closed. */
    R_APP_RTC_STATE_READY,              /**< Operational with zero consecutive I2C errors. */
    R_APP_RTC_STATE_DEGRADED,           /**< Experiencing transient I2C errors below threshold. */
    R_APP_RTC_STATE_FAULT               /**< Error threshold reached; polling halted until Recover(). */
} r_app_rtc_state_t;

/**
 * @brief Initialization configuration for R_APP_RTC (pass NULL for defaults).
 * @req RRTC-CR-026, RRTC-CR-027
 */
typedef struct st_r_app_rtc_cfg
{
    uint32_t poll_period_ms;         /**< Minimum interval between DS1307 I2C reads (must be > 0U). */
    uint8_t  max_consecutive_errors; /**< Consecutive error threshold for FAULT (must be > 0U). */
} r_app_rtc_cfg_t;

/**
 * @brief Daily schedule alarm slot entry (matched once per minute on minute_tick_edge).
 * @req RRTC-CR-026, RRTC-CR-029
 */
typedef struct st_r_app_rtc_schedule
{
    bool    enabled;   /**< True when schedule slot is active. */
    uint8_t dow_mask;  /**< Bitmask of active weekdays: bit 0=Sun .. bit 6=Sat (subset of 0x7FU). */
    uint8_t hour;      /**< Target hour [0..23]. */
    uint8_t minute;    /**< Target minute [0..59]. */
} r_app_rtc_schedule_t;

/**
 * @brief Cycle status reported by R_APP_Rtc_Process().
 * @req RRTC-CR-026, RRTC-CR-028, RRTC-CR-029
 */
typedef struct st_r_app_rtc_status
{
    r_app_rtc_state_t state;                /**< Current operational health state. */
    bool              updated_this_cycle;   /**< True if a DS1307 I2C read executed this tick. */
    bool              time_valid;           /**< True if RTC holds a valid synchronized timestamp. */
    bool              power_lost;           /**< True if CR2032 power loss was detected at boot. */
    bool              second_tick_edge;     /**< Single-tick pulse when second field changed. */
    bool              minute_tick_edge;     /**< Single-tick pulse when minute field changed. */
    uint8_t           alarm_triggered_mask; /**< Bitmask (bits 0..3) of schedule slots matched this tick. */
    r_rtc_datetime_t  datetime;             /**< Latest decoded calendar date and time. */
    uint32_t          unix_time;            /**< Latest 32-bit Unix epoch timestamp. */
    uint32_t          consecutive_errors;   /**< Current consecutive I2C error count. */
} r_app_rtc_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

r_rtc_status_t    R_APP_Rtc_Init(r_app_rtc_cfg_t const * const p_cfg);
fsp_err_t         R_APP_Rtc_Close(void);
r_rtc_status_t    R_APP_Rtc_Process(uint32_t elapsed_ms, r_app_rtc_status_t * const p_status);
r_rtc_status_t    R_APP_Rtc_Recover(void);
r_rtc_status_t    R_APP_Rtc_SyncDateTime(r_rtc_datetime_t const * const p_dt);
r_rtc_status_t    R_APP_Rtc_SyncUnix(uint32_t unix_sec);
r_rtc_status_t    R_APP_Rtc_ScheduleSet(uint8_t slot, r_app_rtc_schedule_t const * const p_schedule);
r_rtc_status_t    R_APP_Rtc_ScheduleClear(uint8_t slot);
r_app_rtc_state_t R_APP_Rtc_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_RTC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_RTC_H_ */
