/*******************************************************************************************************************//**
 * @file r_app_runtime.c
 * @brief Bare-metal Smart AI Relay application runtime: service bring-up, 5 ms cooperative loop, command execution.
 *
 * @details
 *  Init order: display service -> LVGL port (first frame) -> UI adapter -> system/relay/button/RTC services.
 *  Every 5 ms: advance the synthetic clock, execute UI commands, poll buttons/relay/system, run the HuskyLens
 *  cadence (boot probe after 600 ms, one query every 200 ms while connected, automatic silent reconnect probe
 *  every 2 s while offline), read the RTC once per second, evaluate the
 *  weekly schedules, feed LVGL (touch), let the UI adapter consume physical buttons and refresh the adapter
 *  every 200 ms. Each service is optional: a failure is reported as a warning/error and the UI keeps running.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "r_app_runtime.h"
#include "r_app_engine.h"
#include "r_app_pid_asm.h"
#include "r_app_storage.h"
#include "r_app_state_machine.h"
#include "r_app_selftest.h"
#include "r_app_genie.h"
#include "r_app_config.h"
#include "r_wdt_ext.h"
#include "r_ui_adapter.h"

#include "r_display_service.h"
#include "r_ili9341.h"
#include "lvgl_port.h"
#include "r_system_service.h"
#include "r_relay_service.h"
#include "r_btn_service.h"
#include "r_rtc_service.h"
#include "r_husky_service.h"
#include "r_cjm410_service.h"
#include "r_iopin_service.h"

#include "common_utils.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define R_APP_CMD_QUEUE_SIZE        (16U)   /**< Must be a power of two. */
#define R_APP_RTC_ERR_THRESHOLD     (3U)    /**< Consecutive RTC read failures before the clock is marked invalid. */
#define R_APP_AI_BOOT_DELAY_MS      (600U)  /**< Delay after the first frame before probing the HuskyLens. */
#define R_APP_AI_POLL_PERIOD_MS     (200U)  /**< HuskyLens query period while connected. */
#define R_APP_AI_RECONNECT_PERIOD_MS (2000U) /**< Automatic hot-plug re-probe period while AI is offline. */
#define R_APP_AI_ERR_THRESHOLD      (3U)    /**< Consecutive query failures before the AI module is offline. */
#define R_APP_WIFI_ACTION_NONE        (0U)  /**< No pending Wi-Fi bring-up action. */
#define R_APP_WIFI_ACTION_START_AP    (1U)  /**< Pending: start SoftAP + TCP server (blocking, on-demand). */
#define R_APP_WIFI_ACTION_CONNECT_WPS (2U)  /**< Pending: connect as station via WPS (blocking, on-demand). */
#define R_APP_WIFI_ACTION_DISCONNECT  (3U)  /**< Pending: close the CJM410 service. */

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

typedef struct st_r_app_cmd_item
{
    r_app_cmd_t cmd;
    uint32_t    arg;
} r_app_cmd_item_t;

typedef struct st_r_app_runtime
{
    bool     initialized;
    bool     btn_ready;
    bool     relay_ready;
    bool     sys_ready;
    bool     iopin_ready;        /**< X1..X12 input service open and producing samples. */
    bool     rtc_ready;
    bool     rtc_valid;          /**< RTC oscillator running and time set. */
    bool     ai_started;         /**< Boot probe already attempted; offline auto-retries use the same poll timer. */
    uint8_t  pid_gain_rule;    /**< PID rule selected by R_APP_CMD_PID_GAIN_SELECT. */
    uint8_t  pid_gain_field;   /**< Selected gain field (0 kp, 1 ti, 2 td). */
    bool     ai_ready;           /**< HuskyLens service currently open and answering. */
    uint32_t now_ms;             /**< Logical runtime time advanced by measured loop elapsed (ms). */
    uint32_t loop_tick_ms;       /**< LVGL/SysTick timestamp at the previous loop iteration. */
    uint32_t rtc_poll_ms;        /**< Timestamp of the last RTC poll. */
    uint32_t ui_refresh_ms;      /**< Timestamp of the last UI refresh. */
    uint32_t ai_boot_ms;         /**< Timestamp of the boot probe. */
    uint32_t ai_poll_ms;         /**< Timestamp of the last HuskyLens query. */
    uint8_t  ai_next_learn_id;   /**< Next HuskyLens learn ID (1..255, wraps to 1). */
    bool     wifi_ready;         /**< CJM410 service initialized. */
    bool     wifi_link_up;       /**< SoftAP/station link established. */
    bool     wifi_transparent;   /**< Module currently in transparent (ATO) mode. */
    uint32_t wifi_action;        /**< Pending Wi-Fi bring-up action (R_APP_WIFI_ACTION_*). */
    bool     pending_name_valid; /**< Staged device/relay name waiting for a SET_*_NAME command. */
    char     staged_name[R_APP_NAME_LEN];
    uint32_t btn_pending;        /**< Button action bits not yet consumed by the UI adapter. */
    uint32_t rtc_error_streak;   /**< Consecutive RTC read failures. */
    uint32_t ai_error_streak;    /**< Consecutive HuskyLens query failures. */
    uint8_t  ai_prev_total;      /**< Previous query BLOCK total (cumulative product counting). */
    bool     prev_clock_valid;   /**< Previous rtc_valid seen by the schedule engine. */
    uint8_t  prev_minute;        /**< Previous clock minute seen by the schedule engine. */
    uint8_t  cmd_head;
    uint8_t  cmd_tail;
    uint8_t  cmd_count;
    bool     cmd_drop_reported;  /**< Queue-full event already reported until the next drain. */
    r_app_cmd_item_t cmd_queue[R_APP_CMD_QUEUE_SIZE];
    bool     pending_dt_valid;   /**< Staged date/time waiting for R_APP_CMD_RTC_SET. */
    uint16_t dt_year;
    uint8_t  dt_month;
    uint8_t  dt_day;
    uint8_t  dt_hour;
    uint8_t  dt_minute;
    bool     storage_busy;       /**< Non-blocking Data Flash save job active. */
    uint32_t storage_target;     /**< Active save target (PROGRAM/SETTINGS). */
    uint32_t storage_next_target; /**< Next target for ALL save (SETTINGS) or 0. */
    uint32_t wdt_poll_ms;        /**< Timestamp of the last internal WDT refresh. */
} r_app_runtime_t;

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/

static char const * const s_default_relay_names[R_APP_RELAY_COUNT] =
{
    "Door Lock", "Alarm Siren", "Reject Pusher", "Work Light",
    "Fan 1", "Conveyor", "Valve A", "Spare"
};

static r_app_runtime_t  s_rt;
static r_app_snapshot_t s_snap;
static uint32_t         s_wait_hook_kick_ms;

/* Shared body of the driver wait hooks: blocking UART/I2C waits inside the HuskyLens/RTC drivers must not let
 * the ~200 ms external and ~210 ms internal watchdogs expire (e.g. the 1000 ms HuskyLens boot probe when no
 * camera is attached, or a 100 ms I2C budget against a missing RTC). */
static void runtime_service_watchdogs_from_wait(void)
{
    uint32_t const now = lvgl_port_get_tick_ms();

    if ((uint32_t) (now - s_wait_hook_kick_ms) >= 20U)
    {
        s_wait_hook_kick_ms = now;
        R_WDT_EXT_KickNow();
        (void) R_SYS_SVC_WdtRefreshForce();
    }
}

/* Strong overrides of the weak driver wait hooks (see r_husky.h / r_rtc.h). */
/*******************************************************************************************************************//**
 * @brief Strong override of the weak HuskyLens wait hook: services both watchdogs during blocking UART waits.
 **********************************************************************************************************************/

void R_HUSKY_WaitHook(void)
{
    runtime_service_watchdogs_from_wait();
}

/*******************************************************************************************************************//**
 * @brief Strong override of the weak RTC wait hook: services both watchdogs during blocking I2C waits.
 **********************************************************************************************************************/

void R_RTC_WaitHook(void)
{
    runtime_service_watchdogs_from_wait();
}

/*******************************************************************************************************************//**
 * @brief Strong override of the weak ILI9341 wait hook: services both watchdogs during panel init delays.
 **********************************************************************************************************************/

void R_ILI9341_WaitHook(void)
{
    runtime_service_watchdogs_from_wait();
}

/***********************************************************************************************************************
 * Private functions: string / event helpers
 **********************************************************************************************************************/

static void runtime_copy_str(char * dst, size_t cap, char const * src)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == cap))
    {
        return;
    }

    if (NULL != src)
    {
        while (((i + 1U) < cap) && ('\0' != src[i]))
        {
            dst[i] = src[i];
            i++;
        }
    }

    dst[i] = '\0';
}

static void runtime_format_clock(char * buf, size_t cap)
{
    if (!s_snap.rtc_valid)
    {
        runtime_copy_str(buf, cap, "--:--");
        return;
    }

    (void) snprintf(buf, cap, "%02u:%02u", (unsigned int) s_snap.hour, (unsigned int) s_snap.minute);
}

static void runtime_set_toast(char const * msg)
{
    runtime_copy_str(s_snap.toast, sizeof(s_snap.toast), msg);
    s_snap.toast_ms = (uint16_t) R_APP_TOAST_MS;
}

/* A relay mask write can fail because the service is closed or because the anti-chatter dwell interval is still
 * running (FSP_ERR_IN_USE); in the latter case the engine retries automatically on the next 5 ms tick. */
static void runtime_report_relay_failure(void)
{
    if (s_rt.relay_ready && R_RELAY_SVC_IsReady())
    {
        runtime_set_toast("Relay busy - retrying");
    }
    else
    {
        runtime_set_toast("Relay service not ready");
    }
}

static void runtime_record_event(char const * text)
{
    char clock_buf[8];

    runtime_format_clock(clock_buf, sizeof(clock_buf));
    runtime_copy_str(s_snap.last_event, sizeof(s_snap.last_event), text);
    runtime_copy_str(s_snap.last_event_time, sizeof(s_snap.last_event_time), clock_buf);
}

/***********************************************************************************************************************
 * Private functions: error log and system state
 **********************************************************************************************************************/

static bool runtime_has_error(uint16_t code)
{
    uint32_t i;

    for (i = 0U; i < (uint32_t) s_snap.error_count; i++)
    {
        if (code == s_snap.errors[i].code)
        {
            return true;
        }
    }

    return false;
}

static void runtime_update_sys_state(void)
{
    uint32_t i;
    uint8_t  active = 0U;

    for (i = 0U; i < (uint32_t) s_snap.error_count; i++)
    {
        if (!s_snap.errors[i].acknowledged)
        {
            active++;
        }
    }

    s_snap.warning_count = active;

    if (active > 0U)
    {
        s_snap.sys_state = SYS_WARNING;
    }
    else
    {
        s_snap.sys_state = SYS_READY;
    }
}

/* Append an unacknowledged error entry. If the same code is already logged (active or acknowledged) nothing
 * changes, so a persistent condition does not re-open an error the user acknowledged. */
static void runtime_add_error(uint16_t code, char const * text, char const * action)
{
    r_err_entry_t * entry;
    char            clock_buf[8];

    if (runtime_has_error(code))
    {
        return;
    }

    if (s_snap.error_count >= R_APP_ERR_LOG_SIZE)
    {
        (void) memmove(&s_snap.errors[0],
                       &s_snap.errors[1],
                       sizeof(s_snap.errors[0]) * (size_t) (R_APP_ERR_LOG_SIZE - 1U));
        s_snap.error_count = (uint8_t) (R_APP_ERR_LOG_SIZE - 1U);
    }

    entry = &s_snap.errors[s_snap.error_count];
    (void) memset(entry, 0, sizeof(*entry));
    entry->code         = code;
    entry->acknowledged = false;
    runtime_copy_str(entry->text, sizeof(entry->text), text);
    runtime_copy_str(entry->action, sizeof(entry->action), action);
    runtime_format_clock(clock_buf, sizeof(clock_buf));
    runtime_copy_str(entry->time, sizeof(entry->time), clock_buf);
    s_snap.error_count++;

    runtime_copy_str(s_snap.last_error, sizeof(s_snap.last_error), text);
    runtime_copy_str(s_snap.last_event, sizeof(s_snap.last_event), text);
    runtime_copy_str(s_snap.last_event_time, sizeof(s_snap.last_event_time), clock_buf);

    runtime_update_sys_state();

    APP_PRINT("[APP] Error E%03u: %s (%s)\r\n", (unsigned int) code, text, action);
}

