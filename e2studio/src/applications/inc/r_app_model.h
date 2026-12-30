/*******************************************************************************************************************//**
 * @file r_app_model.h
 * @brief Shared data model (snapshot, limits, enums) for the Smart AI Relay application runtime and UI adapter.
 *
 * @details
 *  - The runtime owns one static r_app_snapshot_t instance and exposes it read-only to the UI adapter.
 *  - All strings are fixed-size arrays (no malloc); the complete snapshot is a few KB of .bss.
 *  - Limits follow the Smart AI Relay UI specification (NOTE PDF): 8 relays, 20..50 programs, 20 blocks per program,
 *    2..3 weekly schedules per relay, up to 4 AI modules, 16 recent error entries.
 **********************************************************************************************************************/

#ifndef R_APP_MODEL_H_
#define R_APP_MODEL_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define R_APP_RELAY_COUNT           (8U)   /**< Number of relay outputs on the board. */
#define R_APP_MAX_PROGRAMS          (20U)  /**< Program slots kept in RAM (spec allows 20..50). */
#define R_APP_MAX_BLOCKS            (20U)  /**< WHEN-IF-THEN blocks per program. */
#define R_APP_MAX_SCHEDULES         (3U)   /**< Weekly schedules per relay (spec: 2..3). */
#define R_APP_MAX_AI_MODULES        (4U)   /**< AI module slots (HuskyLens first). */
#define R_APP_MAX_AI_RULES          (8U)   /**< Editable AI -> relay rules (WHEN/IF/THEN blocks). */
#define R_APP_MAX_PID_RULES         (2U)   /**< PID control rules (TP02 F13-style, phase 1: RAM/session only). */
#define R_APP_AI_RULE_ID_ANY        (0xFFFFU) /**< Rule matches any detected block target. */
#define R_APP_AI_RULE_MIN_COUNT_MAX (32U)  /**< Maximum matching detections required (HuskyLens max results). */
#define R_APP_AI_RULE_PULSE_MAX_MS  (3600000U) /**< Maximum AI-rule pulse duration (matches relay service). */

/* Rule trigger selectors packed into r_ai_rule_t.match_id (AI IDs 0..255 and R_APP_AI_RULE_ID_ANY keep 16-bit IDs). */
#define R_APP_RULE_TARGET_INPUT_LEVEL   (0x1000U) /**< + X index 0..11: input active (level). */
#define R_APP_RULE_TARGET_INPUT_RISING  (0x1100U) /**< + X index: input rising edge. */
#define R_APP_RULE_TARGET_INPUT_FALLING (0x1200U) /**< + X index: input falling edge. */
#define R_APP_RULE_TARGET_INPUT_OFF     (0x1300U) /**< + X index: input inactive (level NOT). */
#define R_APP_RULE_TARGET_TIMER         (0x2000U) /**< + preset 0..5: 1/2/5/10/30/60 s periodic window. */
#define R_APP_RULE_TARGET_COUNTER       (0x3000U) /**< + X index: count X rising edges until min_count. */
#define R_APP_RULE_TARGET_AI_COUNT      (0x4000U) /**< Cumulative AI product count (all BLOCKs seen since connect/model switch); compare vs compare_value/min_count. */
#define R_APP_RULE_INPUT_COUNT          (12U)
#define R_APP_RULE_TIMER_COUNT          (6U)
#define R_APP_ERR_LOG_SIZE          (16U)  /**< Recent error ring buffer size. */
#define R_APP_NAME_LEN              (24U)  /**< Buffer size for names (device/program/AI/relay). */
#define R_APP_TEXT_LEN              (32U)  /**< Buffer size for short reason/error/action text. */
#define R_APP_EVENT_LEN             (48U)  /**< Buffer size for the Home "Last Event" text. */
#define R_APP_TOAST_LEN             (40U)  /**< Buffer size for the transient footer toast text. */
#define R_APP_TOAST_MS              (2000U)/**< Toast display duration in milliseconds. */
#define R_APP_AI_NONE               (0xFFU) /**< r_ai_info_t.action_relay sentinel: no relay bound. */

