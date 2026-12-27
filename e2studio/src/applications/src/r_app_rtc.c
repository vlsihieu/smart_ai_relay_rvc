/*******************************************************************************************************************//**
 * @file r_app_rtc.c
 * @brief Implementation of the R_APP_RTC Smart Relay real-time clock and schedule controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_RTC_SVC directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RRTC-CR-026, RRTC-CR-027, RRTC-CR-028, RRTC-CR-029, RRTC-CR-030, RRTC-CR-031
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_rtc.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_rtc_rt
{
    r_app_rtc_state_t    state;
    r_app_rtc_cfg_t      cfg;
    uint32_t             poll_elapsed_ms;
    uint32_t             consecutive_errors;
    bool                 has_prev_sample;
    r_rtc_datetime_t     last_dt;
    uint32_t             last_unix;
    r_app_rtc_schedule_t schedules[R_APP_RTC_SCHEDULE_SLOTS];
} r_app_rtc_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_rtc_sat_add(uint32_t value, uint32_t increment);
static void     r_app_rtc_reset_runtime(void);
static void     r_app_rtc_handle_error(void);
static uint8_t  r_app_rtc_eval_schedules(r_rtc_datetime_t const * const p_dt);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_rtc_rt_t g_r_app_rtc = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_RTC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_RTC and brings up R_RTC_SVC with optional polling/fault config.
 * @req RRTC-CR-027, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_Init(r_app_rtc_cfg_t const * const p_cfg)
{
    r_app_rtc_cfg_t  eff_cfg;
    r_rtc_status_t   status;
    r_rtc_datetime_t init_dt;
    uint32_t         init_unix = 0U;

    if (R_APP_RTC_STATE_UNINITIALIZED != g_r_app_rtc.state)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.poll_period_ms         = R_APP_RTC_DEFAULT_POLL_PERIOD_MS;
        eff_cfg.max_consecutive_errors = R_APP_RTC_DEFAULT_MAX_ERRORS;
    }
    else
    {
        if ((0U == p_cfg->poll_period_ms) || (0U == p_cfg->max_consecutive_errors))
        {
            return R_RTC_STATUS_INVALID_ARGUMENT;
        }
        eff_cfg = *p_cfg;
    }

    status = R_RTC_SVC_Init();
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    status = R_RTC_SVC_GetDateTime(&init_dt);
    if (R_RTC_STATUS_OK != status)
    {
        (void) R_RTC_SVC_Close();
        return status;
    }

    (void) R_RTC_DateTimeToUnix(&init_dt, &init_unix);

    r_app_rtc_reset_runtime();
    g_r_app_rtc.cfg             = eff_cfg;
    g_r_app_rtc.last_dt         = init_dt;
    g_r_app_rtc.last_unix       = init_unix;
    g_r_app_rtc.has_prev_sample = true;
    g_r_app_rtc.poll_elapsed_ms = eff_cfg.poll_period_ms;
    g_r_app_rtc.state           = R_APP_RTC_STATE_READY;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_RTC and releases R_RTC_SVC.
 * @req RRTC-CR-027
 **********************************************************************************************************************/