/* Remove all entries of an error code that no longer applies (e.g. RTC recovered). */
static void runtime_clear_error(uint16_t code)
{
    uint32_t i = 0U;

    while (i < (uint32_t) s_snap.error_count)
    {
        if (code == s_snap.errors[i].code)
        {
            uint32_t const remaining = ((uint32_t) s_snap.error_count - i) - 1U;

            if (remaining > 0U)
            {
                (void) memmove(&s_snap.errors[i],
                               &s_snap.errors[i + 1U],
                               sizeof(s_snap.errors[0]) * (size_t) remaining);
            }

            s_snap.error_count--;
            (void) memset(&s_snap.errors[s_snap.error_count], 0, sizeof(s_snap.errors[0]));
        }
        else
        {
            i++;
        }
    }

    runtime_update_sys_state();
}

/***********************************************************************************************************************
 * Private functions: snapshot seeding
 **********************************************************************************************************************/

/* Display name per HuskyLens algorithm (r_husky_algorithm_t values 0..6); shown on AI Detail. */
static char const * runtime_ai_algo_name(uint8_t algorithm)
{
    switch (algorithm)
    {
        case 1U:
            return "Object Tracking";
        case 2U:
            return "Object Recognition";
        case 3U:
            return "Line Tracking";
        case 4U:
            return "Color Recognition";
        case 5U:
            return "Tag Recognition";
        case 6U:
            return "Object Classification";
        case 0U:
        default:
            return "Face Recognition";
    }
}

static void runtime_seed_ai(void)
{
    r_ai_info_t * ai = &s_snap.ai[0];

    (void) memset(ai, 0, sizeof(*ai));
    runtime_copy_str(ai->name, sizeof(ai->name), "Entrance Camera");
    runtime_copy_str(ai->module, sizeof(ai->module), "HuskyLens");
    runtime_copy_str(ai->iface, sizeof(ai->iface), "UART");
    ai->algorithm = (uint8_t) R_APP_AI_DEFAULT_ALGORITHM;
    runtime_copy_str(ai->function, sizeof(ai->function), runtime_ai_algo_name(ai->algorithm));
    ai->state        = AI_NOT_CONFIGURED;
    ai->enabled      = true;
    ai->action_relay = 0U;
    s_snap.ai_count     = 1U;
    s_snap.ai_selected  = 0U;
}

static void runtime_snapshot_init(void)
{
    uint32_t i;

    (void) memset(&s_snap, 0, sizeof(s_snap));

    runtime_copy_str(s_snap.device_name, sizeof(s_snap.device_name), "SAR-000128");
    runtime_copy_str(s_snap.fw_version, sizeof(s_snap.fw_version), "V0.0.0");
    runtime_copy_str(s_snap.board_name, sizeof(s_snap.board_name), "Smart Relay v2 (RA6M5)");
    runtime_copy_str(s_snap.mcu_uid, sizeof(s_snap.mcu_uid), "--");
    runtime_copy_str(s_snap.reset_reason, sizeof(s_snap.reset_reason), "--");

    s_snap.sys_state        = SYS_READY;
    s_snap.wifi_state       = NET_NOT_CONFIGURED;
    s_snap.wifi_rssi_dbm    = 0;
    s_snap.last_check_pass  = true;
    s_snap.prog_count       = 0U;
    s_snap.prog_selected    = 0U;
    s_snap.prog_running     = 0U;
    s_snap.error_count      = 0U;

    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        runtime_copy_str(s_snap.relay_name[i], sizeof(s_snap.relay_name[i]), s_default_relay_names[i]);
        s_snap.relay_src[i]      = R_SRC_MANUAL;
        s_snap.relay_pulse_ms[i] = 500U; /* default pulse preset: 500 ms */
    }
    s_snap.relay_safe_mask = 0U; /* default safe state: all relays OFF */
    s_snap.safety_active   = false;

    runtime_seed_ai();
}

/***********************************************************************************************************************
 * Private functions: RTC
 **********************************************************************************************************************/

static void runtime_rtc_poll(void)
{
    r_rtc_datetime_t dt;
    r_rtc_status_t   status;

    if (!s_rt.rtc_ready)
    {
        return;
    }

    (void) memset(&dt, 0, sizeof(dt));
    status = R_RTC_SVC_GetDateTime(&dt);
    if (R_RTC_STATUS_OK == status)
    {
        s_rt.rtc_error_streak = 0U;
        runtime_clear_error(R_APP_ERR_CODE_RTC_READ_FAIL);

        if (!s_rt.rtc_valid)
        {
            s_rt.rtc_valid = R_RTC_SVC_IsTimeValid();
        }

        if (s_rt.rtc_valid)
        {
            runtime_clear_error(R_APP_ERR_CODE_RTC_NOT_SET);
            s_snap.rtc_valid = true;
            s_snap.year      = dt.year;
            s_snap.month     = dt.month;
            s_snap.day       = dt.day;
            s_snap.hour      = dt.hour;
            s_snap.minute    = dt.minute;
            s_snap.second    = dt.second;
            /* DS1307 day_of_week: 1 = Sunday .. 7 = Saturday -> snapshot weekday 0 = Monday .. 6 = Sunday. */
            s_snap.weekday   = (uint8_t) ((((uint32_t) dt.day_of_week) + 5U) % 7U);
        }
        else
        {
            s_snap.rtc_valid = false;
        }
    }
    else
    {
        s_rt.rtc_error_streak++;
        if (s_rt.rtc_error_streak >= R_APP_RTC_ERR_THRESHOLD)
        {
            s_snap.rtc_valid = false;
            s_rt.rtc_valid    = false;
            runtime_add_error(R_APP_ERR_CODE_RTC_READ_FAIL,
                              "RTC read failed",
                              "Check DS1307 on IIC0");
        }
    }
}

/* Sakamoto's algorithm: returns DS1307 day-of-week (1 = Sunday .. 7 = Saturday). */
static uint8_t runtime_weekday(uint16_t year, uint8_t month, uint8_t day)
{
    static uint8_t const t[12] = { 0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U };
    uint32_t y = (uint32_t) year;
    uint32_t m = (uint32_t) month;

    if (m < 3U)
    {
        m += 12U;
        y -= 1U;
    }

    /* m may be 13/14 after the +12 adjustment for January/February; wrap the month table index into 0..11. */
    return (uint8_t) (((y + (y / 4U) - (y / 100U) + (y / 400U) +
                        (uint32_t) t[(m - 1U) % 12U] + (uint32_t) day) % 7U) + 1U);
}

static void runtime_handle_rtc_set(void)
{
    r_rtc_datetime_t dt;
    r_rtc_status_t   status;
    char             clock_buf[8];

    if (!s_rt.rtc_ready)
    {
        runtime_set_toast("RTC not available");
        return;
    }

    if (!s_rt.pending_dt_valid)
    {
        runtime_set_toast("No date/time staged");
        return;
    }

    (void) memset(&dt, 0, sizeof(dt));
    dt.year        = s_rt.dt_year;
    dt.month       = s_rt.dt_month;
    dt.day         = s_rt.dt_day;
    dt.day_of_week = runtime_weekday(s_rt.dt_year, s_rt.dt_month, s_rt.dt_day);
    dt.hour        = s_rt.dt_hour;
    dt.minute      = s_rt.dt_minute;
    dt.second      = 0U;

    status = R_RTC_SVC_SetDateTime(&dt);
    s_rt.pending_dt_valid = false;

    if (R_RTC_STATUS_OK == status)
    {
        s_rt.rtc_valid        = true;
        s_rt.rtc_error_streak = 0U;
        runtime_clear_error(R_APP_ERR_CODE_RTC_NO_RESPONSE);
        runtime_clear_error(R_APP_ERR_CODE_RTC_NOT_SET);
        runtime_clear_error(R_APP_ERR_CODE_RTC_READ_FAIL);

        runtime_rtc_poll();
        R_APP_Engine_Tick(&s_snap, true, 0U);
        s_rt.prev_clock_valid = s_snap.rtc_valid;
        s_rt.prev_minute      = s_snap.minute;

        runtime_format_clock(clock_buf, sizeof(clock_buf));
        runtime_record_event("Clock updated");
        runtime_set_toast("Date & time saved");
        APP_PRINT("[APP] RTC set: %04u-%02u-%02u %s (dow=%u)\r\n",
                  (unsigned int) dt.year,
                  (unsigned int) dt.month,
                  (unsigned int) dt.day,
                  clock_buf,
                  (unsigned int) dt.day_of_week);
    }
    else
    {
        runtime_set_toast("RTC write failed");
        APP_PRINT("[APP] R_RTC_SVC_SetDateTime failed: %d\r\n", (int) status);
    }
}

/***********************************************************************************************************************
 * Private functions: AI module (HuskyLens)
 **********************************************************************************************************************/

static void runtime_ai_update_result(r_husky_svc_snapshot_t const * husky)
{
    r_ai_info_t * ai = &s_snap.ai[0];
    char          clock_buf[8];
    size_t        i;
    uint32_t      total    = 0U;
    bool          first_ok = false;
    int16_t       first_id = 0;

    runtime_format_clock(clock_buf, sizeof(clock_buf));
    runtime_copy_str(ai->last_detect, sizeof(ai->last_detect), clock_buf);
    ai->detect_count = 0U;
    (void) memset(ai->detect_id_count, 0, sizeof(ai->detect_id_count));

    if (0U == husky->result_count)
    {
        s_rt.ai_prev_total = 0U;
        runtime_copy_str(ai->last_result, sizeof(ai->last_result), "No target");
        return;
    }

    for (i = 0U; i < husky->result_count; i++)
    {
        r_husky_result_t const * res = R_HUSKY_SVC_GetResult(i);

        if ((NULL != res) && (R_HUSKY_RESULT_BLOCK == res->type))
        {
            int16_t  id  = res->data.block.id;
            uint32_t idx = (id > 0) ? (uint32_t) id : 0U;

            if (idx > 255U)
            {
                idx = 255U;
            }
            if (total < 255U)
            {
                total++;
            }
            if (ai->detect_id_count[idx] < 255U)
            {
                ai->detect_id_count[idx]++;
            }
            if (!first_ok)
            {
                first_ok = true;
                first_id = id;
            }
        }
    }

    /* Cumulative product counting: add only growth versus the previous query's total, so objects
     * leaving the frame do not decrement and a steady scene does not recount every 200 ms. */
    if ((uint32_t) total > (uint32_t) s_rt.ai_prev_total)
    {
        uint32_t const delta = (uint32_t) total - (uint32_t) s_rt.ai_prev_total;

        ai->product_count = (ai->product_count > (0xFFFFFFFFUL - delta)) ? 0xFFFFFFFFUL :
                                                                               (ai->product_count + delta);
    }
    s_rt.ai_prev_total = (uint8_t) total;

    if (0U == total)
    {
        runtime_copy_str(ai->last_result, sizeof(ai->last_result), "Target detected");
        return;
    }

    ai->detect_count = (uint8_t) total;
    if (first_id > 0)
    {
        if (total > 1U)
        {
            (void) snprintf(ai->last_result, sizeof(ai->last_result), "ID %d x%u",
                            (int) first_id, (unsigned int) total);
        }
        else
        {
            (void) snprintf(ai->last_result, sizeof(ai->last_result), "ID %d", (int) first_id);
        }
    }
    else
    {
        (void) snprintf(ai->last_result, sizeof(ai->last_result), "Unknown x%u", (unsigned int) total);
    }
}

static void runtime_ai_clear_detection(r_ai_info_t * ai)
{
    ai->detect_count = 0U;
    (void) memset(ai->detect_id_count, 0, sizeof(ai->detect_id_count));
    s_rt.ai_prev_total = 0U;
    ai->product_count  = 0U;
}

static void runtime_ai_mark_offline(bool user_action, bool announce)
{
    r_ai_info_t * ai = &s_snap.ai[0];

    /* Release the UART/service so a later automatic or manual probe can re-open it cleanly. */
    if (R_HUSKY_SVC_IsReady())
    {
        (void) R_HUSKY_SVC_Close();
    }

    s_rt.ai_ready       = false;
    s_rt.ai_error_streak = 0U;
    ai->state           = AI_OFFLINE;
    runtime_ai_clear_detection(ai);
    runtime_copy_str(ai->error, sizeof(ai->error), "No response");

    if (announce)
    {
        runtime_add_error(R_APP_ERR_CODE_AI_LOST,
                          "AI connection lost",
                          "Check HuskyLens UART (P613/P614)");
        runtime_record_event("AI connection lost");
        runtime_set_toast(user_action ? "AI not responding" : "AI offline - check UART");
        R_APP_Engine_StopAiPrograms(&s_snap, "AI connection lost");
    }
}

/* Probe / open the HuskyLens service. Blocking call executed from the main-loop context (boot delay, manual
 * Reconnect action, or silent hot-plug retry while offline), never from an LVGL callback. */