/* UI languages selectable in Settings > Language (persisted with the Settings record). */
#define R_APP_LANG_EN               (0U)   /**< UI in English. */
#define R_APP_LANG_TW               (1U)   /**< UI in Traditional Chinese (Taiwan). */

/* Error codes shown as "E<code>" on the Diagnostics screen. */
#define R_APP_ERR_CODE_RTC_NO_RESPONSE  (100U) /**< E100: DS1307 did not answer on IIC1. */
#define R_APP_ERR_CODE_RTC_NOT_SET      (101U) /**< E101: DS1307 oscillator halted / time invalid. */
#define R_APP_ERR_CODE_RTC_READ_FAIL    (102U) /**< E102: repeated R_RTC_SVC_GetDateTime() failures. */
#define R_APP_ERR_CODE_AI_LOST          (201U) /**< E201: AI module connection lost / offline. */

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/** Relay control source; lower value = higher priority in the relay arbiter. */
typedef enum e_r_src
{
    R_SRC_SAFETY = 0, /**< Fault / safe state / emergency stop. */
    R_SRC_MANUAL,     /**< User: Relay Control screen, physical buttons, Web App manual. */
    R_SRC_RULE,       /**< AI Rule + Program (WHEN-IF-THEN). */
    R_SRC_SCHEDULE,   /**< Weekly Schedule. */
    R_SRC_COUNT
} r_src_t;

/** Program state shown on Programs / Program Details (colour coded in the UI adapter). */
typedef enum e_r_pgm_state
{
    PGM_UNCONFIGURED = 0, /**< Empty slot. */
    PGM_READY,            /**< Configured and allowed to run. */
    PGM_RUNNING,          /**< Active. */
    PGM_STOPPED,          /**< Stopped (manually or because a dependency such as AI was lost). */
    PGM_DISABLED,         /**< Disabled by the user. */
    PGM_ERROR             /**< Runtime error. */
} r_pgm_state_t;

/** AI module connection state. */
typedef enum e_r_ai_state
{
    AI_NOT_CONFIGURED = 0,
    AI_OFFLINE,
    AI_CONNECTING,
    AI_CONNECTED
} r_ai_state_t;

/** Wi-Fi / network state. */
typedef enum e_r_net_state
{
    NET_NOT_CONFIGURED = 0,
    NET_DISCONNECTED,
    NET_CONNECTING,
    NET_CONNECTED
} r_net_state_t;

/** Overall system state shown on Home and Status. */
typedef enum e_r_sys_state
{
    SYS_READY = 0,
    SYS_WARNING,
    SYS_ERROR
} r_sys_state_t;

/** Application lifecycle state machine (D1-SM-001; centralized in r_app_state_machine.c). */
typedef enum e_r_app_sm_state
{
    R_APP_SM_BOOT = 0, /**< After reset, before runtime init starts. */
    R_APP_SM_INIT,     /**< Display/LVGL/storage/services bring-up. */
    R_APP_SM_RUN,      /**< Normal 5 ms cooperative runtime loop. */
    R_APP_SM_SAFE,     /**< Safety/safe-mode active (relays forced to safe mask). */
    R_APP_SM_ERROR,    /**< Fatal init/runtime error; requires reset. */
    R_APP_SM_RESET,    /**< Reset requested (restart/factory reset); WDT disabled. */
    R_APP_SM_STATE_COUNT
} r_app_sm_state_t;

/** One weekly schedule slot for a relay. */
typedef struct st_r_schedule
{
    uint8_t days_mask; /**< bit0 = Monday .. bit6 = Sunday (bit7 unused). */
    uint8_t on_h;      /**< ON hour   [0..23]. */
    uint8_t on_m;      /**< ON minute [0..59]. */
    uint8_t off_h;     /**< OFF hour   [0..23]. */
    uint8_t off_m;     /**< OFF minute [0..59]. */
    bool    enabled;   /**< Slot enabled. */
} r_schedule_t;

