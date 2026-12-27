/*******************************************************************************************************************//**
 * @file r_rtc.h
 * @brief Public interface for the R_RTC external DS1307 I2C RTC driver on Renesas RA6M5 FSP.
 *
 * @details
 * Implements DS1307 (U13) timekeeping (2000..2099 in 24-hour BCD format), oscillator Clock-Halt (CH) control,
 * SQW/OUT configuration, 56-byte battery-backed NV SRAM access (0x08..0x3F), leap-year calendar validation,
 * and Unix timestamp conversion over Renesas FSP R_IIC_MASTER direct API.
 *
 * @req RRTC-CR-001, RRTC-CR-002, RRTC-CR-003
 **********************************************************************************************************************/

#ifndef R_RTC_H_
#define R_RTC_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bsp_api.h"
#include "hal_data.h"
#include "r_i2c_master_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_RTC R_RTC External DS1307 I2C RTC Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RRTC-CR-001] Direct FSP IIC Master instance/control/config binding (generated in hal_data.h). */
#ifndef R_RTC_I2C_INSTANCE
#define R_RTC_I2C_INSTANCE               (g_i2c_master)
#endif

#ifndef R_RTC_I2C_CTRL
#define R_RTC_I2C_CTRL                   (&g_i2c_master_ctrl)
#endif

#ifndef R_RTC_I2C_CFG
#define R_RTC_I2C_CFG                    (&g_i2c_master_cfg)
#endif

/** [RRTC-CR-001] DS1307 7-bit I2C slave address (U13 on Smart Relay v2, RTC_I2C_SCL/SDA). */
#define R_RTC_DS1307_I2C_ADDR            (0x68U)

/** [RRTC-CR-001] DS1307 register map addresses and NV SRAM geometry. */
#define R_RTC_REG_SECONDS                (0x00U)
#define R_RTC_REG_MINUTES                (0x01U)
#define R_RTC_REG_HOURS                  (0x02U)
#define R_RTC_REG_DAY_OF_WEEK            (0x03U)
#define R_RTC_REG_DATE                   (0x04U)
#define R_RTC_REG_MONTH                  (0x05U)
#define R_RTC_REG_YEAR                   (0x06U)
#define R_RTC_REG_CONTROL                (0x07U)
#define R_RTC_REG_RAM_START              (0x08U)
#define R_RTC_RAM_SIZE_BYTES             (56U)
#define R_RTC_TIME_REG_COUNT             (7U)

/** [RRTC-CR-001] Supported calendar year span and default blocking I2C transaction timeout (ms). */
#define R_RTC_YEAR_MIN                   (2000U)
#define R_RTC_YEAR_MAX                   (2099U)
#define R_RTC_DEFAULT_TIMEOUT_MS         (100U)

/** [RRTC-CR-002] Static zero-initializer for r_rtc_t driver instances prior to R_RTC_Init(). */
#define R_RTC_INSTANCE_INIT              {0}

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Status codes returned by R_RTC driver operations.
 * @req RRTC-CR-002
 */
typedef enum e_r_rtc_status
{
    R_RTC_STATUS_OK = 0,          /**< Operation completed successfully. */
    R_RTC_STATUS_INVALID_ARGUMENT,/**< NULL pointer, invalid date/time, or out-of-range offset/length. */
    R_RTC_STATUS_NOT_INITIALIZED, /**< Driver instance has not been initialized. */
    R_RTC_STATUS_TIMEOUT,         /**< I2C transaction timed out waiting for completion callback. */
    R_RTC_STATUS_I2C_ABORTED,     /**< I2C callback reported NACK, arbitration loss, or bus error. */
    R_RTC_STATUS_FSP_ERROR,       /**< Lower-layer FSP I2C API returned an error. */
    R_RTC_STATUS_INVALID_DATA     /**< Corrupt BCD nibble or out-of-range calendar fields read from DS1307. */
} r_rtc_status_t;

/**
 * @brief DS1307 SQW/OUT control register (0x07) output modes.
 * @req RRTC-CR-002
 */
typedef enum e_r_rtc_sqw_mode
{
    R_RTC_SQW_OFF_LOW   = 0x00U, /**< SQW disabled, output pin held LOW. */
    R_RTC_SQW_OFF_HIGH  = 0x80U, /**< SQW disabled, output pin held HIGH. */
    R_RTC_SQW_1HZ       = 0x10U, /**< 1 Hz square wave output. */
    R_RTC_SQW_4096HZ    = 0x11U, /**< 4.096 kHz square wave output. */
    R_RTC_SQW_8192HZ    = 0x12U, /**< 8.192 kHz square wave output. */
    R_RTC_SQW_32768HZ   = 0x13U  /**< 32.768 kHz square wave output. */
} r_rtc_sqw_mode_t;