static void runtime_ai_connect(bool user_action, bool quiet_retry)
{
    r_ai_info_t *    ai = &s_snap.ai[0];
    r_husky_status_t status;

    if (!ai->enabled)
    {
        return;
    }

    /* A previous runtime disconnect leaves the service open; close it before re-initializing. */
    if (R_HUSKY_SVC_IsReady())
    {
        (void) R_HUSKY_SVC_Close();
    }
    s_rt.ai_ready = false;

    ai->state = AI_CONNECTING;
    ai->error[0] = '\0';
    runtime_ai_clear_detection(ai);
    s_rt.ai_started = true;
    s_rt.ai_poll_ms = s_rt.now_ms;

    if (!quiet_retry)
    {
        APP_PRINT("[APP] Probing HuskyLens on SCI7 (9600 8N1)...\r\n");
    }
    status = R_HUSKY_SVC_Init();

    if (R_HUSKY_STATUS_OK == status)
    {
        /* Service Init applied the default algorithm; switch to the configured model if different. */
        if ((uint32_t) ai->algorithm != (uint32_t) R_HUSKY_SVC_DEFAULT_ALGORITHM)
        {
            r_husky_status_t const algo_status =
                R_HUSKY_SVC_SetAlgorithm((r_husky_algorithm_t) ai->algorithm);

            APP_PRINT("[APP] HuskyLens algorithm %u apply: status=%d\r\n",
                      (unsigned int) ai->algorithm, (int) algo_status);
            if (R_HUSKY_STATUS_OK != algo_status)
            {
                ai->algorithm = (uint8_t) R_HUSKY_SVC_DEFAULT_ALGORITHM;
                runtime_copy_str(ai->function, sizeof(ai->function), runtime_ai_algo_name(ai->algorithm));
            }
        }

        s_rt.ai_ready        = true;
        s_rt.ai_error_streak = 0U;
        ai->state            = AI_CONNECTED;
        ai->error[0]         = '\0';

        s_rt.ai_poll_ms = s_rt.now_ms;
        runtime_clear_error(R_APP_ERR_CODE_AI_LOST);
        runtime_record_event("AI connected");
        runtime_set_toast("AI connected");
        APP_PRINT("[APP] HuskyLens connected\r\n");
    }
    else
    {
        if (!quiet_retry)
        {
            APP_PRINT("[APP] HuskyLens init failed: status=%d fsp=0x%X\r\n",
                      (int) status,
                      (unsigned int) R_HUSKY_SVC_GetLastFspError());
        }
        runtime_ai_mark_offline(user_action, !quiet_retry);
    }
}

/* One HuskyLens frame query. Returns true on success. force_fail=true marks the module offline immediately. */
static bool runtime_ai_query(bool force_fail)
{
    r_husky_svc_snapshot_t husky;
    r_husky_status_t       status;

    if ((!s_rt.ai_ready) || (0U == s_snap.ai_count) || (!s_snap.ai[0].enabled))
    {
        return false;
    }

    (void) memset(&husky, 0, sizeof(husky));
    status = R_HUSKY_SVC_Update(R_HUSKY_SVC_QUERY_ALL, &husky);

    if (R_HUSKY_STATUS_OK == status)
    {
        s_rt.ai_error_streak = 0U;
        runtime_ai_update_result(&husky);
        return true;
    }

    s_rt.ai_error_streak++;
    if (force_fail || (s_rt.ai_error_streak >= R_APP_AI_ERR_THRESHOLD))
    {
        APP_PRINT("[APP] HuskyLens query failed: status=%d\r\n", (int) status);
        runtime_ai_mark_offline(false, true);
    }

    return false;
}

/***********************************************************************************************************************
 * Private functions: Wi-Fi (CJM410) bring-up and poll
 **********************************************************************************************************************/

/* Extracts the first dotted-quad IPv4 token from an AT response into dst (best effort, empty on failure). */
static void runtime_wifi_parse_ipv4(char const * const resp, char * const dst, size_t const dst_cap)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == dst_cap))
    {
        return;
    }
    dst[0] = '\0';
    if (NULL == resp)
    {
        return;
    }

    while ('\0' != resp[i])
    {
        if ((resp[i] >= '0') && (resp[i] <= '9'))
        {
            size_t const start = i;
            uint32_t     parts = 0U;
            bool         ok    = true;

            while (ok && (parts < 4U))
            {
                uint32_t value  = 0U;
                uint32_t digits = 0U;

                while ((resp[i] >= '0') && (resp[i] <= '9'))
                {
                    value = (value * 10U) + (uint32_t) (resp[i] - '0');
                    digits++;
                    i++;
                }
                if ((0U == digits) || (digits > 3U) || (value > 255U))
                {
                    ok = false;
                    break;
                }
                parts++;
                if (parts < 4U)
                {
                    if ('.' != resp[i])
                    {
                        ok = false;
                        break;
                    }
                    i++;
                }
            }

            if (ok && (4U == parts) && ((i - start) < dst_cap))
            {
                (void) memcpy(dst, &resp[start], i - start);
                dst[i - start] = '\0';
                return;
            }
            if ('\0' == resp[i])
            {
                break;
            }
            i++;
        }
        else
        {
            i++;
        }
    }
}

/* One-time CJM410 service init. The idle hook services both watchdogs while the module boots and AT
 * commands wait, so this blocking call is safe to run from the runtime loop (UI freezes briefly). */
static bool runtime_wifi_ensure_init(void)
{
    cjm410_status_t status;

    if (s_rt.wifi_ready)
    {
        return true;
    }

    s_snap.wifi_state = NET_CONNECTING;
    status            = R_CJM410_SVC_Init(runtime_service_watchdogs_from_wait);
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[APP] Wi-Fi init failed: status=%d\r\n", (int) status);
        s_snap.wifi_state = NET_DISCONNECTED;

        return false;
    }

    s_rt.wifi_ready = true;

    return true;
}

static bool runtime_wifi_probe(void)
{
    char            version[64];
    cjm410_status_t status;

    version[0] = '\0';
    status     = R_CJM410_SVC_Probe(version, sizeof(version));
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[APP] Wi-Fi probe failed: status=%d\r\n", (int) status);

        return false;
    }

    APP_PRINT("[APP] Wi-Fi module: %s\r\n", version);

    return true;
}

/* Starts the default SoftAP + transparent TCP server (R_APP_WIFI_* from r_app_config.h). */
static void runtime_wifi_start_ap(void)
{
    cjm410_status_t status;

    if (!runtime_wifi_ensure_init())
    {
        runtime_set_toast("Wi-Fi start failed");
        return;
    }

    s_snap.wifi_state = NET_CONNECTING;
    if (!runtime_wifi_probe())
    {
        s_snap.wifi_state = NET_DISCONNECTED;
        runtime_set_toast("Wi-Fi start failed");
        return;
    }

    status = R_CJM410_SVC_StartSoftApTcpServer(R_APP_WIFI_AP_SSID,
                                               R_APP_WIFI_AP_PASSWORD,
                                               (uint16_t) R_APP_WIFI_TCP_PORT,
                                               true);
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[APP] Wi-Fi SoftAP start failed: status=%d\r\n", (int) status);
        s_snap.wifi_state = NET_DISCONNECTED;
        runtime_set_toast("Wi-Fi start failed");
        return;
    }

    s_rt.wifi_link_up        = true;
    s_rt.wifi_transparent    = true;
    s_snap.wifi_state        = NET_CONNECTED;
    s_snap.wifi_rssi_dbm     = 0;
    s_snap.webapp_online     = true;
    runtime_copy_str(s_snap.ip, sizeof(s_snap.ip), "192.168.4.1");
    runtime_copy_str(s_snap.ssid, sizeof(s_snap.ssid), R_APP_WIFI_AP_SSID);
    runtime_set_toast("Wi-Fi AP started");
    APP_PRINT("[APP] Wi-Fi SoftAP '%s' up, TCP %s:%u\r\n",
              R_APP_WIFI_AP_SSID, s_snap.ip, (unsigned int) R_APP_WIFI_TCP_PORT);
}

/* Connects as a station via WPS (no SSID/password typing on the device). */
static void runtime_wifi_connect_wps(void)
{
    cjm410_t *      drv;
    cjm410_status_t status;
    char            resp[160];

    if (!runtime_wifi_ensure_init())
    {
        runtime_set_toast("Wi-Fi connect failed");
        return;
    }

    s_snap.wifi_state = NET_CONNECTING;
    if (!runtime_wifi_probe())
    {
        s_snap.wifi_state = NET_DISCONNECTED;
        runtime_set_toast("Wi-Fi connect failed");
        return;
    }

    if (s_rt.wifi_transparent)
    {
        (void) R_CJM410_SVC_EnterCommandMode();
        s_rt.wifi_transparent = false;
    }

    drv = R_CJM410_SVC_GetDriver();
    if (NULL == drv)
    {
        s_snap.wifi_state = NET_DISCONNECTED;
        runtime_set_toast("Wi-Fi connect failed");
        return;
    }

    status = cjm410_start_wps(drv);
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[APP] Wi-Fi WPS failed: status=%d\r\n", (int) status);
        s_snap.wifi_state = NET_DISCONNECTED;
        runtime_set_toast("Wi-Fi connect failed");
        return;
    }

    s_rt.wifi_link_up    = true;
    s_snap.wifi_state    = NET_CONNECTED;
    s_snap.ssid[0]       = '\0'; /* Station SSID unknown via WPS; shown as "--". */
    s_snap.wifi_rssi_dbm = 0;
    s_snap.webapp_online = true;

    resp[0] = '\0';
    if (CJM410_STATUS_OK == cjm410_get_ip_config(drv, resp, sizeof(resp)))
    {
        runtime_wifi_parse_ipv4(resp, s_snap.ip, sizeof(s_snap.ip));
    }

    runtime_set_toast("Wi-Fi connected");
    APP_PRINT("[APP] Wi-Fi station connected (ip='%s')\r\n", s_snap.ip);
}

static void runtime_wifi_disconnect(void)
{
    if (s_rt.wifi_ready)
    {
        (void) R_CJM410_SVC_Close();
    }

    s_rt.wifi_ready        = false;
    s_rt.wifi_link_up      = false;
    s_rt.wifi_transparent  = false;
    s_snap.wifi_state      = NET_NOT_CONFIGURED;
    s_snap.wifi_rssi_dbm   = 0;
    s_snap.webapp_online   = false;
    s_snap.ip[0]           = '\0';
    s_snap.ssid[0]         = '\0';
    runtime_set_toast("Wi-Fi disconnected");
}

/* Minimal HTTP serving over the CJM410 transparent TCP channel: a browser GET is answered with a small
 * self-contained status/control page built from the snapshot. Relay toggles are plain links whose
 * query is turned into a normal runtime command (applied on the next loop iteration). */
static bool s_http_in_request;
static char s_http_path[48];

static uint32_t runtime_wifi_http_append(char * const buf, size_t const cap, uint32_t const len,
                                         char const * const fmt, ...)
{
    va_list ap;
    int     n;

    if (len >= cap)
    {
        return len;
    }
    va_start(ap, fmt);
    n = vsnprintf(&buf[len], cap - len, fmt, ap);
    va_end(ap);
    if (n < 0)
    {
        return len;
    }
    if ((size_t) n >= (cap - len))
    {
        return (uint32_t) (cap - 1U);
    }

    return len + (uint32_t) n;
}

static void runtime_wifi_http_escape(char * const dst, size_t const cap, char const * const src)
{
    size_t o = 0U;
    size_t i;

    if ((NULL == dst) || (0U == cap))
    {
        return;
    }
    dst[0] = '\0';
    if (NULL == src)
    {
        return;
    }

    for (i = 0U; ('\0' != src[i]) && ((o + 6U) < cap); i++)
    {
        char const * rep  = NULL;
        char const   c    = src[i];
        size_t       rlen = 1U;

        if ('&' == c)
        {
            rep = "&amp;";
        }
        else if ('<' == c)
        {
            rep = "&lt;";
        }
        else if ('>' == c)
        {
            rep = "&gt;";
        }
        else if ('"' == c)
        {
            rep = "&quot;";
        }

        if (NULL != rep)
        {
            rlen = strlen(rep);
            (void) memcpy(&dst[o], rep, rlen);
        }
        else
        {
            dst[o] = c;
        }
        o += rlen;
    }
    dst[o] = '\0';
}