/** Program summary displayed on the Programs list / Program Details screens. */
typedef struct st_r_program_info
{
    char           name[R_APP_NAME_LEN]; /**< Program name, e.g. "Office Mode". */
    r_pgm_state_t  state;
    bool           uses_ai;              /**< Program depends on an AI module. */
    bool           enabled;              /**< User enable flag. */
    uint8_t        relay_mask;           /**< Relays controlled by the program. */
    uint8_t        rule_count;           /**< Number of WHEN-IF-THEN rules. */
    char           schedule_text[24];    /**< e.g. "Mon-Fri 08:00-18:00". */
    char           last_run_text[16];    /**< e.g. "Today 08:00". */
    char           reason[R_APP_TEXT_LEN];/**< Failure reason, e.g. "AI connection lost". */
} r_program_info_t;

/** AI module summary displayed on AI Modules / AI Details screens. */
typedef struct st_r_ai_info
{
    char          name[R_APP_NAME_LEN];      /**< e.g. "Entrance Camera". */
    char          module[16];                /**< e.g. "HuskyLens". */
    char          iface[8];                  /**< e.g. "UART". */
    r_ai_state_t  state;
    bool          enabled;
    char          function[24];              /**< e.g. "Face Recognition". */
    char          last_result[24];           /**< e.g. "ID 01". */
    char          last_detect[8];            /**< e.g. "11:58". */
    uint8_t       action_relay;              /**< 0..7 or R_APP_AI_NONE. */
    char          error[R_APP_TEXT_LEN];     /**< e.g. "No response". */
    uint8_t       detect_count;              /**< BLOCK results in last query [0..32]. */
    uint8_t       detect_id_count[256];      /**< Matching count per learned ID (index 0 = unknown). */
    uint8_t       algorithm;                 /**< Active HuskyLens algorithm (r_husky_algorithm_t value), session state. */
    uint32_t      product_count;             /**< Cumulative BLOCKs seen since connect/model switch (product counting). */
} r_ai_info_t;

/** AI rule action (THEN block). */
typedef enum e_r_ai_rule_action
{
    R_AI_RULE_ACTION_FOLLOW = 0, /**< Relay ON while the WHEN/IF condition is true. */
    R_AI_RULE_ACTION_PULSE       /**< Pulse relay for pulse_ms on the condition rising edge. */
} r_ai_rule_action_t;

/** Compare operator for rule thresholds (D1-PLC-002; applies to AI count/counter/timer value). */
typedef enum e_r_rule_cmp
{
    R_RULE_CMP_NONE = 0, /**< Use min_count threshold (>=) semantics. */
    R_RULE_CMP_GT,       /**< value > compare_value. */
    R_RULE_CMP_LT,       /**< 0 < value < compare_value (counter). */
    R_RULE_CMP_EQ,       /**< value == compare_value. */
    R_RULE_CMP_GE,       /**< value >= compare_value. */
    R_RULE_CMP_LE,       /**< value <= compare_value. */
    R_RULE_CMP_COUNT
} r_rule_cmp_t;

/** One editable PLC/AI rule (WHEN target / IF threshold+compare / AND mask / THEN relay follow or pulse). */
typedef struct st_r_ai_rule
{
    bool               enabled;
    uint16_t           match_id;  /**< AI ID/ANY or R_APP_RULE_TARGET_* selector (input, timer, counter). */
    uint8_t            min_count; /**< AI detections / counter threshold [1..R_APP_AI_RULE_MIN_COUNT_MAX]. */
    uint8_t            relay;     /**< Output relay channel 0..7. */
    r_ai_rule_action_t action;    /**< Follow while true or pulse on rising edge/event. */
    uint32_t           pulse_ms;  /**< Pulse/ON window duration [1..R_APP_AI_RULE_PULSE_MAX_MS]. */
    /* D1-PLC-002: multi-input AND, compare and retentive timer/counter support (schema v2). */
    uint16_t           and_mask;       /**< bit n = additional X(n+1) required ON (AND gate). */
    uint8_t            compare_op;     /**< r_rule_cmp_t (NONE = legacy >= min_count / timer window). */
    uint8_t            compare_value;  /**< Compare threshold 0..255 (AI/counter count or timer seconds). */
    bool               retentive;      /**< Retentive timer/counter: hold state, reset when rule disabled. */
} r_ai_rule_t;

