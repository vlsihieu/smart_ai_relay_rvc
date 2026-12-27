/*******************************************************************************************************************//**
 * @file r_rtc.c
 * @brief Implementation of the R_RTC external DS1307 I2C RTC driver on Renesas RA6M5 FSP.
 *
 * @req RRTC-CR-004, RRTC-CR-005, RRTC-CR-006, RRTC-CR-007, RRTC-CR-008, RRTC-CR-009, RRTC-CR-010,
 *      RRTC-CR-011, RRTC-CR-012, RRTC-CR-013, RRTC-CR-014, RRTC-CR-015, RRTC-CR-016, RRTC-CR-017, RRTC-CR-018
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <string.h>
#include "r_rtc.h"

/***********************************************************************************************************************
 * Weak hook default
 **********************************************************************************************************************/

#if defined(__GNUC__)
__attribute__((weak))
#endif
void R_RTC_WaitHook(void)
{
    /* Default no-op; the application may override this hook. */
}

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RRTC-CR-007, RRTC-CR-010] DS1307 register bit masks. */
#define R_RTC_CH_BIT_MASK               (0x80U)
#define R_RTC_SEC_BCD_MASK              (0x7FU)
#define R_RTC_MIN_BCD_MASK              (0x7FU)
#define R_RTC_HOUR_12H_MODE_MASK        (0x40U)
#define R_RTC_HOUR_PM_MASK              (0x20U)
#define R_RTC_HOUR_12H_BCD_MASK         (0x1FU)
#define R_RTC_HOUR_24H_BCD_MASK         (0x3FU)
#define R_RTC_DOW_BCD_MASK              (0x07U)
#define R_RTC_DATE_BCD_MASK             (0x3FU)
#define R_RTC_MONTH_BCD_MASK            (0x1FU)

/** [RRTC-CR-016] Unix epoch constants (2000-01-01 00:00:00 UTC = 946684800, 2099-12-31 23:59:59 UTC = 4102444799). */
#define R_RTC_UNIX_2000_01_01           (946684800UL)
#define R_RTC_UNIX_2099_12_31_END       (4102444799UL)
#define R_RTC_SECONDS_PER_DAY           (86400UL)
#define R_RTC_SECONDS_PER_HOUR          (3600UL)
#define R_RTC_SECONDS_PER_MINUTE        (60UL)

/** [RRTC-CR-015] I2C completion polling step and conversion from millisecond timeout budget. */
#define R_RTC_POLL_STEP_US              (100U)
#define R_RTC_POLL_STEPS_PER_MS         (10U)

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static bool           r_rtc_bcd_to_bin(uint8_t bcd, uint8_t * const p_bin);
static uint8_t        r_rtc_bin_to_bcd(uint8_t bin);
static bool           r_rtc_is_leap_year(uint16_t year);
static uint8_t        r_rtc_days_in_month(uint16_t year, uint8_t month);
static uint32_t       r_rtc_timeout_to_budget(uint32_t timeout_ms);
static r_rtc_status_t r_rtc_i2c_wait(r_rtc_t * const p_driver,
                                     bool is_tx,
                                     uint32_t * const p_budget_100us);
static r_rtc_status_t r_rtc_i2c_write(r_rtc_t * const p_driver,
                                      uint8_t const * const p_data,
                                      uint32_t length,
                                      bool restart,
                                      uint32_t * const p_budget_100us);
static r_rtc_status_t r_rtc_i2c_read(r_rtc_t * const p_driver,
                                     uint8_t * const p_data,
                                     uint32_t length,
                                     uint32_t * const p_budget_100us);
static r_rtc_status_t r_rtc_reg_read(r_rtc_t * const p_driver,
                                     uint8_t reg_addr,
                                     uint8_t * const p_data,
                                     uint32_t length);
static r_rtc_status_t r_rtc_reg_write(r_rtc_t * const p_driver,
                                      uint8_t reg_addr,
                                      uint8_t const * const p_data,
                                      uint32_t length);