/* Turns /relay?ch=N&on=M into a normal relay manual command (executed on the next loop iteration). */
static void runtime_wifi_http_apply_action(void)
{
    char const * p;
    uint32_t     ch      = 0U;
    uint32_t     on      = 0U;
    bool         have_ch = false;
    bool         have_on = false;

    if (0 != strncmp(s_http_path, "/relay?", 8U))
    {
        return;
    }
    p = strstr(s_http_path, "ch=");
    if ((NULL != p) && (p[3] >= '0') && (p[3] <= '9'))
    {
        ch      = (uint32_t) (p[3] - '0');
        have_ch = true;
    }
    p = strstr(s_http_path, "on=");
    if ((NULL != p) && (p[3] >= '0') && (p[3] <= '9'))
    {
        on      = (uint32_t) (p[3] - '0');
        have_on = true;
    }
    if (have_ch && have_on && (ch < R_APP_RELAY_COUNT))
    {
        (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_MANUAL, R_APP_CMD_ARG_RELAY(ch, on != 0U));
    }
}

static uint32_t runtime_wifi_http_build_page(char * const buf, size_t const cap)
{
    uint32_t    len   = 0U;
    char        esc[128];
    char const *state = "NOT CONFIGURED";
    uint32_t    ch;

    switch (s_snap.wifi_state)
    {
        case NET_CONNECTED: state = "CONNECTED"; break;
        case NET_CONNECTING: state = "CONNECTING"; break;
        case NET_DISCONNECTED: state = "DISCONNECTED"; break;
        default: state = "NOT CONFIGURED"; break;
    }

    len = runtime_wifi_http_append(buf,
                                   cap,
                                   len,
                                   "HTTP/1.1 200 OK\r\n"
                                   "Content-Type: text/html; charset=utf-8\r\n"
                                   "Connection: close\r\n\r\n");

    runtime_wifi_http_escape(esc, sizeof(esc), s_snap.device_name);
    len = runtime_wifi_http_append(buf,
                                   cap,
                                   len,
                                   "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
                                   "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                                   "<title>%s</title></head><body><h2>%s</h2>",
                                   esc,
                                   esc);
    len = runtime_wifi_http_append(buf,
                                   cap,
                                   len,
                                   "<p>Uptime: %lus<br>Wi-Fi: %s (%s)</p>",
                                   (unsigned long) s_snap.uptime_s,
                                   state,
                                   ('\0' != s_snap.ip[0]) ? s_snap.ip : "-");

    for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
    {
        bool const on = (0U != (s_snap.relay_mask & (uint8_t) (1U << ch)));

        runtime_wifi_http_escape(esc, sizeof(esc), s_snap.relay_name[ch]);
        len = runtime_wifi_http_append(buf,
                                       cap,
                                       len,
                                       "<p>%s: <b>%s</b> <a href=\"/relay?ch=%u&on=%u\">%s</a></p>",
                                       esc,
                                       on ? "ON" : "OFF",
                                       (unsigned int) ch,
                                       on ? 0U : 1U,
                                       on ? "Turn OFF" : "Turn ON");
    }

    len = runtime_wifi_http_append(buf, cap, len, "</body></html>");

    return len;
}

static void runtime_wifi_http_respond(void)
{
    static char      page[2048];
    uint32_t         len;
    uint32_t         off = 0U;

    runtime_wifi_http_apply_action();
    len = runtime_wifi_http_build_page(page, sizeof(page));

    while (off < len)
    {
        uint32_t const chunk = ((len - off) > 256U) ? 256U : (len - off);

        if (CJM410_STATUS_OK != R_CJM410_SVC_SendTransparent((uint8_t const *) &page[off], chunk, 2000U))
        {
            break;
        }
        off += chunk;
    }

    APP_PRINT("[APP] Wi-Fi HTTP response sent (%u bytes)\r\n", (unsigned int) len);
}

/* Executes a pending bring-up action, otherwise polls transparent RX (bounded) and feeds usb_connected. */
static void runtime_wifi_process(void)
{
    r_app_genie_status_t gs;

    (void) memset(&gs, 0, sizeof(gs));
    (void) R_APP_Genie_GetStatus(&gs);
    s_snap.usb_connected = gs.usb_up;

    if (0U != s_rt.wifi_action)
    {
        uint32_t const act = s_rt.wifi_action;

        s_rt.wifi_action = R_APP_WIFI_ACTION_NONE;
        if (R_APP_WIFI_ACTION_START_AP == act)
        {
            runtime_wifi_start_ap();
        }
        else if (R_APP_WIFI_ACTION_CONNECT_WPS == act)
        {
            runtime_wifi_connect_wps();
        }
        else if (R_APP_WIFI_ACTION_DISCONNECT == act)
        {
            runtime_wifi_disconnect();
        }

        return;
    }

    if (s_rt.wifi_ready && s_rt.wifi_transparent)
    {
        static r_cjm410_svc_line_t line;
        uint32_t                  guard = 0U;

        while (guard++ < 4U)
        {
            bool ready = false;

            if (CJM410_STATUS_OK != R_CJM410_SVC_PollLine(&ready, &line))
            {
                break;
            }
            if (!ready)
            {
                break;
            }

            APP_PRINT("[APP] Wi-Fi RX: %s\r\n", line.text);
            if (0U == line.length)
            {
                if (s_http_in_request)
                {
                    s_http_in_request = false;
                    runtime_wifi_http_respond();
                }
            }
            else if (0 == strncmp(line.text, "GET ", 4U))
            {
                char const * p = line.text + 4;
                size_t       n = 0U;

                while (('\0' != p[n]) && (' ' != p[n]) && ((n + 1U) < sizeof(s_http_path)))
                {
                    s_http_path[n] = p[n];
                    n++;
                }
                s_http_path[n]  = '\0';
                s_http_in_request = true;
            }
            else if (s_http_in_request)
            {
                /* Header line of the request being answered: ignore until the blank line. */
            }
            else if (0 == strcmp(line.text, "PING"))
            {
                (void) R_CJM410_SVC_SendTransparentLine("PONG", 500U);
            }
        }
    }
}

/***********************************************************************************************************************
 * Private functions: diagnostics / reset
 **********************************************************************************************************************/

static void runtime_system_check(void)
{
    uint32_t issues = 0U;
    char     first[R_APP_TEXT_LEN];
    char     msg[R_APP_TEXT_LEN];

    first[0] = '\0';

    if (!s_rt.sys_ready)
    {
        issues++;
        runtime_copy_str(first, sizeof(first), "System service not ready");
    }
    if (!s_rt.relay_ready)
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "Relay service not ready");
        }
    }
    if (!s_rt.btn_ready)
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "Button service not ready");
        }
    }
    if (!s_rt.rtc_ready)
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "RTC not responding");
        }
    }
    else if (!s_rt.rtc_valid)
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "RTC clock not set");
        }
    }
    if ((0U < s_snap.ai_count) && s_snap.ai[0].enabled && (!s_rt.ai_ready))
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "AI module offline");
        }
    }
    if (!R_APP_SelfTest_Run())
    {
        issues++;
        if ('\0' == first[0])
        {
            runtime_copy_str(first, sizeof(first), "Logic self-test failed");
        }
    }

    s_snap.last_check_pass = (0U == issues);
    runtime_copy_str(s_snap.last_error, sizeof(s_snap.last_error), first);

    if (0U == issues)
    {
        runtime_copy_str(msg, sizeof(msg), "System check: OK");
        runtime_record_event("System check passed");
    }
    else
    {
        (void) snprintf(msg, sizeof(msg), "System check: %u issue(s)", (unsigned int) issues);
        (void) snprintf(s_snap.last_event, sizeof(s_snap.last_event), "%s", msg);
        runtime_format_clock(s_snap.last_event_time, sizeof(s_snap.last_event_time));
    }

    runtime_set_toast(msg);
    APP_PRINT("[APP] %s (last_error='%s')\r\n", msg, s_snap.last_error);
}

/* Drive every relay output to its configured safe state (used before restart / factory reset and by the
 * pre-reset hook of the system service). Cancels any running pulse. */
static void runtime_apply_safe_outputs(void)
{
    if (s_rt.relay_ready)
    {
        (void) R_RELAY_SVC_SetMask((uint32_t) s_snap.relay_safe_mask, 0xFFUL);
    }
}

static void runtime_pre_reset_cb(void)
{
    /* [D2-WDT-003] Disable external WDT before software reset so the reset sequence is deterministic. */
    R_WDT_EXT_Disable();
    runtime_apply_safe_outputs();
}

static void runtime_do_reset(bool factory)
{
    APP_PRINT("[APP] %s: resetting MCU (safe_mask=0x%02X)...\r\n",
              factory ? "Factory reset" : "Restart",
              (unsigned int) s_snap.relay_safe_mask);
    (void) R_APP_SM_Transition(R_APP_SM_EVT_RESET_REQ, factory ? "factory reset" : "restart");
    s_rt.storage_busy        = false;
    s_rt.storage_next_target = 0U;
    if (factory)
    {
        (void) R_APP_Storage_FactoryClear(&s_snap);
    }
    if (s_rt.sys_ready)
    {
        (void) R_SYS_SVC_SoftReset(); /* invokes runtime_pre_reset_cb() -> safe outputs */
    }
    runtime_apply_safe_outputs();
    NVIC_SystemReset();
}

/***********************************************************************************************************************
 * Private functions: command queue
 **********************************************************************************************************************/

static bool runtime_cmd_pop(r_app_cmd_item_t * out_item)
{
    if (0U == s_rt.cmd_count)
    {
        return false;
    }

    *out_item     = s_rt.cmd_queue[s_rt.cmd_head];
    s_rt.cmd_head = (uint8_t) ((s_rt.cmd_head + 1U) % R_APP_CMD_QUEUE_SIZE);
    s_rt.cmd_count--;
    s_rt.cmd_drop_reported = false;
    return true;
}

static bool runtime_ai_is_operational(void)
{
    return (0U < s_snap.ai_count) && s_snap.ai[0].enabled && s_rt.ai_ready &&
           (AI_CONNECTED == s_snap.ai[0].state);
}

static void runtime_cmd_program_start(uint32_t arg)
{
    r_app_op_result_t res;
    char              msg[40];

    if (arg >= (uint32_t) s_snap.prog_count)
    {
        runtime_set_toast("No program selected");
        return;
    }

    if (s_snap.safety_active)
    {
        runtime_set_toast("Exit safe mode first");
        return;
    }

    res = R_APP_Engine_ProgramStart(&s_snap, (uint8_t) arg, runtime_ai_is_operational());
    if (R_APP_OP_OK == res)
    {
        (void) snprintf(msg, sizeof(msg), "Started: %.24s", s_snap.prog[arg].name);
        runtime_record_event(msg);
        runtime_set_toast(msg);
        APP_PRINT("[APP] Program started: %s\r\n", s_snap.prog[arg].name);
    }
    else if (R_APP_OP_AI_OFFLINE == res)
    {
        runtime_add_error(R_APP_ERR_CODE_AI_LOST,
                          "AI connection lost",
                          "Check HuskyLens UART (P613/P614)");
        runtime_record_event("AI connection lost");
        runtime_set_toast("Cannot start: AI offline");
        APP_PRINT("[APP] Program '%s' needs AI: start refused\r\n", s_snap.prog[arg].name);
    }
    else if (R_APP_OP_DISABLED == res)
    {
        runtime_set_toast("Program is disabled");
    }
    else
    {
        runtime_report_relay_failure();
    }
}

static void runtime_cmd_program_stop(uint32_t arg)
{
    r_app_op_result_t res;
    char              msg[40];

    if (arg >= (uint32_t) s_snap.prog_count)
    {
        runtime_set_toast("No program selected");
        return;
    }

    res = R_APP_Engine_ProgramStop(&s_snap, (uint8_t) arg, "Stopped by user");
    if (R_APP_OP_OK == res)
    {
        (void) snprintf(msg, sizeof(msg), "Stopped: %.24s", s_snap.prog[arg].name);
        runtime_record_event(msg);
        runtime_set_toast(msg);
        APP_PRINT("[APP] Program stopped: %s\r\n", s_snap.prog[arg].name);
    }
    else if (R_APP_OP_HW_FAIL == res)
    {
        runtime_report_relay_failure();
    }
    else
    {
        runtime_set_toast("Program is not running");
    }
}

static void runtime_cmd_program_toggle(uint32_t arg)
{
    r_program_info_t * prog;
    char               msg[40];

    if (arg >= (uint32_t) s_snap.prog_count)
    {
        runtime_set_toast("No program selected");
        return;
    }

    R_APP_Engine_ProgramToggleEnable(&s_snap, (uint8_t) arg);
    s_snap.dirty_program = true;
    prog = &s_snap.prog[arg];

    if (prog->enabled)
    {
        (void) snprintf(msg, sizeof(msg), "Enabled: %.24s", prog->name);
        runtime_set_toast(msg);
        runtime_record_event(msg);
    }
    else
    {
        (void) snprintf(msg, sizeof(msg), "Disabled: %.24s", prog->name);
        runtime_set_toast(msg);
        runtime_record_event(msg);
    }
    APP_PRINT("[APP] Program '%s' enabled=%u state=%u\r\n",
              prog->name,
              (unsigned int) prog->enabled,
              (unsigned int) prog->state);
}