/** PID control mode (auto-tune target / active term set), adapted from TP02 F13. */
typedef enum e_r_pid_mode
{
    R_PID_MODE_P   = 0, /**< Proportional only. */
    R_PID_MODE_PI,      /**< Proportional + integral. */
    R_PID_MODE_PID      /**< Proportional + integral + derivative. */
} r_pid_mode_t;

/** PID process-variable source. Phase 1 implements AI_COUNT; GENIE_G/ADC are reserved for future analog wiring. */
typedef enum e_r_pid_pv_source
{
    R_PID_PV_AI_COUNT = 0, /**< snap.ai[0].product_count clamped to 0..4000 (phase 1). */
    R_PID_PV_GENIE_G,      /**< Reserved: GENIE analog block value. */
    R_PID_PV_ADC           /**< Reserved: FSP ADC channel (needs r_adc module). */
} r_pid_pv_source_t;

/** PID runtime state (engine-owned; autotune sub-states follow TP02 F13). */
typedef enum e_r_pid_state
{
    R_PID_STATE_IDLE = 0, /**< Normal PID compute. */
    R_PID_STATE_AUTO_WAIT5,   /**< Auto-tuning: output full, waiting for 5% crossing (dead time). */
    R_PID_STATE_AUTO_WAIT50   /**< Auto-tuning: waiting for 50% crossing (rising time). */
} r_pid_state_t;

/**
 * One PID control rule (TP02 F13-style function block adapted to the product engine).
 * PV/setpoint/output use TP02-like 0..4000 counts. The relay is driven time-proportionally
 * over period_ms with the computed output duty. RAM/session only in phase 1 (no Flash persistence, no UI editor).
 */
typedef struct st_r_pid_rule
{
    bool     enabled;        /**< Rule enabled (PID compute + relay request active). */
    uint8_t  pv_source;      /**< r_pid_pv_source_t. */
    uint8_t  mode;           /**< r_pid_mode_t. */
    bool     reverse;        /**< Cooling logic (negative): drive output when PV above setpoint. */
    uint8_t  relay;          /**< Output relay channel 0..7. */
    int32_t  setpoint;       /**< Reference r(n), counts 0..4000. */
    float    kp;             /**< Proportional gain (dimensionless on the 0..4000 scale). */
    float    ti_ms;          /**< Integral time [ms] (0 = integral term off). */
    float    td_ms;          /**< Derivative time [ms] (0 = derivative term off). */
    uint32_t sample_ms;      /**< Sampling period Ts [ms] (0 = default 100). */
    uint32_t period_ms;      /**< Time-proportion window [ms] (0 = default 2000). */
    bool     autotune;       /**< Request TP02-style auto-tuning; cleared by the engine when finished/aborted. */
    /* Runtime state below is owned by the engine tick (not persisted). */
    uint8_t  state;          /**< r_pid_state_t. */
    float    integral;       /**< Integral of error [counts*s]. */
    float    prev_error;     /**< Previous sampled error (derivative on error, as TP02 velocity form). */
    float    output;         /**< Last computed output, counts 0..4000. */
    uint32_t sample_accum_ms;/**< Elapsed accumulator for the sampling gate. */
    uint32_t window_accum_ms;/**< Elapsed accumulator inside the time-proportion window. */
    uint32_t auto_elapsed_ms;/**< Elapsed since auto-tune start (dead/rising time measurement). */
    int32_t  auto_y0;        /**< PV captured at auto-tune start. */
    int32_t  auto_dead_ms;   /**< Measured dead time L [ms] (modified, TP02 formula). */
    int32_t  pid_u_prev_i;   /**< Velocity-form u(n-1) state (init 2000, stored unclamped as TP02). */
    int32_t  pid_prev_e_i;   /**< Assembly PID step previous error. */
    int32_t  pid_e2_i;       /**< Velocity-form e(n-2) state. */
    uint8_t  out_mode;       /**< 0 = time-proportion duty (default), 1 = TP02 relay high/low hysteresis. */
    int32_t  relay_hi;       /**< Relay ON threshold [counts] for hysteresis output mode. */
    int32_t  relay_lo;       /**< Relay OFF threshold [counts] for hysteresis output mode. */
    bool     manual;         /**< Manual mode: output forced to manual_output (no PID compute / auto-tune). */
    int32_t  manual_output;  /**< Manual output counts 0..4000. */
    bool     relay_on;       /**< Runtime hysteresis latch for out_mode 1. */
    int32_t  auto_rise_ms;   /**< Rising time dT [ms] from last auto-tune identification (diagnostics). */
} r_pid_rule_t;

