/*******************************************************************************************************************//**
 * @file r_app_runtime.h
 * @brief Public interface for the bare-metal Smart AI Relay application runtime (5 ms cooperative loop).
 *
 * @details
 *  - R_APP_Runtime_Init() brings up display + LVGL first, then the service layer (system, relay, button, RTC).
 *  - R_APP_Runtime_Loop5ms() polls the services, runs the AI module cadence, feeds LVGL, processes physical buttons
 *    through the UI adapter, refreshes the UI adapter every 200 ms and executes queued UI commands.
 *  - UI events post commands with R_APP_Runtime_PostCommand(); the runtime executes them in the main-loop context.
 *  - The UI adapter reads state through R_APP_Runtime_GetSnapshot().
 **********************************************************************************************************************/

#ifndef R_APP_RUNTIME_H_
#define R_APP_RUNTIME_H_

#include <stdbool.h>
#include <stdint.h>
#include "r_app_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define R_APP_RUNTIME_STEP_MS        (5U)    /**< Nominal loop period / LVGL tick step. */
#define R_APP_RUNTIME_UI_PERIOD_MS   (200U)  /**< UI snapshot refresh period. */
#define R_APP_RUNTIME_RTC_PERIOD_MS  (1000U) /**< RTC read period. */

/** Encode the argument of R_APP_CMD_RELAY_MANUAL / R_APP_CMD_RELAY_SAFE_SET: channel [0..7] and wanted state. */
#define R_APP_CMD_ARG_RELAY(channel, on)  ((((uint32_t) (channel)) << 1U) | ((on) ? 1U : 0U))

/** Encode the argument of R_APP_CMD_RELAY_PULSE / R_APP_CMD_RELAY_PULSE_DUR: channel [0..7] and duration in ms. */
#define R_APP_CMD_ARG_PULSE(channel, duration_ms)                                          \
    ((((uint32_t) (channel)) & 0x07UL) | (((uint32_t) (duration_ms)) << 3U))

/** Pack one AI model switch for R_APP_CMD_AI_SET_ALGORITHM: module [0..7] low byte, algorithm [0..6] in bits 8+. */
#define R_APP_AI_ALGO_PACK(module, algorithm)                                              \
    ((((uint32_t) (module)) & 0xFFUL) | ((((uint32_t) (algorithm)) & 0xFFUL) << 8U))

/** Pack one PLC/AI rule field update for R_APP_CMD_AI_RULE_SET: rule [0..7], field [0..15], value (25 bits). */
#define R_APP_AI_RULE_PACK(rule, field, value)                                             \
    ((((uint32_t) (rule)) & 0x07UL) | ((((uint32_t) (field)) & 0x0FUL) << 3U) |            \
     (((uint32_t) (value)) << 7U))

/** Pack one PID rule field update for R_APP_CMD_PID_SET: rule [0..1], field [0..15], value (25 bits). */
#define R_APP_PID_PACK(rule, field, value)                                                 \
    ((((uint32_t) (rule)) & 0x07UL) | ((((uint32_t) (field)) & 0x0FUL) << 3U) |            \
     (((uint32_t) (value)) << 7U))

/** PID rule fields addressable by R_APP_PID_PACK / R_APP_CMD_PID_SET. */
typedef enum e_r_app_pid_field
{
    R_APP_PID_FIELD_ENABLED = 0,
    R_APP_PID_FIELD_RELAY,
    R_APP_PID_FIELD_MODE,
    R_APP_PID_FIELD_REVERSE,
    R_APP_PID_FIELD_SETPOINT,
    R_APP_PID_FIELD_SAMPLE_MS,
    R_APP_PID_FIELD_PERIOD_MS,
    R_APP_PID_FIELD_OUT_MODE,
    R_APP_PID_FIELD_RELAY_HI,
    R_APP_PID_FIELD_RELAY_LO,
    R_APP_PID_FIELD_MANUAL,
    R_APP_PID_FIELD_MANUAL_OUTPUT,
    R_APP_PID_FIELD_PV_SOURCE,
    R_APP_PID_FIELD_COUNT
} r_app_pid_field_t;

/** Save targets for R_APP_CMD_SAVE_CONFIG (storage record is still one A/B record). */
#define R_APP_SAVE_TARGET_ALL       (0U) /**< Save current config and clear both dirty flags. */
#define R_APP_SAVE_TARGET_PROGRAM   (1U) /**< Save Program edits; clears program dirty flag. */
#define R_APP_SAVE_TARGET_SETTINGS  (2U) /**< Save Settings/clear settings dirty flag. */