static void           r_rtc_i2c_callback(i2c_master_callback_args_t * p_args);

/*******************************************************************************************************************//**
 * @addtogroup R_RTC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_RTC DS1307 driver directly via R_IIC_MASTER_* API with atomic rollback on error.
 *
 * @req RRTC-CR-004, RRTC-CR-005
 *
 * @pre  p_driver is zero-initialized with R_RTC_INSTANCE_INIT prior to first call.
 * @post On FSP_SUCCESS: p_driver->initialized == true, callback installed, slave address configured to 0x68.
 * @post On failure: p_driver->initialized == false, owned I2C transport rolled back via R_IIC_MASTER_Close().
 **********************************************************************************************************************/
fsp_err_t R_RTC_Init(r_rtc_t * const p_driver,
                     i2c_master_instance_t const * const p_i2c,
                     uint32_t timeout_ms)
{
    fsp_err_t err;

    /* [RRTC-CR-004] Validate driver handle. */
    if (NULL == p_driver)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RRTC-CR-004] Prevent double initialization. */
    if (p_driver->initialized)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RRTC-CR-004] This driver drives the bus through the R_RTC_I2C_CTRL/CFG macros (= g_i2c_master), so
     * reject any other instance loudly instead of silently opening the wrong bus. */
    if ((NULL != p_i2c) &&
        ((&R_RTC_I2C_INSTANCE != p_i2c) || (NULL == p_i2c->p_api) || (NULL == p_i2c->p_ctrl) || (NULL == p_i2c->p_cfg)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    memset(p_driver, 0, sizeof(*p_driver));
    p_driver->timeout_ms     = (0U == timeout_ms) ? R_RTC_DEFAULT_TIMEOUT_MS : timeout_ms;
    p_driver->p_i2c          = (NULL != p_i2c) ? p_i2c : &R_RTC_I2C_INSTANCE;
    p_driver->last_fsp_error = FSP_SUCCESS;

    /* [RRTC-CR-005] Open I2C master transport directly and record ownership for R_RTC_Close(). */
    err = R_IIC_MASTER_Open(R_RTC_I2C_CTRL, R_RTC_I2C_CFG);

    if (FSP_SUCCESS == err)
    {
        p_driver->transport_opened_by_driver = true;
    }
    else
    {
        /* Never hijack an I2C instance already owned by another driver/service (e.g., ALREADY_OPEN):
         * taking over its callback and slave address would corrupt the other owner's transactions. */
        p_driver->last_fsp_error = err;
        p_driver->transport_opened_by_driver = false;
        p_driver->p_i2c                      = NULL;
        return err;
    }

    /* [RRTC-CR-005] Configure 7-bit DS1307 slave address (0x68). */
    err = R_IIC_MASTER_SlaveAddressSet(R_RTC_I2C_CTRL,
                                       R_RTC_DS1307_I2C_ADDR,
                                       I2C_MASTER_ADDR_MODE_7BIT);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;
        if (p_driver->transport_opened_by_driver)
        {
            (void) R_IIC_MASTER_Close(R_RTC_I2C_CTRL);
        }
        p_driver->transport_opened_by_driver = false;
        p_driver->p_i2c                      = NULL;
        return err;
    }

    /* [RRTC-CR-005] Register interrupt callback with p_driver context. */
    err = R_IIC_MASTER_CallbackSet(R_RTC_I2C_CTRL,
                                   r_rtc_i2c_callback,
                                   p_driver,
                                   &p_driver->i2c_callback_memory);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;
        if (p_driver->transport_opened_by_driver)
        {
            (void) R_IIC_MASTER_Close(R_RTC_I2C_CTRL);
        }
        p_driver->transport_opened_by_driver = false;
        p_driver->p_i2c                      = NULL;
        return err;
    }

    p_driver->initialized = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the R_RTC driver and closes the I2C transport only if opened by R_RTC_Init().
 * @req RRTC-CR-006
 **********************************************************************************************************************/