static void runtime_cmd_ai(uint32_t arg, r_app_cmd_t cmd)
{
    r_ai_info_t * ai;
    char          msg[40];
    uint32_t      module = arg;
    uint32_t      packed_algo = 0U;

    if (R_APP_CMD_AI_SET_ALGORITHM == cmd)
    {
        module      = arg & 0xFFUL;
        packed_algo = (arg >> 8U) & 0xFFUL;
    }

    if (module >= (uint32_t) s_snap.ai_count)
    {
        return;
    }

    ai = &s_snap.ai[module];

    switch (cmd)
    {
        case R_APP_CMD_AI_TEST:
        {
            if (!ai->enabled)
            {
                runtime_set_toast("AI module disabled");
            }
            else if (!runtime_ai_is_operational())
            {
                runtime_set_toast("AI not connected");
            }
            else if (runtime_ai_query(true))
            {
                (void) snprintf(msg, sizeof(msg), "Test: %s", ai->last_result);
                runtime_set_toast(msg);
                runtime_record_event(msg);
                APP_PRINT("[APP] AI test: %s\r\n", ai->last_result);
            }
            else
            {
                runtime_set_toast("Test failed: no response");
            }
            break;
        }

        case R_APP_CMD_AI_VIEW_RULES:
        {
            runtime_set_toast("AI Rules: open from AI Actions");
            break;
        }

        case R_APP_CMD_AI_RECONNECT:
        {
            if (!ai->enabled)
            {
                runtime_set_toast("Enable AI module first");
                break;
            }
            runtime_ai_connect(true, false);
            break;
        }

        case R_APP_CMD_AI_TOGGLE_ENABLE:
        {
            ai->enabled = !ai->enabled;
            if (!ai->enabled)
            {
                ai->state = AI_NOT_CONFIGURED;
                ai->error[0] = '\0';
                runtime_ai_clear_detection(ai);
                runtime_clear_error(R_APP_ERR_CODE_AI_LOST);
                R_APP_Engine_StopAiPrograms(&s_snap, "AI module disabled");
                runtime_record_event("AI module disabled");
                runtime_set_toast("AI module disabled");
            }
            else if (s_rt.ai_ready)
            {
                ai->state = AI_CONNECTED;
                ai->error[0] = '\0';
                runtime_clear_error(R_APP_ERR_CODE_AI_LOST);
                runtime_record_event("AI module enabled");
                runtime_set_toast("AI module enabled");
            }
            else
            {
                runtime_record_event("AI module enabled");
                runtime_ai_connect(true, false);
            }
            APP_PRINT("[APP] AI module enabled=%u state=%u ready=%u\r\n",
                      (unsigned int) ai->enabled,
                      (unsigned int) ai->state,
                      (unsigned int) s_rt.ai_ready);
            break;
        }

        case R_APP_CMD_AI_SET_ALGORITHM:
        {
            uint8_t const algo      = (uint8_t) packed_algo;
            uint8_t const prev_algo = ai->algorithm;

            if (algo > 6U)
            {
                runtime_set_toast("Invalid AI model");
                break;
            }

            ai->algorithm = algo;
            runtime_copy_str(ai->function, sizeof(ai->function), runtime_ai_algo_name(algo));

            if (s_rt.ai_ready && ai->enabled)
            {
                r_husky_status_t const algo_status = R_HUSKY_SVC_SetAlgorithm((r_husky_algorithm_t) algo);

                if (R_HUSKY_STATUS_OK == algo_status)
                {
                    runtime_ai_clear_detection(ai); /* new model: product counting restarts */
                    (void) snprintf(msg, sizeof(msg), "AI model: %s", ai->function);
                    runtime_set_toast(msg);
                    runtime_record_event(msg);
                    APP_PRINT("[APP] HuskyLens algorithm switched to %u (%s)\r\n",
                              (unsigned int) algo, ai->function);
                }
                else
                {
                    ai->algorithm = prev_algo;
                    runtime_copy_str(ai->function, sizeof(ai->function), runtime_ai_algo_name(prev_algo));
                    runtime_set_toast("Model switch failed");
                    APP_PRINT("[APP] HuskyLens SetAlgorithm(%u) failed: status=%d\r\n",
                              (unsigned int) algo, (int) algo_status);
                }
            }
            else
            {
                (void) snprintf(msg, sizeof(msg), "Model: %s (on connect)", ai->function);
                runtime_set_toast(msg);
                APP_PRINT("[APP] HuskyLens algorithm stored=%u (applies on connect)\r\n", (unsigned int) algo);
            }
            break;
        }

        default:
        {
            break;
        }
    }
}

static void runtime_cmd_ai_rule_set(uint32_t arg)
{
    uint8_t const  rule  = (uint8_t) (arg & 0x07UL);
    uint8_t const  field = (uint8_t) ((arg >> 3U) & 0x0FUL);
    uint32_t const value = (arg >> 7U);

    if ((rule >= R_APP_MAX_AI_RULES) || (field >= (uint8_t) R_APP_AI_RULE_FIELD_COUNT))
    {
        return;
    }

    R_APP_Engine_AiRuleSetField(&s_snap, rule, (r_app_ai_rule_field_t) field, value);
    s_snap.dirty_program = true;
    R_APP_Engine_Tick(&s_snap, false, 0U);
    APP_PRINT("[D1][PLC] rule=%u field=%u value=%lu dirtyP=%u\r\n",
              (unsigned int) rule,
              (unsigned int) field,
              (unsigned long) value,
              (unsigned int) s_snap.dirty_program);
}

static void runtime_cmd_pid_set(uint32_t arg)
{
    uint8_t const  rule  = (uint8_t) (arg & 0x07UL);
    uint8_t const  field = (uint8_t) ((arg >> 3U) & 0x0FUL);
    uint32_t const value = (arg >> 7U);
    r_pid_rule_t * r;

    if ((rule >= R_APP_MAX_PID_RULES) || (field >= (uint8_t) R_APP_PID_FIELD_COUNT))
    {
        return;
    }

    r = &s_snap.pid_rule[rule];
    switch ((r_app_pid_field_t) field)
    {
        case R_APP_PID_FIELD_ENABLED:
            r->enabled = (0U != value);
            break;
        case R_APP_PID_FIELD_RELAY:
            if (value < R_APP_RELAY_COUNT)
            {
                r->relay = (uint8_t) value;
            }
            break;
        case R_APP_PID_FIELD_MODE:
            if (value <= 2U)
            {
                r->mode = (uint8_t) value;
            }
            break;
        case R_APP_PID_FIELD_REVERSE:
            r->reverse = (0U != value);
            break;
        case R_APP_PID_FIELD_SETPOINT:
            r->setpoint = pid_clamp_counts((int32_t) value);
            break;
        case R_APP_PID_FIELD_SAMPLE_MS:
            if (value <= 600000U)
            {
                r->sample_ms = value;
            }
            break;
        case R_APP_PID_FIELD_PERIOD_MS:
            if (value <= 600000U)
            {
                r->period_ms = value;
            }
            break;
        case R_APP_PID_FIELD_OUT_MODE:
            if (value <= 1U)
            {
                r->out_mode = (uint8_t) value;
            }
            break;
        case R_APP_PID_FIELD_RELAY_HI:
            r->relay_hi = pid_clamp_counts((int32_t) value);
            break;
        case R_APP_PID_FIELD_RELAY_LO:
            r->relay_lo = pid_clamp_counts((int32_t) value);
            break;
        case R_APP_PID_FIELD_MANUAL:
            r->manual = (0U != value);
            break;
        case R_APP_PID_FIELD_MANUAL_OUTPUT:
            r->manual_output = pid_clamp_counts((int32_t) value);
            break;
        case R_APP_PID_FIELD_PV_SOURCE:
            if (value <= 2U)
            {
                r->pv_source = (uint8_t) value;
            }
            break;
        default:
            return;
    }
    s_snap.dirty_settings = true; /* PID config persists via Settings Save. */
    R_APP_Engine_Tick(&s_snap, false, 0U);
    APP_PRINT("[PID] rule=%u field=%u value=%lu\r\n",
              (unsigned int) rule,
              (unsigned int) field,
              (unsigned long) value);
}

static void runtime_cmd_pid_gain_select(uint32_t arg)
{
    uint8_t const rule  = (uint8_t) (arg & 0xFFUL);
    uint8_t const field = (uint8_t) ((arg >> 8U) & 0xFFUL);

    if ((rule < R_APP_MAX_PID_RULES) && (field <= 2U))
    {
        s_rt.pid_gain_rule  = rule;
        s_rt.pid_gain_field = field;
    }
}

static void runtime_cmd_pid_gain_value(uint32_t arg)
{
    float         gain;
    r_pid_rule_t * r = &s_snap.pid_rule[s_rt.pid_gain_rule];

    (void) memcpy(&gain, &arg, sizeof(gain));
    switch (s_rt.pid_gain_field)
    {
        case 0U:
            if ((gain >= 0.0f) && (gain <= 100.0f))
            {
                r->kp = gain;
            }
            break;
        case 1U:
            if ((gain >= 0.0f) && (gain <= 600000.0f))
            {
                r->ti_ms = gain;
            }
            break;
        case 2U:
            if ((gain >= 0.0f) && (gain <= 60000.0f))
            {
                r->td_ms = gain;
            }
            break;
        default:
            break;
    }
    s_snap.dirty_settings = true;
    R_APP_Engine_Tick(&s_snap, false, 0U);
    APP_PRINT("[PID] gain rule=%u field=%u value=%.3f\r\n",
              (unsigned int) s_rt.pid_gain_rule,
              (unsigned int) s_rt.pid_gain_field,
              (double) gain);
}

static void runtime_cmd_pid_autotune(uint32_t arg)
{
    if (arg < R_APP_MAX_PID_RULES)
    {
        s_snap.pid_rule[arg].autotune = true;
        R_APP_Engine_Tick(&s_snap, false, 0U);
        APP_PRINT("[PID] autotune requested rule=%lu\r\n", (unsigned long) arg);
    }
}

static void runtime_storage_finish_current(r_app_storage_result_t res, uint32_t done_target)
{
    if (R_APP_STORAGE_OK == res)
    {
        if (R_APP_SAVE_TARGET_PROGRAM == done_target)
        {
            s_snap.dirty_program = false;
        }
        else
        {
            s_snap.dirty_settings = false;
        }
        runtime_record_event(s_snap.save_status);
        runtime_set_toast((R_APP_SAVE_TARGET_PROGRAM == done_target) ? "Saved Program" : "Saved Settings");
        APP_PRINT("[D1][SM] storage save done: target=%lu result=OK slot=%u seq=%lu\r\n",
                  (unsigned long) done_target, (unsigned int) s_snap.save_slot,
                  (unsigned long) s_snap.save_seq);

        if (0U != s_rt.storage_next_target)
        {
            uint32_t const next_target = s_rt.storage_next_target;
            r_app_storage_result_t const next_res = R_APP_Storage_StartSave(&s_snap, next_target);

            s_rt.storage_next_target = 0U;
            if (R_APP_STORAGE_OK == next_res)
            {
                s_rt.storage_busy   = true;
                s_rt.storage_target = next_target;
                runtime_set_toast((R_APP_SAVE_TARGET_PROGRAM == next_target) ? "Saving Program..." : "Saving Settings...");
                APP_PRINT("[D1][SM] storage next save start: target=%lu\r\n", (unsigned long) next_target);
                return;
            }
            runtime_set_toast("Save failed: storage error");
        }
    }
    else
    {
        s_rt.storage_next_target = 0U;
        runtime_set_toast((R_APP_STORAGE_INVALID == res) ? "Save failed: verify error" :
                          "Save failed: storage error");
        APP_PRINT("[D1][SM] storage save failed: target=%lu result=%d\r\n",
                  (unsigned long) done_target, (int) res);
    }
    s_rt.storage_busy = false;
}

static void runtime_storage_process(void)
{
    uint32_t done_target = 0U;
    r_app_storage_result_t res;

    if (!s_rt.storage_busy)
    {
        return;
    }
    res = R_APP_Storage_Process(&s_snap, &done_target);
    if (R_APP_STORAGE_BUSY == res)
    {
        return;
    }
    if (R_APP_STORAGE_IDLE == res)
    {
        s_rt.storage_busy = false;
        return;
    }
    runtime_storage_finish_current(res, done_target);
}