fsp_err_t R_APP_Rtc_Close(void)
{
    fsp_err_t err;

    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_RTC_SVC_Close();
    r_app_rtc_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Steps periodic DS1307 polling, detects second/minute edges, evaluates schedules, and tracks health.
 * @req RRTC-CR-028, RRTC-CR-029, RRTC-CR-030, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_Process(uint32_t elapsed_ms, r_app_rtc_status_t * const p_status)
{
    r_rtc_status_t   status     = R_RTC_STATUS_OK;
    bool             did_poll   = false;
    bool             sec_edge   = false;
    bool             min_edge   = false;
    uint8_t          alarm_mask = 0U;
    r_rtc_datetime_t dt;
    uint32_t         unix_sec   = 0U;

    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    if (R_APP_RTC_STATE_FAULT != g_r_app_rtc.state)
    {
        g_r_app_rtc.poll_elapsed_ms = r_app_rtc_sat_add(g_r_app_rtc.poll_elapsed_ms, elapsed_ms);

        if (g_r_app_rtc.poll_elapsed_ms >= g_r_app_rtc.cfg.poll_period_ms)
        {
            g_r_app_rtc.poll_elapsed_ms %= g_r_app_rtc.cfg.poll_period_ms;
            did_poll = true;

            status = R_RTC_SVC_GetDateTime(&dt);

            if (R_RTC_STATUS_OK == status)
            {
                g_r_app_rtc.consecutive_errors = 0U;
                g_r_app_rtc.state              = R_APP_RTC_STATE_READY;
                (void) R_RTC_DateTimeToUnix(&dt, &unix_sec);

                if (g_r_app_rtc.has_prev_sample)
                {
                    if ((dt.second != g_r_app_rtc.last_dt.second) ||
                        (dt.minute != g_r_app_rtc.last_dt.minute) ||
                        (dt.hour != g_r_app_rtc.last_dt.hour))
                    {
                        sec_edge = true;
                    }

                    if ((dt.minute != g_r_app_rtc.last_dt.minute) ||
                        (dt.hour != g_r_app_rtc.last_dt.hour) ||
                        (dt.day != g_r_app_rtc.last_dt.day))
                    {
                        min_edge   = true;
                        alarm_mask = r_app_rtc_eval_schedules(&dt);
                    }
                }

                g_r_app_rtc.last_dt         = dt;
                g_r_app_rtc.last_unix       = unix_sec;
                g_r_app_rtc.has_prev_sample = true;
            }
            else
            {
                r_app_rtc_handle_error();
            }
        }
    }

    p_status->state                = g_r_app_rtc.state;
    p_status->updated_this_cycle   = did_poll;
    p_status->time_valid           = R_RTC_SVC_IsTimeValid();
    p_status->power_lost           = R_RTC_SVC_WasPowerLost();
    p_status->second_tick_edge     = sec_edge;
    p_status->minute_tick_edge     = min_edge;
    p_status->alarm_triggered_mask = alarm_mask;
    p_status->datetime             = g_r_app_rtc.last_dt;
    p_status->unix_time            = g_r_app_rtc.last_unix;
    p_status->consecutive_errors   = g_r_app_rtc.consecutive_errors;

    return status;
}

/*******************************************************************************************************************//**
 * @brief Attempts recovery from DEGRADED/FAULT state by re-initializing R_RTC_SVC while preserving schedules.
 * @req RRTC-CR-030
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_Recover(void)
{
    r_rtc_status_t   status;
    r_rtc_datetime_t dt;
    uint32_t         unix_sec = 0U;

    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (R_RTC_SVC_IsReady())
    {
        (void) R_RTC_SVC_Close();
    }

    status = R_RTC_SVC_Init();
    if (R_RTC_STATUS_OK != status)
    {
        g_r_app_rtc.state = R_APP_RTC_STATE_FAULT;
        return status;
    }

    status = R_RTC_SVC_GetDateTime(&dt);
    if (R_RTC_STATUS_OK != status)
    {
        (void) R_RTC_SVC_Close();
        g_r_app_rtc.state = R_APP_RTC_STATE_FAULT;
        return status;
    }

    (void) R_RTC_DateTimeToUnix(&dt, &unix_sec);
    g_r_app_rtc.consecutive_errors = 0U;
    g_r_app_rtc.poll_elapsed_ms    = g_r_app_rtc.cfg.poll_period_ms;
    g_r_app_rtc.last_dt            = dt;
    g_r_app_rtc.last_unix          = unix_sec;
    g_r_app_rtc.has_prev_sample    = true;
    g_r_app_rtc.state              = R_APP_RTC_STATE_READY;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Synchronizes DS1307 calendar date/time and refreshes cached application timestamp.
 * @req RRTC-CR-028, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_SyncDateTime(r_rtc_datetime_t const * const p_dt)
{
    r_rtc_status_t status;
    uint32_t       unix_sec = 0U;

    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (NULL == p_dt)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    status = R_RTC_SVC_SetDateTime(p_dt);
    if (R_RTC_STATUS_OK == status)
    {
        (void) R_RTC_DateTimeToUnix(p_dt, &unix_sec);
        g_r_app_rtc.last_dt         = *p_dt;
        g_r_app_rtc.last_unix       = unix_sec;
        g_r_app_rtc.has_prev_sample = true;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Synchronizes DS1307 from a 32-bit Unix epoch timestamp (e.g., Wi-Fi NTP).
 * @req RRTC-CR-028, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_SyncUnix(uint32_t unix_sec)
{
    r_rtc_status_t   status;
    r_rtc_datetime_t dt;

    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    status = R_RTC_UnixToDateTime(unix_sec, &dt);
    if (R_RTC_STATUS_OK != status)
    {
        return status;
    }

    return R_APP_Rtc_SyncDateTime(&dt);
}

/*******************************************************************************************************************//**
 * @brief Configures one daily schedule alarm slot [0..R_APP_RTC_SCHEDULE_SLOTS - 1].
 * @req RRTC-CR-029, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_ScheduleSet(uint8_t slot, r_app_rtc_schedule_t const * const p_schedule)
{
    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if ((slot >= R_APP_RTC_SCHEDULE_SLOTS) ||
        (NULL == p_schedule) ||
        (p_schedule->hour > 23U) ||
        (p_schedule->minute > 59U) ||
        (0U != (p_schedule->dow_mask & (uint8_t) (~R_APP_RTC_DOW_ALL_MASK))))
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    g_r_app_rtc.schedules[slot] = *p_schedule;

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Disables and clears one daily schedule alarm slot.
 * @req RRTC-CR-029, RRTC-CR-031
 **********************************************************************************************************************/
r_rtc_status_t R_APP_Rtc_ScheduleClear(uint8_t slot)
{
    if (R_APP_RTC_STATE_UNINITIALIZED == g_r_app_rtc.state)
    {
        return R_RTC_STATUS_NOT_INITIALIZED;
    }

    if (slot >= R_APP_RTC_SCHEDULE_SLOTS)
    {
        return R_RTC_STATUS_INVALID_ARGUMENT;
    }

    memset(&g_r_app_rtc.schedules[slot], 0, sizeof(g_r_app_rtc.schedules[slot]));

    return R_RTC_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Returns current operational health state of R_APP_RTC.
 * @req RRTC-CR-027, RRTC-CR-030
 **********************************************************************************************************************/
r_app_rtc_state_t R_APP_Rtc_GetState(void)
{
    return g_r_app_rtc.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_rtc_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_rtc_reset_runtime(void)
{
    memset(&g_r_app_rtc, 0, sizeof(g_r_app_rtc));
    g_r_app_rtc.state = R_APP_RTC_STATE_UNINITIALIZED;
}

static void r_app_rtc_handle_error(void)
{
    g_r_app_rtc.consecutive_errors = r_app_rtc_sat_add(g_r_app_rtc.consecutive_errors, 1U);

    if (g_r_app_rtc.consecutive_errors >= (uint32_t) g_r_app_rtc.cfg.max_consecutive_errors)
    {
        g_r_app_rtc.state = R_APP_RTC_STATE_FAULT;
    }
    else
    {
        g_r_app_rtc.state = R_APP_RTC_STATE_DEGRADED;
    }
}

static uint8_t r_app_rtc_eval_schedules(r_rtc_datetime_t const * const p_dt)
{
    uint8_t mask = 0U;
    uint8_t slot;
    uint8_t dow_bit;

    if ((NULL == p_dt) || (p_dt->day_of_week < 1U) || (p_dt->day_of_week > 7U))
    {
        return 0U;
    }

    dow_bit = (uint8_t) (1U << (p_dt->day_of_week - 1U));

    for (slot = 0U; slot < R_APP_RTC_SCHEDULE_SLOTS; slot++)
    {
        r_app_rtc_schedule_t const * const p_sch = &g_r_app_rtc.schedules[slot];

        if (p_sch->enabled &&
            (0U != (p_sch->dow_mask & dow_bit)) &&
            (p_sch->hour == p_dt->hour) &&
            (p_sch->minute == p_dt->minute))
        {
            mask = (uint8_t) (mask | (uint8_t) (1U << slot));
        }
    }

    return mask;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_RTC)
 **********************************************************************************************************************/