fsp_err_t R_RTC_Close(r_rtc_t * const p_driver)
{
    fsp_err_t err = FSP_SUCCESS;

    if (NULL == p_driver)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (p_driver->initialized && p_driver->transport_opened_by_driver)
    {
        err = R_IIC_MASTER_Close(R_RTC_I2C_CTRL);
    }

    p_driver->initialized                = false;
    p_driver->transport_opened_by_driver = false;
    p_driver->p_i2c                      = NULL;
    p_driver->timeout_ms                 = 0U;
    p_driver->i2c_tx_done                = false;
    p_driver->i2c_rx_done                = false;
    p_driver->i2c_aborted                = false;
    p_driver->last_fsp_error             = err;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Checks DS1307 Clock-Halt (CH, reg 0x00 bit 7): returns *p_running == true when CH == 0.
 * @req RRTC-CR-007
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_IsRunning(r_rtc_t * const p_driver, bool * const p_running)
{
    r_rtc_status_t status;
    uint8_t        sec_reg = 0U;

    if ((NULL == p_driver) || (NULL == p_running))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    status = r_rtc_reg_read(p_driver, R_RTC_REG_SECONDS, &sec_reg, 1U);

    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    *p_running = (0U == (sec_reg & R_RTC_CH_BIT_MASK));

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Clears DS1307 Clock-Halt bit (CH = 0) while preserving current seconds register value.
 * @req RRTC-CR-007
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_StartOscillator(r_rtc_t * const p_driver)
{
    r_rtc_status_t status;
    uint8_t        sec_reg = 0U;

    if (NULL == p_driver)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    status = r_rtc_reg_read(p_driver, R_RTC_REG_SECONDS, &sec_reg, 1U);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    sec_reg = (uint8_t) (sec_reg & (uint8_t) (~R_RTC_CH_BIT_MASK));

    return r_rtc_reg_write(p_driver, R_RTC_REG_SECONDS, &sec_reg, 1U);
}

/*******************************************************************************************************************//**
 * @brief Sets DS1307 Clock-Halt bit (CH = 1) while preserving current seconds register value.
 * @req RRTC-CR-007
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_StopOscillator(r_rtc_t * const p_driver)
{
    r_rtc_status_t status;
    uint8_t        sec_reg = 0U;

    if (NULL == p_driver)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    status = r_rtc_reg_read(p_driver, R_RTC_REG_SECONDS, &sec_reg, 1U);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    sec_reg = (uint8_t) (sec_reg | R_RTC_CH_BIT_MASK);

    return r_rtc_reg_write(p_driver, R_RTC_REG_SECONDS, &sec_reg, 1U);
}

/*******************************************************************************************************************//**
 * @brief Atomically reads all 7 DS1307 timekeeping registers (0x00..0x06), decodes BCD, and validates calendar fields.
 * @req RRTC-CR-008, RRTC-CR-010, RRTC-CR-014
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_GetDateTime(r_rtc_t * const p_driver, r_rtc_datetime_t * const p_dt)
{
    r_rtc_status_t   status;
    uint8_t          raw[R_RTC_TIME_REG_COUNT];
    uint8_t          sec_bin;
    uint8_t          min_bin;
    uint8_t          hour_bin;
    uint8_t          dow_bin;
    uint8_t          day_bin;
    uint8_t          month_bin;
    uint8_t          year_bin;
    r_rtc_datetime_t decoded;

    if ((NULL == p_driver) || (NULL == p_dt))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    /* [RRTC-CR-008] Burst read registers 0x00..0x06 in a single coherent I2C transaction. */
    status = r_rtc_reg_read(p_driver, R_RTC_REG_SECONDS, raw, R_RTC_TIME_REG_COUNT);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    /* [RRTC-CR-010] Strict BCD decoding (rejects corrupt nibbles > 9). */
    if ((!r_rtc_bcd_to_bin((uint8_t) (raw[0] & R_RTC_SEC_BCD_MASK), &sec_bin)) ||
        (!r_rtc_bcd_to_bin((uint8_t) (raw[1] & R_RTC_MIN_BCD_MASK), &min_bin)) ||
        (!r_rtc_bcd_to_bin((uint8_t) (raw[3] & R_RTC_DOW_BCD_MASK), &dow_bin)) ||
        (!r_rtc_bcd_to_bin((uint8_t) (raw[4] & R_RTC_DATE_BCD_MASK), &day_bin)) ||
        (!r_rtc_bcd_to_bin((uint8_t) (raw[5] & R_RTC_MONTH_BCD_MASK), &month_bin)) ||
        (!r_rtc_bcd_to_bin(raw[6], &year_bin)))
    {
        return R_RTC_STATUS_INVALID_DATA;
    }

    /* Decode hour in either 12-hour or 24-hour DS1307 mode into canonical 24-hour [0..23]. */
    if (0U != (raw[2] & R_RTC_HOUR_12H_MODE_MASK))
    {
        if (!r_rtc_bcd_to_bin((uint8_t) (raw[2] & R_RTC_HOUR_12H_BCD_MASK), &hour_bin))
        {
            return R_RTC_STATUS_INVALID_DATA;
        }

        if ((0U == hour_bin) || (hour_bin > 12U))
        {
            return R_RTC_STATUS_INVALID_DATA;
        }

        if (0U != (raw[2] & R_RTC_HOUR_PM_MASK))
        {
            hour_bin = (12U == hour_bin) ? 12U : (uint8_t) (hour_bin + 12U);
        }
        else
        {
            hour_bin = (12U == hour_bin) ? 0U : hour_bin;
        }
    }
    else
    {
        if (!r_rtc_bcd_to_bin((uint8_t) (raw[2] & R_RTC_HOUR_24H_BCD_MASK), &hour_bin))
        {
            return R_RTC_STATUS_INVALID_DATA;
        }
    }

    decoded.year        = (uint16_t) (R_RTC_YEAR_MIN + (uint16_t) year_bin);
    decoded.month       = month_bin;
    decoded.day         = day_bin;
    decoded.day_of_week = dow_bin;
    decoded.hour        = hour_bin;
    decoded.minute      = min_bin;
    decoded.second      = sec_bin;

    /* [RRTC-CR-014] Validate decoded calendar bounds (including leap-year day count). */
    if (!R_RTC_ValidateDateTime(&decoded))
    {
        return R_RTC_STATUS_INVALID_DATA;
    }

    *p_dt = decoded;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Validates calendar date/time, encodes to 24-hour BCD with CH = 0, and burst-writes registers 0x00..0x06.
 * @req RRTC-CR-009, RRTC-CR-010, RRTC-CR-014
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SetDateTime(r_rtc_t * const p_driver, r_rtc_datetime_t const * const p_dt)
{
    uint8_t raw[R_RTC_TIME_REG_COUNT];

    if ((NULL == p_driver) || (NULL == p_dt) || (!R_RTC_ValidateDateTime(p_dt)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    /* [RRTC-CR-009] Encode BCD in 24-hour mode (bit 6 = 0) with CH = 0 (oscillator enabled). */
    raw[0] = (uint8_t) (r_rtc_bin_to_bcd(p_dt->second) & R_RTC_SEC_BCD_MASK);
    raw[1] = r_rtc_bin_to_bcd(p_dt->minute);
    raw[2] = (uint8_t) (r_rtc_bin_to_bcd(p_dt->hour) & R_RTC_HOUR_24H_BCD_MASK);
    raw[3] = r_rtc_bin_to_bcd(p_dt->day_of_week);
    raw[4] = r_rtc_bin_to_bcd(p_dt->day);
    raw[5] = r_rtc_bin_to_bcd(p_dt->month);
    raw[6] = r_rtc_bin_to_bcd((uint8_t) (p_dt->year - R_RTC_YEAR_MIN));

    return r_rtc_reg_write(p_driver, R_RTC_REG_SECONDS, raw, R_RTC_TIME_REG_COUNT);
}

/*******************************************************************************************************************//**
 * @brief Programs the DS1307 SQW/OUT control register (0x07).
 * @req RRTC-CR-011
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_SetSqwMode(r_rtc_t * const p_driver, r_rtc_sqw_mode_t mode)
{
    uint8_t ctrl_val;

    if (NULL == p_driver)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    switch (mode)
    {
        case R_RTC_SQW_OFF_LOW:
        case R_RTC_SQW_OFF_HIGH:
        case R_RTC_SQW_1HZ:
        case R_RTC_SQW_4096HZ:
        case R_RTC_SQW_8192HZ:
        case R_RTC_SQW_32768HZ:
            ctrl_val = (uint8_t) mode;
            break;

        default:
            return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    return r_rtc_reg_write(p_driver, R_RTC_REG_CONTROL, &ctrl_val, 1U);
}

/*******************************************************************************************************************//**
 * @brief Reads up to 56 bytes from DS1307 battery-backed NV SRAM (registers 0x08..0x3F).
 * @req RRTC-CR-012
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_ReadRam(r_rtc_t * const p_driver,
                             uint8_t offset,
                             uint8_t * const p_data,
                             size_t length)
{
    if ((NULL == p_driver) ||
        (NULL == p_data) ||
        (0U == length) ||
        ((size_t) offset >= R_RTC_RAM_SIZE_BYTES) ||
        (length > (R_RTC_RAM_SIZE_BYTES - (size_t) offset)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    return r_rtc_reg_read(p_driver,
                          (uint8_t) (R_RTC_REG_RAM_START + offset),
                          p_data,
                          (uint32_t) length);
}

/*******************************************************************************************************************//**
 * @brief Writes up to 56 bytes into DS1307 battery-backed NV SRAM (registers 0x08..0x3F).
 * @req RRTC-CR-012
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_WriteRam(r_rtc_t * const p_driver,
                              uint8_t offset,
                              uint8_t const * const p_data,
                              size_t length)
{
    if ((NULL == p_driver) ||
        (NULL == p_data) ||
        (0U == length) ||
        ((size_t) offset >= R_RTC_RAM_SIZE_BYTES) ||
        (length > (R_RTC_RAM_SIZE_BYTES - (size_t) offset)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    return r_rtc_reg_write(p_driver,
                           (uint8_t) (R_RTC_REG_RAM_START + offset),
                           p_data,
                           (uint32_t) length);
}

/*******************************************************************************************************************//**
 * @brief Validates calendar date and time fields including leap-year February day counts (2000..2099).
 * @req RRTC-CR-014
 **********************************************************************************************************************/
bool R_RTC_ValidateDateTime(r_rtc_datetime_t const * const p_dt)
{
    uint8_t max_day;

    if (NULL == p_dt)
    {
        return false;
    }

    if ((p_dt->year < R_RTC_YEAR_MIN) || (p_dt->year > R_RTC_YEAR_MAX) ||
        (p_dt->month < 1U) || (p_dt->month > 12U) ||
        (p_dt->day_of_week < 1U) || (p_dt->day_of_week > 7U) ||
        (p_dt->hour > 23U) || (p_dt->minute > 59U) || (p_dt->second > 59U))
    {
        return false;
    }

    max_day = r_rtc_days_in_month(p_dt->year, p_dt->month);

    return ((p_dt->day >= 1U) && (p_dt->day <= max_day));
}

/*******************************************************************************************************************//**
 * @brief Converts a validated calendar date/time (2000..2099 UTC) to a 32-bit Unix epoch timestamp.
 * @req RRTC-CR-016
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_DateTimeToUnix(r_rtc_datetime_t const * const p_dt, uint32_t * const p_unix_sec)
{
    uint32_t days = 0U;
    uint16_t yr;
    uint8_t  mo;

    if ((NULL == p_dt) || (NULL == p_unix_sec) || (!R_RTC_ValidateDateTime(p_dt)))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    for (yr = R_RTC_YEAR_MIN; yr < p_dt->year; yr++)
    {
        days += r_rtc_is_leap_year(yr) ? 366UL : 365UL;
    }

    for (mo = 1U; mo < p_dt->month; mo++)
    {
        days += (uint32_t) r_rtc_days_in_month(p_dt->year, mo);
    }

    days += (uint32_t) (p_dt->day - 1U);

    *p_unix_sec = R_RTC_UNIX_2000_01_01 +
                  (days * R_RTC_SECONDS_PER_DAY) +
                  ((uint32_t) p_dt->hour * R_RTC_SECONDS_PER_HOUR) +
                  ((uint32_t) p_dt->minute * R_RTC_SECONDS_PER_MINUTE) +
                  (uint32_t) p_dt->second;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Converts a 32-bit Unix timestamp in [2000-01-01 .. 2099-12-31] to calendar date/time with exact day_of_week.
 * @req RRTC-CR-016
 **********************************************************************************************************************/
r_rtc_status_t R_RTC_UnixToDateTime(uint32_t unix_sec, r_rtc_datetime_t * const p_dt)
{
    uint32_t rel_sec;
    uint32_t total_days;
    uint32_t rem_sec;
    uint16_t yr = R_RTC_YEAR_MIN;
    uint8_t  mo = 1U;

    if ((NULL == p_dt) ||
        (unix_sec < R_RTC_UNIX_2000_01_01) ||
        (unix_sec > R_RTC_UNIX_2099_12_31_END))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    rel_sec    = unix_sec - R_RTC_UNIX_2000_01_01;
    total_days = rel_sec / R_RTC_SECONDS_PER_DAY;
    rem_sec    = rel_sec % R_RTC_SECONDS_PER_DAY;

    /* 2000-01-01 was Saturday (DS1307 day_of_week = 7: Sun=1..Sat=7). */
    p_dt->day_of_week = (uint8_t) (((total_days + 6UL) % 7UL) + 1UL);

    while (true)
    {
        uint32_t const yr_days = r_rtc_is_leap_year(yr) ? 366UL : 365UL;
        if (total_days < yr_days)
        {
            break;
        }
        total_days -= yr_days;
        yr++;
    }

    while (mo <= 12U)
    {
        uint32_t const mo_days = (uint32_t) r_rtc_days_in_month(yr, mo);
        if (total_days < mo_days)
        {
            break;
        }
        total_days -= mo_days;
        mo++;
    }

    p_dt->year   = yr;
    p_dt->month  = mo;
    p_dt->day    = (uint8_t) (total_days + 1UL);
    p_dt->hour   = (uint8_t) (rem_sec / R_RTC_SECONDS_PER_HOUR);
    rem_sec     %= R_RTC_SECONDS_PER_HOUR;
    p_dt->minute = (uint8_t) (rem_sec / R_RTC_SECONDS_PER_MINUTE);
    p_dt->second = (uint8_t) (rem_sec % R_RTC_SECONDS_PER_MINUTE);

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Returns the most recent raw FSP error captured by a transport operation.
 * @req RRTC-CR-018
 **********************************************************************************************************************/
fsp_err_t R_RTC_GetLastFspError(r_rtc_t const * const p_driver)
{
    return (NULL != p_driver) ? p_driver->last_fsp_error : FSP_ERR_INVALID_ARGUMENT;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Converts a packed BCD byte to binary after validating both nibbles are in [0..9].
 * @req RRTC-CR-010
 **********************************************************************************************************************/
static bool r_rtc_bcd_to_bin(uint8_t bcd, uint8_t * const p_bin)
{
    uint8_t const hi = (uint8_t) ((bcd >> 4U) & 0x0FU);
    uint8_t const lo = (uint8_t) (bcd & 0x0FU);

    if ((NULL == p_bin) || (hi > 9U) || (lo > 9U))
    {
        return false;
    }

    *p_bin = (uint8_t) ((hi * 10U) + lo);
    return true;
}

/*******************************************************************************************************************//**
 * @brief Converts a binary value [0..99] to packed BCD.
 * @req RRTC-CR-010
 **********************************************************************************************************************/
static uint8_t r_rtc_bin_to_bcd(uint8_t bin)
{
    return (uint8_t) ((((bin / 10U) & 0x0FU) << 4U) | ((bin % 10U) & 0x0FU));
}

/*******************************************************************************************************************//**
 * @brief Returns true if year is a Gregorian leap year.
 * @req RRTC-CR-014, RRTC-CR-016
 **********************************************************************************************************************/
static bool r_rtc_is_leap_year(uint16_t year)
{
    return (((0U == (year % 4U)) && (0U != (year % 100U))) || (0U == (year % 400U)));
}

/*******************************************************************************************************************//**
 * @brief Returns the number of days in month [1..12] for the given Gregorian year.
 * @req RRTC-CR-014, RRTC-CR-016
 **********************************************************************************************************************/
static uint8_t r_rtc_days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t k_days[12] = { 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U };

    if ((month < 1U) || (month > 12U))
    {
        return 0U;
    }

    if ((2U == month) && r_rtc_is_leap_year(year))
    {
        return 29U;
    }

    return k_days[month - 1U];
}

/*******************************************************************************************************************//**
 * @brief Performs a blocking I2C master write bounded by p_driver->timeout_ms via direct R_IIC_MASTER_Write().
 * @req RRTC-CR-013, RRTC-CR-015
 **********************************************************************************************************************/
static uint32_t r_rtc_timeout_to_budget(uint32_t timeout_ms)
{
    if (timeout_ms > (UINT32_MAX / R_RTC_POLL_STEPS_PER_MS))
    {
        return UINT32_MAX;
    }

    return timeout_ms * R_RTC_POLL_STEPS_PER_MS;
}

/*******************************************************************************************************************//**
 * @brief Polls the active I2C transfer completion flags until done, aborted, or the shared 100 us budget runs out.
 * @req RRTC-CR-013, RRTC-CR-015
 **********************************************************************************************************************/
static r_rtc_status_t r_rtc_i2c_wait(r_rtc_t * const p_driver,
                                     bool is_tx,
                                     uint32_t * const p_budget_100us)
{
    while ((*p_budget_100us) > 0U)
    {
        if (is_tx ? p_driver->i2c_tx_done : p_driver->i2c_rx_done)
        {
            return R_RTC_STATUS_OK;
        }

        if (p_driver->i2c_aborted)
        {
            p_driver->last_fsp_error = FSP_ERR_ABORTED;
            return R_RTC_STATUS_I2C_ABORTED;
        }

        R_RTC_WaitHook();
        R_BSP_SoftwareDelay(R_RTC_POLL_STEP_US, BSP_DELAY_UNITS_MICROSECONDS);
        (*p_budget_100us)--;
    }

    /* Callback may have completed during the final delay step. */
    if (is_tx ? p_driver->i2c_tx_done : p_driver->i2c_rx_done)
    {
        return R_RTC_STATUS_OK;
    }

    if (p_driver->i2c_aborted)
    {
        p_driver->last_fsp_error = FSP_ERR_ABORTED;
        return R_RTC_STATUS_I2C_ABORTED;
    }

    /* Abort the dangling transfer, otherwise every later transaction fails with FSP_ERR_IN_USE. */
    (void) R_IIC_MASTER_Abort(R_RTC_I2C_CTRL);
    if (is_tx)
    {
        p_driver->i2c_tx_done = false;
    }
    else
    {
        p_driver->i2c_rx_done = false;
    }
    p_driver->i2c_aborted    = false;
    p_driver->last_fsp_error = FSP_ERR_TIMEOUT;
    return R_RTC_STATUS_TIMEOUT;
}

/*******************************************************************************************************************//**
 * @brief Performs a blocking I2C master write bounded by the shared timeout budget via R_IIC_MASTER_Write().
 * @req RRTC-CR-013, RRTC-CR-015
 **********************************************************************************************************************/
static r_rtc_status_t r_rtc_i2c_write(r_rtc_t * const p_driver,
                                      uint8_t const * const p_data,
                                      uint32_t length,
                                      bool restart,
                                      uint32_t * const p_budget_100us)
{
    fsp_err_t err;

    p_driver->i2c_tx_done = false;
    p_driver->i2c_aborted = false;

    err = R_IIC_MASTER_Write(R_RTC_I2C_CTRL,
                             (uint8_t *) p_data,
                             length,
                             restart);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;
        return R_RTC_STATUS_FSP_ERROR;
    }

    return r_rtc_i2c_wait(p_driver, true, p_budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Performs a blocking I2C master read bounded by the shared timeout budget via R_IIC_MASTER_Read().
 * @req RRTC-CR-013, RRTC-CR-015
 **********************************************************************************************************************/
static r_rtc_status_t r_rtc_i2c_read(r_rtc_t * const p_driver,
                                     uint8_t * const p_data,
                                     uint32_t length,
                                     uint32_t * const p_budget_100us)
{
    fsp_err_t err;

    p_driver->i2c_rx_done = false;
    p_driver->i2c_aborted = false;

    err = R_IIC_MASTER_Read(R_RTC_I2C_CTRL,
                            p_data,
                            length,
                            false);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;
        return R_RTC_STATUS_FSP_ERROR;
    }

    return r_rtc_i2c_wait(p_driver, false, p_budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Writes register pointer with repeated-START and reads length consecutive bytes from DS1307.
 * @req RRTC-CR-008, RRTC-CR-012, RRTC-CR-015
 **********************************************************************************************************************/
static r_rtc_status_t r_rtc_reg_read(r_rtc_t * const p_driver,
                                     uint8_t reg_addr,
                                     uint8_t * const p_data,
                                     uint32_t length)
{
    r_rtc_status_t status;
    uint32_t       budget_100us = r_rtc_timeout_to_budget(p_driver->timeout_ms);

    status = r_rtc_i2c_write(p_driver, &reg_addr, 1U, true, &budget_100us);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    return r_rtc_i2c_read(p_driver, p_data, length, &budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Writes register pointer followed by up to 56 data bytes in a single I2C frame.
 * @req RRTC-CR-009, RRTC-CR-011, RRTC-CR-012, RRTC-CR-015
 **********************************************************************************************************************/
static r_rtc_status_t r_rtc_reg_write(r_rtc_t * const p_driver,
                                      uint8_t reg_addr,
                                      uint8_t const * const p_data,
                                      uint32_t length)
{
    uint8_t  tx_buf[R_RTC_RAM_SIZE_BYTES + 1U];
    uint32_t budget_100us = r_rtc_timeout_to_budget(p_driver->timeout_ms);

    if ((0U == length) || (length > R_RTC_RAM_SIZE_BYTES) || (NULL == p_data))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    tx_buf[0] = reg_addr;
    memcpy(&tx_buf[1], p_data, length);

    return r_rtc_i2c_write(p_driver, tx_buf, length + 1U, false, &budget_100us);
}

/*******************************************************************************************************************//**
 * @brief FSP I2C master interrupt callback handling TX_COMPLETE, RX_COMPLETE, and ABORTED events.
 * @req RRTC-CR-013, RRTC-CR-017
 **********************************************************************************************************************/
static void r_rtc_i2c_callback(i2c_master_callback_args_t * p_args)
{
    r_rtc_t * p_driver;

    if ((NULL == p_args) || (NULL == p_args->p_context))
    {
        return;
    }

    p_driver = (r_rtc_t *) p_args->p_context;

    switch (p_args->event)
    {
        case I2C_MASTER_EVENT_TX_COMPLETE:
            p_driver->i2c_tx_done = true;
            break;

        case I2C_MASTER_EVENT_RX_COMPLETE:
            p_driver->i2c_rx_done = true;
            break;

        case I2C_MASTER_EVENT_ABORTED:
            p_driver->i2c_aborted = true;
            break;

        case I2C_MASTER_EVENT_START:
        case I2C_MASTER_EVENT_BYTE_ACK:
        default:
            /* Informational events (SMBus mode only) must not be reported as an abort. */
            break;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RTC)
 **********************************************************************************************************************/