/** Storage save/load state displayed by Diagnostics and adapter. */
typedef enum e_r_save_state
{
    R_APP_SAVE_IDLE = 0, /**< No save/load operation yet. */
    R_APP_SAVE_OK,       /**< Last save/load succeeded (mock or Flash). */
    R_APP_SAVE_ERROR,    /**< Last storage operation failed / empty. */
    R_APP_SAVE_PENDING   /**< Async Flash save pending (future backend). */
} r_save_state_t;

/** One entry of the Diagnostics error log. */
typedef struct st_r_err_entry
{
    uint16_t code;                            /**< 3-digit code shown as E<code>, e.g. 201 -> E201. */
    char     text[R_APP_TEXT_LEN];            /**< "AI connection lost". */
    char     time[8];                         /**< "11:58" or "--:--". */
    char     action[R_APP_TEXT_LEN];          /**< Suggested action: "Check UART cable". */
    bool     acknowledged;
} r_err_entry_t;

/**
 * @brief Complete read-only snapshot of the Smart AI Relay application state.
 */
typedef struct st_r_app_snapshot
{
    /* Identity and system health. */
    char          device_name[20];            /**< e.g. "SAR-000128". */
    char          fw_version[16];             /**< e.g. "V2.0.0". */
    char          board_name[24];             /**< e.g. "Smart Relay v2 (RA6M5)". */
    char          mcu_uid[20];                /**< First 64 bits of the MCU UID as hex. */
    char          reset_reason[24];           /**< Last reset cause, e.g. "Power-On Reset". */
    r_sys_state_t sys_state;
    r_app_sm_state_t app_state;               /**< Current application state machine state. */
    r_app_sm_state_t app_prev_state;          /**< Previous state (for diagnostics). */
    uint32_t      app_transition_count;       /**< Number of valid state transitions since boot. */
    uint32_t      uptime_s;
    uint8_t       warning_count;              /**< Unacknowledged error entries. */

    /* Clock (DS1307). */
    bool          rtc_valid;                  /**< True when the clock value can be displayed. */
    uint16_t      year;
    uint8_t       month;
    uint8_t       day;
    uint8_t       weekday;                    /**< 0 = Monday .. 6 = Sunday (matches schedule days_mask). */
    uint8_t       hour;
    uint8_t       minute;
    uint8_t       second;

    /* Relays. */
    uint8_t       relay_mask;                 /**< Bit n = relay n energised (from R_RELAY_SVC_Process). */
    uint8_t       relay_pulse_mask;           /**< Bit n = relay n running a timed pulse. */
    uint32_t      relay_pulse_ms[R_APP_RELAY_COUNT]; /**< Pulse duration last requested per relay. */
    r_src_t       relay_src[R_APP_RELAY_COUNT];      /**< Active controlling source per relay. */
    uint8_t       relay_safe_mask;            /**< Safe state applied on fault / safe mode / reset (bit n = ON). */
    bool          safety_active;              /**< True while the SAFETY source forces relay_safe_mask on every channel. */
    char          relay_name[R_APP_RELAY_COUNT][R_APP_NAME_LEN];
    char          relay_last_action[R_APP_RELAY_COUNT][40]; /**< e.g. "Manual -> ON". */
    char          relay_last_time[R_APP_RELAY_COUNT][8];    /**< e.g. "08:00". */
    char          relay_next_action[R_APP_RELAY_COUNT][24]; /**< e.g. "Mon ON 08:00". */

    /* Weekly schedules: [relay][slot]. */
    r_schedule_t  schedule[R_APP_RELAY_COUNT][R_APP_MAX_SCHEDULES];

    /* Programs. */
    r_program_info_t prog[R_APP_MAX_PROGRAMS];
    uint8_t          prog_count;
    uint8_t          prog_selected;
    uint8_t          prog_running;

    /* AI modules. */
    r_ai_info_t   ai[R_APP_MAX_AI_MODULES];
    uint8_t       ai_count;
    uint8_t       ai_selected;

    /* AI rules (WHEN target -> IF count -> THEN relay follow/pulse). */
    r_ai_rule_t   ai_rule[R_APP_MAX_AI_RULES];
    uint8_t       ai_rule_active_mask;       /**< bit n = rule n condition true in the current tick. */
    uint8_t       ai_rule_relay_mask;        /**< Relays requested ON by FOLLOW rules (source display). */

    /* PID rules (TP02 F13-style; phase 1: PV from AI count, RAM/session only). */
    r_pid_rule_t  pid_rule[R_APP_MAX_PID_RULES];
    uint8_t       pid_active_mask;           /**< bit n = PID rule n enabled in the current tick. */
    uint8_t       pid_relay_mask;            /**< Relays currently requested ON by PID time-proportion output. */

    /* Analog PV input (ADC AN000/P000 scaled to 0..4000; filled by the runtime ADC poll). */
    int32_t       adc_pv_counts;
    bool          adc_pv_valid;

    /* Digital inputs X1..X12 from R_IOPIN_SVC. */
    bool          input_ready;               /**< True once the input service has produced a valid sample. */
    uint16_t      input_mask;                /**< Debounced active mask (bit 0 = X1 .. bit 11 = X12). */
    uint16_t      input_rising;              /**< Rising edge mask for the latest loop tick. */
    uint16_t      input_falling;             /**< Falling edge mask for the latest loop tick. */

    /* Network / connectivity. */
    r_net_state_t wifi_state;
    int8_t        wifi_rssi_dbm;
    char          ip[16];
    char          ssid[24];              /**< Connected SoftAP SSID when known (empty otherwise). */
    bool          webapp_online;
    bool          usb_connected;

    /* Diagnostics. */
    r_err_entry_t errors[R_APP_ERR_LOG_SIZE];
    uint8_t       error_count;
    bool          last_check_pass;
    char          last_error[R_APP_TEXT_LEN];

    /* Home "Last Event". */
    char          last_event[R_APP_EVENT_LEN];
    char          last_event_time[8];

    uint8_t        language;             /**< UI language (R_APP_LANG_EN / R_APP_LANG_TW); persisted with Settings. */
    bool           dirty_program;            /**< Program/rules/schedules edited since last save. */
    bool           dirty_settings;           /**< Settings/relay safe/pulse edited since last save. */
    bool           storage_ready;            /**< Storage service initialized. */
    bool           storage_mock;             /**< Legacy flag; false for real Data Flash backend. */
    r_save_state_t save_state;               /**< Last save/load state. */
    uint8_t        save_slot;                /**< Last saved A/B slot (0/1) or 0xFF = none. */
    uint32_t       save_seq;                 /**< Last saved record sequence number. */
    uint32_t       save_crc;                 /**< Last saved record payload CRC32. */
    uint8_t        prog_save_slot;           /**< Program record active slot (0/1) or 0xFF. */
    uint32_t       prog_save_seq;            /**< Program record active sequence. */
    uint32_t       prog_save_crc;            /**< Program record active payload CRC32. */
    uint8_t        settings_save_slot;       /**< Settings record active slot (0/1) or 0xFF. */
    uint32_t       settings_save_seq;        /**< Settings record active sequence. */
    uint32_t       settings_save_crc;        /**< Settings record active payload CRC32. */
    char           save_status[R_APP_TEXT_LEN]; /**< Human-readable storage status. */

    /* Transient footer toast (shown instead of the active screen hint while toast_ms > 0). */
    char          toast[R_APP_TOAST_LEN];
    uint16_t      toast_ms;
} r_app_snapshot_t;

#ifdef __cplusplus
}
#endif

#endif /* R_APP_MODEL_H_ */