static void runtime_cmd_save_config(uint32_t target)
{
    uint32_t first;
    uint32_t next = 0U;
    r_app_storage_result_t res;

    if ((R_APP_SAVE_TARGET_PROGRAM != target) && (R_APP_SAVE_TARGET_SETTINGS != target))
    {
        /* ALL: run Program job then Settings job sequentially in the non-blocking state machine. */
        first = R_APP_SAVE_TARGET_PROGRAM;
        next  = R_APP_SAVE_TARGET_SETTINGS;
    }
    else
    {
        first = target;
    }

    if (s_rt.storage_busy || R_APP_Storage_IsBusy())
    {
        runtime_set_toast("Storage busy - saving");
        return;
    }

    res = R_APP_Storage_StartSave(&s_snap, first);
    if (R_APP_STORAGE_OK == res)
    {
        s_rt.storage_busy        = true;
        s_rt.storage_target      = first;
        s_rt.storage_next_target = next;
        runtime_set_toast((R_APP_SAVE_TARGET_PROGRAM == first) ? "Saving Program..." : "Saving Settings...");
        APP_PRINT("[D1][SM] storage save start: target=%lu next=%lu\r\n",
                  (unsigned long) first, (unsigned long) next);
    }
    else if (R_APP_STORAGE_INVALID == res)
    {
        runtime_set_toast("Save invalid config");
    }
    else if (R_APP_STORAGE_BUSY == res)
    {
        runtime_set_toast("Storage busy");
    }
    else
    {
        runtime_set_toast("Save failed: storage error");
    }
}

static void runtime_cmd_load_config(void)
{
    r_app_storage_result_t res;

    if (s_rt.storage_busy || R_APP_Storage_IsBusy())
    {
        runtime_set_toast("Saving in progress");
        return;
    }
    res = R_APP_Storage_Load(&s_snap);

    if (R_APP_STORAGE_OK == res)
    {
        if (s_snap.prog_selected >= s_snap.prog_count)
        {
            s_snap.prog_selected = 0U;
        }
        if ((0U == s_snap.prog_count) || (s_snap.prog_running >= s_snap.prog_count))
        {
            s_snap.prog_running = 0U;
        }
        s_snap.dirty_program  = false;
        s_snap.dirty_settings = false;
        R_APP_Engine_RuleRuntimeReset();
        R_APP_Engine_Tick(&s_snap, true, 0U);
        runtime_record_event(s_snap.save_status);
        runtime_set_toast(s_snap.save_status);
        R_UI_Adapter_Refresh();
    }
    else if (R_APP_STORAGE_EMPTY == res)
    {
        runtime_set_toast("No saved config");
    }
    else
    {
        runtime_set_toast("Load failed: corrupt config");
    }
    APP_PRINT("[D2][STOR] R_APP_CMD_LOAD_CONFIG result=%d slot=%u seq=%lu\r\n",
              (int) res, (unsigned int) s_snap.save_slot, (unsigned long) s_snap.save_seq);
}

static void runtime_cmd_system_check(void)
{
    runtime_system_check();
}

static void runtime_cmd_ack_error(uint32_t arg)
{
    char msg[40];

    if ((arg >= (uint32_t) s_snap.error_count) || s_snap.errors[arg].acknowledged)
    {
        runtime_set_toast("Already acknowledged");
        return;
    }

    s_snap.errors[arg].acknowledged = true;
    runtime_update_sys_state();
    (void) snprintf(msg, sizeof(msg), "E%03u acknowledged", (unsigned int) s_snap.errors[arg].code);
    runtime_set_toast(msg);
    runtime_record_event(msg);
}

static void runtime_cmd_clear_history(void)
{
    uint32_t read = 0U;
    uint32_t write = 0U;
    uint32_t removed = 0U;

    while (read < (uint32_t) s_snap.error_count)
    {
        if (s_snap.errors[read].acknowledged)
        {
            removed++;
        }
        else
        {
            if (write != read)
            {
                s_snap.errors[write] = s_snap.errors[read];
            }
            write++;
        }
        read++;
    }

    if (removed > 0U)
    {
        while (write < (uint32_t) s_snap.error_count)
        {
            (void) memset(&s_snap.errors[write], 0, sizeof(s_snap.errors[0]));
            write++;
        }
        s_snap.error_count = (uint8_t) (s_snap.error_count - (uint8_t) removed);
        runtime_update_sys_state();
        runtime_record_event("History cleared");
        runtime_set_toast("History cleared");
    }
    else
    {
        runtime_set_toast("Nothing to clear");
    }
}

static void runtime_format_pulse(uint32_t duration_ms, char * buf, size_t cap)
{
    if ((duration_ms >= 1000U) && (0U == (duration_ms % 1000U)))
    {
        (void) snprintf(buf, cap, "%u s", (unsigned int) (duration_ms / 1000U));
    }
    else
    {
        (void) snprintf(buf, cap, "%u ms", (unsigned int) duration_ms);
    }
}

static void runtime_cmd_relay_pulse(uint32_t arg)
{
    uint8_t const     ch  = (uint8_t) (arg & 0x07UL);
    uint32_t const    dur = (arg >> 3U);
    r_app_op_result_t res;
    char              dur_text[16];
    char              msg[40];

    runtime_format_pulse(dur, dur_text, sizeof(dur_text));

    if (s_snap.safety_active)
    {
        runtime_set_toast("Exit safe mode first");
        return;
    }
    if (0U != (s_snap.relay_pulse_mask & (uint8_t) (1U << ch)))
    {
        runtime_set_toast("Relay pulse already active");
        return;
    }
    if (0U != (s_snap.relay_mask & (uint8_t) (1U << ch)))
    {
        runtime_set_toast("Relay is already ON");
        return;
    }

    res = R_APP_Engine_RelayPulse(&s_snap, ch, dur);
    if (R_APP_OP_OK == res)
    {
        (void) snprintf(msg, sizeof(msg), "R%u pulse %s", (unsigned int) (ch + 1U), dur_text);
        runtime_set_toast(msg);
        runtime_record_event(msg);
    }
    else if (R_APP_OP_HW_FAIL == res)
    {
        runtime_report_relay_failure();
    }
    else
    {
        runtime_set_toast("Pulse not available");
    }
}

static void runtime_cmd_relay_pulse_dur(uint32_t arg)
{
    uint8_t const  ch  = (uint8_t) (arg & 0x07UL);
    uint32_t const dur = (arg >> 3U);
    char           dur_text[16];
    char           msg[40];

    if ((ch >= R_APP_RELAY_COUNT) || (0U == dur) || (dur > R_RELAY_SVC_MAX_PULSE_DURATION_MS))
    {
        runtime_set_toast("Invalid pulse duration");
        return;
    }

    s_snap.relay_pulse_ms[ch] = dur;
    s_snap.dirty_settings     = true;
    runtime_format_pulse(dur, dur_text, sizeof(dur_text));
    (void) snprintf(msg, sizeof(msg), "R%u pulse: %s", (unsigned int) (ch + 1U), dur_text);
    runtime_set_toast(msg);
}

static void runtime_cmd_relay_safe_set(uint32_t arg)
{
    uint8_t const     ch       = (uint8_t) ((arg >> 1U) & 0x07UL);
    bool const        safe_on  = (0U != (arg & 1UL));
    r_app_op_result_t res;
    char              msg[40];

    res = R_APP_Engine_RelaySafeSet(&s_snap, ch, safe_on);
    if (R_APP_OP_OK == res)
    {
        (void) snprintf(msg, sizeof(msg), "R%u safe state: %s", (unsigned int) (ch + 1U), safe_on ? "ON" : "OFF");
        s_snap.dirty_settings = true;
        runtime_set_toast(msg);
        runtime_record_event(msg);
        APP_PRINT("[APP] Relay safe state: R%u -> %s\r\n", (unsigned int) (ch + 1U), safe_on ? "ON" : "OFF");
    }
    else
    {
        runtime_report_relay_failure();
    }
}

static void runtime_cmd_safety_set(uint32_t arg)
{
    bool const        want = (0U != arg);
    r_app_op_result_t res;

    if (want == s_snap.safety_active)
    {
        runtime_set_toast(want ? "Safe mode already active" : "Safe mode already off");
        return;
    }

    res = R_APP_Engine_SafetySet(&s_snap, want);
    if (R_APP_OP_OK == res)
    {
        runtime_set_toast(want ? "Safe mode applied" : "Safe mode released");
        runtime_record_event(want ? "Safe mode applied" : "Safe mode released");
    }
    else
    {
        runtime_report_relay_failure();
    }
}

static void runtime_drain_commands(void)
{
    r_app_cmd_item_t item;

    while (runtime_cmd_pop(&item))
    {
        switch (item.cmd)
        {
            case R_APP_CMD_NONE:
            {
                break;
            }

            case R_APP_CMD_RELAY_MANUAL:
            {
                uint8_t const ch = (uint8_t) ((item.arg >> 1U) & 0x07UL);
                bool const    on = (0U != (item.arg & 1UL));
                r_app_op_result_t const res = R_APP_Engine_RelayManual(&s_snap, ch, on);
                char msg[40];

                if (R_APP_OP_OK == res)
                {
                    (void) snprintf(msg, sizeof(msg), "R%u %s: %s",
                                    (unsigned int) (ch + 1U),
                                    s_snap.relay_name[ch],
                                    on ? "ON" : "OFF");
                    runtime_set_toast(msg);
                    runtime_record_event(msg);
                }
                else if ((R_APP_OP_INVALID == res) && s_snap.safety_active)
                {
                    runtime_set_toast("Exit safe mode first");
                }
                else
                {
                    runtime_report_relay_failure();
                }
                APP_PRINT("[APP] Relay manual: R%u -> %s\r\n", (unsigned int) (ch + 1U), on ? "ON" : "OFF");
                break;
            }

            case R_APP_CMD_RELAY_PULSE:
            {
                runtime_cmd_relay_pulse(item.arg);
                break;
            }

            case R_APP_CMD_RELAY_PULSE_DUR:
            {
                runtime_cmd_relay_pulse_dur(item.arg);
                break;
            }

            case R_APP_CMD_RELAY_SAFE_SET:
            {
                runtime_cmd_relay_safe_set(item.arg);
                break;
            }

            case R_APP_CMD_SAFETY_SET:
            {
                runtime_cmd_safety_set(item.arg);
                break;
            }

            case R_APP_CMD_PROGRAM_START:
            {
                runtime_cmd_program_start(item.arg);
                break;
            }

            case R_APP_CMD_PROGRAM_STOP:
            {
                runtime_cmd_program_stop(item.arg);
                break;
            }

            case R_APP_CMD_PROGRAM_TOGGLE_ENABLE:
            {
                runtime_cmd_program_toggle(item.arg);
                break;
            }

            case R_APP_CMD_SCHEDULE_SET:
            {
                uint8_t const relay = (uint8_t) (item.arg & 0x07UL);
                uint8_t const slot  = (uint8_t) ((item.arg >> 3U) & 0x03UL);
                uint8_t const field = (uint8_t) ((item.arg >> 5U) & 0x07UL);
                uint8_t const value = (uint8_t) ((item.arg >> 8U) & 0xFFUL);

                if ((slot < R_APP_MAX_SCHEDULES) && (field < (uint8_t) R_APP_SCHED_FIELD_COUNT))
                {
                    R_APP_Engine_ScheduleSet(&s_snap, relay, slot, (r_app_sched_field_t) field, value);
                    s_snap.dirty_program = true;
                    R_APP_Engine_Tick(&s_snap, true, 0U);
                }
                break;
            }

            case R_APP_CMD_AI_TEST:
            case R_APP_CMD_AI_VIEW_RULES:
            case R_APP_CMD_AI_RECONNECT:
            case R_APP_CMD_AI_TOGGLE_ENABLE:
            case R_APP_CMD_AI_SET_ALGORITHM:
            {
                runtime_cmd_ai(item.arg, item.cmd);
                break;
            }

            case R_APP_CMD_AI_RULE_SET:
            {
                runtime_cmd_ai_rule_set(item.arg);
                break;
            }

            case R_APP_CMD_PID_SET:
            {
                runtime_cmd_pid_set(item.arg);
                break;
            }

            case R_APP_CMD_PID_GAIN_SELECT:
            {
                runtime_cmd_pid_gain_select(item.arg);
                break;
            }

            case R_APP_CMD_PID_GAIN_VALUE:
            {
                runtime_cmd_pid_gain_value(item.arg);
                break;
            }

            case R_APP_CMD_PID_AUTOTUNE:
            {
                runtime_cmd_pid_autotune(item.arg);
                break;
            }

            case R_APP_CMD_SAVE_CONFIG:
            {
                runtime_cmd_save_config(item.arg);
                break;
            }

            case R_APP_CMD_LOAD_CONFIG:
            {
                runtime_cmd_load_config();
                break;
            }

            case R_APP_CMD_SYSTEM_CHECK:
            {
                runtime_cmd_system_check();
                break;
            }

            case R_APP_CMD_ACK_ERROR:
            {
                runtime_cmd_ack_error(item.arg);
                break;
            }

            case R_APP_CMD_CLEAR_HISTORY:
            {
                runtime_cmd_clear_history();
                break;
            }

            case R_APP_CMD_RTC_SET:
            {
                runtime_handle_rtc_set();
                break;
            }

            case R_APP_CMD_SYSTEM_RESTART:
            {
                runtime_do_reset(false);
                break;
            }

            case R_APP_CMD_FACTORY_RESET:
            {
                runtime_do_reset(true);
                break;
            }

            case R_APP_CMD_SET_LANGUAGE:
            {
                /* UI language switch from Settings; dirty flag makes Save Settings persist the choice. */
                s_snap.language      = (0U != item.arg) ? R_APP_LANG_TW : R_APP_LANG_EN;
                s_snap.dirty_settings = true;
                break;
            }

            case R_APP_CMD_AI_LEARN:
            {
                uint32_t const id = (0U != item.arg) ? item.arg : (uint32_t) s_rt.ai_next_learn_id;

                if (!s_rt.ai_ready || (0U == id) || (id > 255U))
                {
                    runtime_set_toast("AI not connected");
                }
                else if (R_HUSKY_STATUS_OK == R_HUSKY_SVC_Learn((uint16_t) id))
                {
                    s_rt.ai_next_learn_id = (uint8_t) ((id >= 255U) ? 1U : (id + 1U));
                    runtime_set_toast("Object learned");
                    APP_PRINT("[APP] HuskyLens object learned as ID %u\r\n", (unsigned int) id);
                }
                else
                {
                    runtime_set_toast("Learn failed");
                }
                break;
            }

            case R_APP_CMD_AI_FORGET:
            {
                if (!s_rt.ai_ready)
                {
                    runtime_set_toast("AI not connected");
                }
                else if (R_HUSKY_STATUS_OK == R_HUSKY_SVC_Forget())
                {
                    s_rt.ai_next_learn_id = 1U;
                    runtime_set_toast("Learned objects cleared");
                }
                else
                {
                    runtime_set_toast("Forget failed");
                }
                break;
            }

            case R_APP_CMD_WIFI_START_AP:
            {
                s_rt.wifi_action = R_APP_WIFI_ACTION_START_AP;
                break;
            }

            case R_APP_CMD_WIFI_CONNECT_WPS:
            {
                s_rt.wifi_action = R_APP_WIFI_ACTION_CONNECT_WPS;
                break;
            }

            case R_APP_CMD_WIFI_DISCONNECT:
            {
                s_rt.wifi_action = R_APP_WIFI_ACTION_DISCONNECT;
                break;
            }

            case R_APP_CMD_SET_DEVICE_NAME:
            {
                if (s_rt.pending_name_valid)
                {
                    runtime_copy_str(s_snap.device_name, sizeof(s_snap.device_name), s_rt.staged_name);
                    s_snap.dirty_settings   = true;
                    s_rt.pending_name_valid = false;
                }
                break;
            }

            case R_APP_CMD_SET_RELAY_NAME:
            {
                uint8_t const ch = (uint8_t) item.arg;

                if (s_rt.pending_name_valid && (ch < R_APP_RELAY_COUNT))
                {
                    runtime_copy_str(s_snap.relay_name[ch], sizeof(s_snap.relay_name[ch]), s_rt.staged_name);
                    s_snap.dirty_settings   = true;
                    s_rt.pending_name_valid = false;
                }
                break;
            }

            default:
            {
                APP_PRINT("[APP] Unknown command %u\r\n", (unsigned int) item.cmd);
                break;
            }
        }
    }
}