/**
 * @brief Decoded calendar date and 24-hour time structure (2000..2099).
 * @req RRTC-CR-003
 */
typedef struct st_r_rtc_datetime
{
    uint16_t year;        /**< Full Gregorian year [2000..2099]. */
    uint8_t  month;       /**< Month of year [1..12]. */
    uint8_t  day;         /**< Day of month [1..days_in_month(year, month)]. */
    uint8_t  day_of_week; /**< Day of week [1..7] (1 = Sunday .. 7 = Saturday, DS1307 convention). */
    uint8_t  hour;        /**< Hour in 24-hour format [0..23]. */
    uint8_t  minute;      /**< Minute [0..59]. */
    uint8_t  second;      /**< Second [0..59]. */
} r_rtc_datetime_t;

/**
 * @brief Persistent control block for one DS1307 external RTC I2C instance.
 * @note  Zero-initialize with R_RTC_INSTANCE_INIT prior to calling R_RTC_Init().
 * @req RRTC-CR-003
 */
typedef struct st_r_rtc
{
    i2c_master_instance_t const * p_i2c;                      /**< Bound FSP I2C master instance reference. */
    i2c_master_callback_args_t    i2c_callback_memory;        /**< FSP runtime callback argument storage. */
    uint32_t                      timeout_ms;                 /**< Blocking I2C transaction timeout in ms. */
    fsp_err_t                     last_fsp_error;             /**< Most recent raw FSP error code. */
    volatile bool                 i2c_tx_done;                /**< Set by ISR on I2C_MASTER_EVENT_TX_COMPLETE. */
    volatile bool                 i2c_rx_done;                /**< Set by ISR on I2C_MASTER_EVENT_RX_COMPLETE. */
    volatile bool                 i2c_aborted;                /**< Set by ISR on I2C_MASTER_EVENT_ABORTED. */
    bool                          initialized;                /**< True when driver is initialized. */
    bool                          transport_opened_by_driver; /**< True if R_RTC_Init() opened the I2C peripheral. */
} r_rtc_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

/**
 * @brief Optional cooperative-service hook polled while the driver is blocked waiting for I2C completion.
 *
 * @details The driver ships a weak no-op default. An application may provide a strong definition (for example to
 * service the hardware watchdogs during the up-to-timeout_ms I2C wait) without changing the blocking API.
 */
void           R_RTC_WaitHook(void);

fsp_err_t      R_RTC_Init(r_rtc_t * const p_driver,
                          i2c_master_instance_t const * const p_i2c,
                          uint32_t timeout_ms);
fsp_err_t      R_RTC_Close(r_rtc_t * const p_driver);

r_rtc_status_t R_RTC_IsRunning(r_rtc_t * const p_driver, bool * const p_running);
r_rtc_status_t R_RTC_StartOscillator(r_rtc_t * const p_driver);
r_rtc_status_t R_RTC_StopOscillator(r_rtc_t * const p_driver);

r_rtc_status_t R_RTC_GetDateTime(r_rtc_t * const p_driver, r_rtc_datetime_t * const p_dt);
r_rtc_status_t R_RTC_SetDateTime(r_rtc_t * const p_driver, r_rtc_datetime_t const * const p_dt);
r_rtc_status_t R_RTC_SetSqwMode(r_rtc_t * const p_driver, r_rtc_sqw_mode_t mode);

r_rtc_status_t R_RTC_ReadRam(r_rtc_t * const p_driver,
                             uint8_t offset,
                             uint8_t * const p_data,
                             size_t length);
r_rtc_status_t R_RTC_WriteRam(r_rtc_t * const p_driver,
                              uint8_t offset,
                              uint8_t const * const p_data,
                              size_t length);

bool           R_RTC_ValidateDateTime(r_rtc_datetime_t const * const p_dt);
r_rtc_status_t R_RTC_DateTimeToUnix(r_rtc_datetime_t const * const p_dt, uint32_t * const p_unix_sec);
r_rtc_status_t R_RTC_UnixToDateTime(uint32_t unix_sec, r_rtc_datetime_t * const p_dt);
fsp_err_t      R_RTC_GetLastFspError(r_rtc_t const * const p_driver);

/*******************************************************************************************************************//**
 * @} (end defgroup R_RTC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_RTC_H_ */