/** Pack one weekly-schedule cell update for R_APP_CMD_SCHEDULE_SET. */
#define R_APP_SCHED_PACK(relay, slot, field, value)                                    \
    ((((uint32_t) (relay)) & 0x07UL) | ((((uint32_t) (slot)) & 0x03UL) << 3U) |        \
     ((((uint32_t) (field)) & 0x07UL) << 5U) | ((((uint32_t) (value)) & 0xFFUL) << 8U))

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/** Commands posted by the UI adapter (or future Web App) to the runtime. */
typedef enum e_r_app_cmd
{
    R_APP_CMD_NONE = 0,
    R_APP_CMD_RELAY_MANUAL,          /**< arg = R_APP_CMD_ARG_RELAY(channel, on). */
    R_APP_CMD_RELAY_PULSE,           /**< arg = R_APP_CMD_ARG_PULSE(channel, duration_ms): pulse an OFF relay. */
    R_APP_CMD_RELAY_PULSE_DUR,       /**< arg = R_APP_CMD_ARG_PULSE(channel, duration_ms): change pulse preset. */
    R_APP_CMD_RELAY_SAFE_SET,        /**< arg = R_APP_CMD_ARG_RELAY(channel, safe_on): set per-relay safe state. */
    R_APP_CMD_SAFETY_SET,            /**< arg = 0 release / 1 apply: force safe state on every channel. */
    R_APP_CMD_PROGRAM_START,         /**< arg = program index. */
    R_APP_CMD_PROGRAM_STOP,          /**< arg = program index. */
    R_APP_CMD_PROGRAM_TOGGLE_ENABLE, /**< arg = program index. */
    R_APP_CMD_SCHEDULE_SET,          /**< arg = R_APP_SCHED_PACK(relay, slot, field, value). */
    R_APP_CMD_AI_TEST,               /**< arg = AI module index: Test Recognition (never drives relays). */
    R_APP_CMD_AI_VIEW_RULES,         /**< arg = AI module index: open / report the AI rule table. */
    R_APP_CMD_AI_RECONNECT,          /**< arg = AI module index: re-probe HuskyLens. */
    R_APP_CMD_AI_TOGGLE_ENABLE,      /**< arg = AI module index: disable / enable the AI module. */
    R_APP_CMD_AI_SET_ALGORITHM,      /**< arg = R_APP_AI_ALGO_PACK(module, algorithm): switch HuskyLens model. */
    R_APP_CMD_AI_RULE_SET,           /**< arg = R_APP_AI_RULE_PACK(rule, field, value): update one AI rule field. */
    R_APP_CMD_SAVE_CONFIG,           /**< arg = R_APP_SAVE_TARGET_*: save programs/rules/schedules/config to Data Flash. */
    R_APP_CMD_LOAD_CONFIG,           /**< arg = 0: load highest valid stored config into snapshot. */
    R_APP_CMD_SYSTEM_CHECK,          /**< arg = 0: run the diagnostics self-check. */
    R_APP_CMD_ACK_ERROR,             /**< arg = error entry index. */
    R_APP_CMD_CLEAR_HISTORY,         /**< arg = 0: remove acknowledged error entries. */
    R_APP_CMD_RTC_SET,               /**< arg = 0: write the date/time previously staged with StageDateTime(). */
    R_APP_CMD_SYSTEM_RESTART,        /**< arg = 0: relay safe state + MCU software reset. */
    R_APP_CMD_FACTORY_RESET,         /**< arg = 0: relay safe state + MCU software reset (RAM defaults restored at boot). */
    R_APP_CMD_SET_LANGUAGE,          /**< arg = R_APP_LANG_EN / R_APP_LANG_TW: switch UI language (persisted with Settings). */
    R_APP_CMD_AI_LEARN,              /**< arg = HuskyLens learn ID 1..255 (0 = next free ID tracked by the runtime). */
    R_APP_CMD_AI_FORGET,             /**< arg = 0: forget all learned HuskyLens objects in the active algorithm. */
    R_APP_CMD_WIFI_START_AP,         /**< arg = 0: bring up the CJM410 SoftAP + TCP server (R_APP_WIFI_* defaults). */
    R_APP_CMD_WIFI_CONNECT_WPS,      /**< arg = 0: connect as a Wi-Fi station via WPS. */
    R_APP_CMD_WIFI_DISCONNECT,       /**< arg = 0: close the CJM410 service and clear the network snapshot. */
    R_APP_CMD_SET_DEVICE_NAME,       /**< arg = 0: apply the staged name (StageName) to snapshot device_name. */
    R_APP_CMD_SET_RELAY_NAME,        /**< arg = relay channel 0..7: apply the staged name to that relay_name. */
    R_APP_CMD_PID_SET,               /**< arg = R_APP_PID_PACK(rule, field, value): update one PID rule field. */
    R_APP_CMD_PID_GAIN_SELECT,       /**< arg = rule | field<<8 (gain field 0=kp, 1=ti, 2=td) for the next GAIN_VALUE. */
    R_APP_CMD_PID_GAIN_VALUE,        /**< arg = float bit pattern of the selected PID gain. */
    R_APP_CMD_PID_AUTOTUNE           /**< arg = PID rule index: start TP02 auto-tuning. */
} r_app_cmd_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

bool                     R_APP_Runtime_Init(void);
void                     R_APP_Runtime_Loop5ms(void);
bool                     R_APP_Runtime_PostCommand(r_app_cmd_t cmd, uint32_t arg);
r_app_snapshot_t const * R_APP_Runtime_GetSnapshot(void);
uint32_t                 R_APP_Runtime_ConsumeButtonActions(void);
void                     R_APP_Runtime_ShowToast(char const * msg);
bool                     R_APP_Runtime_StageDateTime(uint16_t year,
                                                     uint8_t month,
                                                     uint8_t day,
                                                     uint8_t hour,
                                                     uint8_t minute);
/** Stage a device/relay name for R_APP_CMD_SET_DEVICE_NAME / R_APP_CMD_SET_RELAY_NAME (printable ASCII, trimmed). */
bool                     R_APP_Runtime_StageName(char const * name);
/** Select the program shown on Program Details / Program Actions (clamped to the configured programs). */
bool                     R_APP_Runtime_SelectProgram(uint8_t index);
/** Select the AI module shown on AI Details / AI Actions (clamped to the configured modules). */
bool                     R_APP_Runtime_SelectAi(uint8_t index);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_RUNTIME_H_ */