/***********************************************************************************************************************
 * Private functions: service bring-up
 **********************************************************************************************************************/

static void runtime_fill_sys_info(void)
{
    r_sys_svc_info_t info;
    char             reason[24];
    uint32_t         i;

    (void) memset(&info, 0, sizeof(info));
    if (FSP_SUCCESS != R_SYS_SVC_GetInfo(&info))
    {
        return;
    }

    (void) snprintf(s_snap.fw_version, sizeof(s_snap.fw_version), "V%u.%u.%u",
                    (unsigned int) info.fw_major,
                    (unsigned int) info.fw_minor,
                    (unsigned int) info.fw_patch);

    for (i = 0U; i < 8U; i++)
    {
        (void) snprintf(&s_snap.mcu_uid[i * 2U], sizeof(s_snap.mcu_uid) - (i * 2U), "%02X",
                        (unsigned int) info.uid.bytes[i]);
    }

    runtime_copy_str(reason, sizeof(reason), R_SYS_SVC_ResetReasonToString(info.reset_reason));
    runtime_copy_str(s_snap.reset_reason, sizeof(s_snap.reset_reason), reason);
}

static bool runtime_service_inits(void)
{
    fsp_err_t        err;
    r_rtc_status_t   rtc_status;

    /* System service: uptime, firmware identity, reset cause, MCU UID, pre-reset safety hook. */
    err            = R_SYS_SVC_Init();
    s_rt.sys_ready = (FSP_SUCCESS == err);
    if (s_rt.sys_ready)
    {
        runtime_fill_sys_info();
        APP_PRINT("[APP] Reset reason: %s\r\n", s_snap.reset_reason);
        (void) R_SYS_SVC_RegisterPreResetCallback(runtime_pre_reset_cb);
    }
    else
    {
        APP_PRINT("[APP] R_SYS_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
    }

    /* Relay service: R_RELAY_SVC_Process() must run every loop for timed pulses. */
    err              = R_RELAY_SVC_Init();
    s_rt.relay_ready = (FSP_SUCCESS == err);
    if (!s_rt.relay_ready)
    {
        APP_PRINT("[APP] R_RELAY_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
    }

    /* Physical buttons (7 keys): polled every loop, consumed by the UI adapter. */
#if (APP_INPUT_BTN_ENABLED != 0)
    err            = R_BTN_SVC_Init();
    s_rt.btn_ready = (FSP_SUCCESS == err);
    if (!s_rt.btn_ready)
    {
        APP_PRINT("[APP] R_BTN_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
    }
#else
    s_rt.btn_ready = false;
    APP_PRINT("[APP] Buttons disabled by APP_INPUT_MODE_SELECT (touch-only UI)\r\n");
#endif

    /* Digital inputs X1..X12 (optional service; absent pins leave input rules inactive). */
    err              = R_IOPIN_SVC_Init();
    s_rt.iopin_ready = (FSP_SUCCESS == err);
    if (!s_rt.iopin_ready)
    {
        APP_PRINT("[APP] R_IOPIN_SVC_Init failed: 0x%X (input rules inactive)\r\n", (unsigned int) err);
    }

    /* DS1307/DS3231 RTC on IIC0 (P400/P401) matches schematic Smart_Relay_v2.pdf. */
    rtc_status     = R_RTC_SVC_Init();
    s_rt.rtc_ready = (R_RTC_STATUS_OK == rtc_status);
    if (s_rt.rtc_ready)
    {
        s_rt.rtc_valid = R_RTC_SVC_IsTimeValid();
        if (s_rt.rtc_valid)
        {
            runtime_rtc_poll();
        }
        else
        {
            APP_PRINT("[APP] RTC oscillator halted / time not set: clock shows --:--\r\n");
            runtime_add_error(R_APP_ERR_CODE_RTC_NOT_SET,
                              "RTC clock not set",
                              "Set Date & Time in Settings or check CR2032");
        }
    }
    else
    {
        APP_PRINT("[APP] R_RTC_SVC_Init failed: status=%d\r\n", (int) rtc_status);
        runtime_add_error(R_APP_ERR_CODE_RTC_NO_RESPONSE,
                          "RTC not responding",
                          "Check DS1307 on IIC0");
    }

    return s_rt.sys_ready || s_rt.relay_ready || s_rt.btn_ready || s_rt.rtc_ready;
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Bootstraps snapshot/storage, display+LVGL, services and GENIE, then enables the external watchdog.
 **********************************************************************************************************************/

bool R_APP_Runtime_Init(void)
{
    fsp_err_t err;

    (void) memset(&s_rt, 0, sizeof(s_rt));
    runtime_snapshot_init();
    R_APP_SM_Init(&s_snap);
    (void) R_APP_SM_Transition(R_APP_SM_EVT_INIT_START, "runtime init");
    R_APP_SM_Sync(&s_snap);
    R_APP_Engine_Init(&s_snap);
    R_APP_Storage_Init(&s_snap);

    /* [D2-STOR-003] Restore saved A/B configuration from Data Flash (first boot keeps compiled defaults). */
    {
        r_app_storage_result_t const boot_res = R_APP_Storage_BootLoad(&s_snap);
        if (R_APP_STORAGE_OK == boot_res)
        {
            APP_PRINT("[APP] Boot config restored: P:%c#%lu S:%c#%lu\r\n",
                      (R_APP_STORAGE_SLOT_NONE == s_snap.prog_save_slot) ? '-' :
                      ((0U == s_snap.prog_save_slot) ? 'A' : 'B'),
                      (unsigned long) s_snap.prog_save_seq,
                      (R_APP_STORAGE_SLOT_NONE == s_snap.settings_save_slot) ? '-' :
                      ((0U == s_snap.settings_save_slot) ? 'A' : 'B'),
                      (unsigned long) s_snap.settings_save_seq);
        }
        else if (R_APP_STORAGE_INVALID == boot_res)
        {
            APP_PRINT("[APP] Stored config invalid: keeping defaults (see [D2][STOR] log)\r\n");
        }
        if (s_snap.prog_selected >= s_snap.prog_count)
        {
            s_snap.prog_selected = 0U;
        }
        if ((0U == s_snap.prog_count) || (s_snap.prog_running >= s_snap.prog_count))
        {
            s_snap.prog_running = 0U;
        }
    }

    /* 1. Display + LVGL first so the UI is visible as early as possible. */
    err = R_DISPLAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[APP] R_DISPLAY_SVC_Init failed: 0x%X (LVGL needs the panel first)\r\n", (unsigned int) err);
        (void) R_APP_SM_Transition(R_APP_SM_EVT_ERROR, "display init failed");
        R_APP_SM_Sync(&s_snap);
        return false;
    }

    /* Apply the persisted 4-corner touch calibration before LVGL starts reading the panel. */
    (void) R_DISPLAY_SVC_TouchCalibrationLoad();

    lvgl_port_init();
    lvgl_port_handler(R_APP_RUNTIME_STEP_MS); /* first frame, ui_init() already loaded HOME */
    R_UI_Adapter_Init();

    /* 2. Service layer: every service is optional, a failure only raises a warning. */
    (void) runtime_service_inits();

    /* 3. GENIE PC-LINK transport (RS485 19200 + USB raw tap): non-fatal, sole poller of both transports. */
    if (!R_APP_Genie_Init())
    {
        APP_PRINT("[APP] GENIE transport init failed (RS485+USB down); UI unaffected\r\n");
    }

    s_rt.initialized   = true;
    s_rt.ai_boot_ms    = R_APP_AI_BOOT_DELAY_MS;
    s_rt.ai_next_learn_id = 1U;
    s_rt.ai_poll_ms    = 0U;
    s_rt.ui_refresh_ms = 0U;
    s_rt.loop_tick_ms  = lvgl_port_get_tick_ms();
    s_rt.wdt_poll_ms   = s_rt.loop_tick_ms;

    /* First schedule evaluation + "next action" strings with whatever clock we have right now. */
    R_APP_Engine_Tick(&s_snap, true, 0U);
    s_rt.prev_clock_valid = s_snap.rtc_valid;
    s_rt.prev_minute      = s_snap.minute;

    (void) R_APP_SM_Transition(R_APP_SM_EVT_INIT_DONE, "runtime ready");
    R_APP_SM_Sync(&s_snap);

    /* Runtime is fully initialized: enable the external 0.2 s hardware watchdog and log the state. */
    R_WDT_EXT_Enable();
    APP_PRINT("[D2][WDT] external WDT enabled (P206=1, P205 pulse every %u ms, timeout ~200 ms)\r\n",
              (unsigned int) 50U);

    APP_PRINT("[APP] Runtime ready: sys=%u relay=%u btn=%u rtc=%u(valid=%u) ai=%u fw=%s\r\n",
              (unsigned int) s_rt.sys_ready,
              (unsigned int) s_rt.relay_ready,
              (unsigned int) s_rt.btn_ready,
              (unsigned int) s_rt.rtc_ready,
              (unsigned int) s_snap.rtc_valid,
              (unsigned int) s_snap.ai_count,
              s_snap.fw_version);

    R_UI_Adapter_Refresh();
    return true;
}

/*******************************************************************************************************************//**
 * @brief Runs one 5 ms cooperative iteration (commands, storage job, transports, services, AI/RTC, engine, LVGL).
 **********************************************************************************************************************/

/* ADC AN000 (P000/Arduino A0) poll for the PID process variable: single-shot 12-bit
 * conversion every 100 ms, scaled to the TP02 0..4000 count range into the snapshot.
 * Bare-register driver (no FSP r_adc module in this configuration); reference VDREFH/AVCC. */
static void runtime_adc_poll(void)
{
    static bool     adc_inited = false;
    static bool     adc_polled = false;
    static uint32_t adc_last_ms = 0U;
    uint32_t        guard;
    uint16_t        raw;

    if (!adc_inited)
    {
        R_SYSTEM->PRCR = (uint16_t) 0xA501U; /* unlock PRC0 (module-stop registers) */
        R_MSTP->MSTPCRD &= ~(1UL << 16);     /* release ADC0 module stop */
        R_SYSTEM->PRCR = (uint16_t) 0xA500U; /* relock */
        R_ADC0->ADANSA[0] = 0x0001U;         /* group A: AN000 only */
        R_ADC0->ADCER_b.ADPRC = 3U;          /* 12-bit accuracy */
        adc_inited = true;
    }

    if (adc_polled && ((s_rt.now_ms - adc_last_ms) < 100U))
    {
        return;
    }
    adc_last_ms = s_rt.now_ms;
    adc_polled  = true;

    R_ADC0->ADCSR |= 0x8000U; /* ADST: start single scan */

    guard = 200000U;
    while ((0U == R_ADC0->ADREF_b.ADSCACT) && (0U != guard))
    {
        guard--;
    }
    if (0U == guard)
    {
        s_snap.adc_pv_valid = false;
        return;
    }

    guard = 200000U;
    while ((0U != R_ADC0->ADREF_b.ADSCACT) && (0U != guard))
    {
        guard--;
    }
    if (0U == guard)
    {
        s_snap.adc_pv_valid = false;
        return;
    }

    raw                 = (uint16_t) (R_ADC0->ADDR[0] & 0x0FFFU);
    s_snap.adc_pv_counts = (int32_t) (((uint32_t) raw * 4000U) / 4095U);
    s_snap.adc_pv_valid  = true;
}

void R_APP_Runtime_Loop5ms(void)
{
    uint32_t const now = lvgl_port_get_tick_ms();
    uint32_t       elapsed;
    bool           clock_changed;

    if (!s_rt.initialized)
    {
        return;
    }

    /* Real elapsed time from the SysTick/LVGL tick; clamp stalls so timers do not jump after a long ISR/blocking op. */
    elapsed = (uint32_t) (now - s_rt.loop_tick_ms);
    if (0U == elapsed)
    {
        elapsed = 1U;
    }
    if (elapsed > 100U)
    {
        elapsed = 100U;
    }
    s_rt.loop_tick_ms = now;
    s_rt.now_ms += elapsed;

    /* Keep the external hardware watchdog alive (P205 edge every ~50 ms). */
    R_WDT_EXT_Service();

    /* Refresh internal FSP WDT (~210 ms) as secondary layer; 50 ms cadence is above 10 ms guard. */
    if (s_rt.sys_ready && ((uint32_t) (now - s_rt.wdt_poll_ms) >= 50U))
    {
        s_rt.wdt_poll_ms = now;
        (void) R_SYS_SVC_WdtRefresh();
    }

    /* UI commands queued since the previous iteration. */
    runtime_drain_commands();

    /* Advance non-blocking Data Flash save job (one 64-byte chunk per loop). */
    runtime_storage_process();

    /* GENIE PC-LINK dispatcher: polls RS485/USB once per loop (sole poller) and posts product commands
     * through the runtime queue above (drained on the next iteration). */
    R_APP_Genie_Process(elapsed);

    /* Physical buttons. */
    if (s_rt.btn_ready)
    {
        r_btn_svc_output_t btn_output;

        (void) memset(&btn_output, 0, sizeof(btn_output));
        if (FSP_SUCCESS == R_BTN_SVC_Process(elapsed, &btn_output))
        {
            s_rt.btn_pending |= btn_output.actions;
        }
    }

    /* Relay outputs: pulses auto-release inside Process(); read back the real output state. */
    if (s_rt.relay_ready)
    {
        r_relay_svc_status_t relay_status;

        (void) memset(&relay_status, 0, sizeof(relay_status));
        if (FSP_SUCCESS == R_RELAY_SVC_Process(elapsed, &relay_status))
        {
            s_snap.relay_mask       = (uint8_t) (relay_status.active_mask & 0xFFUL);
            s_snap.relay_pulse_mask = (uint8_t) (relay_status.pulsing_mask & 0xFFUL);
        }
    }

    /* System uptime. */
    if (s_rt.sys_ready)
    {
        r_sys_svc_status_t sys_status;

        (void) memset(&sys_status, 0, sizeof(sys_status));
        if (FSP_SUCCESS == R_SYS_SVC_Process(elapsed, &sys_status))
        {
            s_snap.uptime_s = sys_status.uptime_sec;
        }
    }

    /* AI module: boot probe after the first frame, periodic query while connected, and silent hot-plug
     * re-probe while offline so plugging/unplugging the camera updates the UI without a reset. */
    if ((0U < s_snap.ai_count) && s_snap.ai[0].enabled)
    {
        if (!s_rt.ai_started)
        {
            if (s_rt.now_ms >= s_rt.ai_boot_ms)
            {
                runtime_ai_connect(false, false);
            }
        }
        else
        {
            uint32_t const ai_period = s_rt.ai_ready ? R_APP_AI_POLL_PERIOD_MS : R_APP_AI_RECONNECT_PERIOD_MS;

            if ((s_rt.now_ms - s_rt.ai_poll_ms) >= ai_period)
            {
                if (s_rt.ai_ready)
                {
                    s_rt.ai_poll_ms = s_rt.now_ms;
                    (void) runtime_ai_query(false);
                }
                else
                {
                    runtime_ai_connect(false, true);
                }
            }
        }
    }

    /* Wi-Fi: execute a pending on-demand bring-up action, otherwise poll transparent RX (bounded). */
    runtime_wifi_process();

    /* RTC once per second. */
    runtime_adc_poll();

    if (s_rt.rtc_ready && ((s_rt.now_ms - s_rt.rtc_poll_ms) >= R_APP_RUNTIME_RTC_PERIOD_MS))
    {
        s_rt.rtc_poll_ms = s_rt.now_ms;
        runtime_rtc_poll();
    }

    /* Digital inputs X1..X12 (level + rising/falling masks for PLC rules). */
    if (s_rt.iopin_ready)
    {
        r_iopin_svc_output_t in_status;

        (void) memset(&in_status, 0, sizeof(in_status));
        if (FSP_SUCCESS == R_IOPIN_SVC_Process(elapsed, &in_status))
        {
            s_snap.input_mask    = in_status.active_mask;
            s_snap.input_rising  = in_status.rising_mask;
            s_snap.input_falling = in_status.falling_mask;
            s_snap.input_ready   = true;
        }
    }

    /* Weekly schedule engine (recomputes "next action" when the minute or RTC validity changed). */
    clock_changed = (s_snap.rtc_valid != s_rt.prev_clock_valid) || (s_snap.minute != s_rt.prev_minute);
    if (clock_changed)
    {
        s_rt.prev_clock_valid = s_snap.rtc_valid;
        s_rt.prev_minute      = s_snap.minute;
    }
    R_APP_Engine_Tick(&s_snap, clock_changed, elapsed);

    /* Keep the application state machine in sync (RUN <-> SAFE) and publish state to snapshot. */
    R_APP_SM_Sync(&s_snap);

    /* Toast countdown. */
    if (s_snap.toast_ms > 0U)
    {
        s_snap.toast_ms = (s_snap.toast_ms > elapsed) ? (uint16_t) (s_snap.toast_ms - elapsed) : 0U;
    }

    /* Physical buttons -> UI navigation / selection (may post commands for the next iteration). */
    R_UI_Adapter_ProcessInput();

    /* LVGL task handler; SysTick feeds the LVGL tick in real time. */
    lvgl_port_handler(elapsed);

    /* Snapshot -> labels every 200 ms (adapter skips unchanged text/colours). */
    if ((s_rt.now_ms - s_rt.ui_refresh_ms) >= R_APP_RUNTIME_UI_PERIOD_MS)
    {
        s_rt.ui_refresh_ms = s_rt.now_ms;
        R_UI_Adapter_Refresh();
    }
}

/*******************************************************************************************************************//**
 * @brief Queues a UI/runtime command for the next loop iteration (false when full or uninitialized).
 **********************************************************************************************************************/

bool R_APP_Runtime_PostCommand(r_app_cmd_t cmd, uint32_t arg)
{
    r_app_cmd_item_t * item;

    if (!s_rt.initialized)
    {
        return false;
    }

    if (s_rt.cmd_count >= R_APP_CMD_QUEUE_SIZE)
    {
        if (!s_rt.cmd_drop_reported)
        {
            s_rt.cmd_drop_reported = true;
            APP_PRINT("[APP] CMD queue full - dropped cmd=%u arg=%lu\r\n",
                      (unsigned int) cmd, (unsigned long) arg);
            runtime_set_toast("System busy - try again");
        }
        return false;
    }

    item          = &s_rt.cmd_queue[s_rt.cmd_tail];
    item->cmd     = cmd;
    item->arg     = arg;
    s_rt.cmd_tail = (uint8_t) ((s_rt.cmd_tail + 1U) % R_APP_CMD_QUEUE_SIZE);
    s_rt.cmd_count++;
    return true;
}

/*******************************************************************************************************************//**
 * @brief Returns a read-only pointer to the runtime snapshot.
 **********************************************************************************************************************/

r_app_snapshot_t const * R_APP_Runtime_GetSnapshot(void)
{
    return &s_snap;
}

/*******************************************************************************************************************//**
 * @brief Returns and clears pending physical-button actions collected by the runtime.
 **********************************************************************************************************************/

uint32_t R_APP_Runtime_ConsumeButtonActions(void)
{
    uint32_t const actions = s_rt.btn_pending;

    s_rt.btn_pending = 0U;
    return actions;
}

/*******************************************************************************************************************//**
 * @brief Shows a transient footer toast message in the snapshot.
 **********************************************************************************************************************/

void R_APP_Runtime_ShowToast(char const * msg)
{
    if (NULL != msg)
    {
        runtime_set_toast(msg);
    }
}

/*******************************************************************************************************************//**
 * @brief Stages a date/time value for the next RTC_SET command.
 **********************************************************************************************************************/

bool R_APP_Runtime_StageDateTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute)
{
    if ((year < 2000U) || (year > 2099U) || (month < 1U) || (month > 12U) || (day < 1U) || (day > 31U) ||
        (hour > 23U) || (minute > 59U))
    {
        return false;
    }

    s_rt.dt_year          = year;
    s_rt.dt_month         = month;
    s_rt.dt_day           = day;
    s_rt.dt_hour          = hour;
    s_rt.dt_minute        = minute;
    s_rt.pending_dt_valid = true;
    return true;
}

/*******************************************************************************************************************//**
 * @brief Stages a device/relay name for the next SET_DEVICE_NAME / SET_RELAY_NAME command.
 **********************************************************************************************************************/

bool R_APP_Runtime_StageName(char const * name)
{
    size_t len;
    size_t i;

    if (NULL == name)
    {
        return false;
    }

    len = strlen(name);
    while ((len > 0U) && (' ' == name[len - 1U]))
    {
        len--;
    }
    if ((0U == len) || (len >= R_APP_NAME_LEN))
    {
        return false;
    }
    for (i = 0U; i < len; i++)
    {
        uint8_t const c = (uint8_t) name[i];

        if ((c < 32U) || (c > 126U))
        {
            return false;
        }
    }

    (void) memcpy(s_rt.staged_name, name, len);
    s_rt.staged_name[len]   = '\0';
    s_rt.pending_name_valid = true;

    return true;
}

/*******************************************************************************************************************//**
 * @brief Selects the program index shown in the UI.
 **********************************************************************************************************************/

bool R_APP_Runtime_SelectProgram(uint8_t index)
{
    if ((0U == s_snap.prog_count) || (index >= s_snap.prog_count) || (index >= R_APP_MAX_PROGRAMS))
    {
        return false;
    }

    s_snap.prog_selected = index;
    return true;
}

/*******************************************************************************************************************//**
 * @brief Selects the AI module index shown in the UI.
 **********************************************************************************************************************/

bool R_APP_Runtime_SelectAi(uint8_t index)
{
    if ((0U == s_snap.ai_count) || (index >= s_snap.ai_count) || (index >= R_APP_MAX_AI_MODULES))
    {
        return false;
    }

    s_snap.ai_selected = index;
    return true;
}
