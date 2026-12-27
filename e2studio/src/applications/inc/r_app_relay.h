/*******************************************************************************************************************//**
 * @file r_app_relay.h
 * @brief Public interface for the R_APP_RELAY Relay application controller.
 *
 * @req RRELAY-CR-030, RRELAY-CR-031, RRELAY-CR-032, RRELAY-CR-033, RRELAY-CR-034
 **********************************************************************************************************************/

#ifndef R_APP_RELAY_H_
#define R_APP_RELAY_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_relay_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_RELAY R_APP_RELAY Relay Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_APP_RELAY_DEFAULT_INITIAL_MASK    (0x00U)
#define R_APP_RELAY_DEFAULT_AUTO_TEST       (false)
#define R_APP_RELAY_DEFAULT_STEP_PERIOD_MS  (500U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Health state machine of R_APP_RELAY.
 * @req RRELAY-CR-030, RRELAY-CR-034
 */
typedef enum e_r_app_relay_state
{
    R_APP_RELAY_STATE_UNINITIALIZED = 0U, /**< Controller not opened. */
    R_APP_RELAY_STATE_READY         = 1U, /**< Controller operational. */
    R_APP_RELAY_STATE_FAULT         = 2U  /**< Hardware/service error detected; call R_APP_Relay_Recover(). */
} r_app_relay_state_t;

/**
 * @brief Optional initialization configuration for R_APP_RELAY (pass NULL for defaults).
 * @req RRELAY-CR-031
 */
typedef struct st_r_app_relay_cfg
{
    uint32_t initial_mask;     /**< Initial 8-bit relay mask applied on Init/Recover (subset of R_RELAY_ALL_MASK). */
    bool     auto_test_enable; /**< True to run sequential Y1..Y8 -> ALL_ON -> ALL_OFF test in Process(). */
    uint32_t step_period_ms;   /**< Dwell time per auto-test step in ms (must be > 0 when auto_test_enable == true). */
} r_app_relay_cfg_t;

/**
 * @brief Runtime health and relay status snapshot populated by R_APP_Relay_Process().
 * @req RRELAY-CR-032
 */
typedef struct st_r_app_relay_status
{
    r_app_relay_state_t  state;      /**< Current controller health state. */
    r_relay_svc_status_t relay;      /**< Latest snapshot from R_RELAY_SVC. */
    uint32_t             step_index; /**< Current auto-test step (0..7: Y1..Y8, 8: ALL_ON, 9: ALL_OFF). */
    uint32_t             ticks_run;  /**< Saturating count of healthy Process() ticks executed. */
} r_app_relay_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t           R_APP_Relay_Init(r_app_relay_cfg_t const * const p_cfg);
fsp_err_t           R_APP_Relay_Close(void);
fsp_err_t           R_APP_Relay_Process(uint32_t elapsed_ms, r_app_relay_status_t * const p_status);
fsp_err_t           R_APP_Relay_Recover(void);

fsp_err_t           R_APP_Relay_SetChannel(r_relay_id_t channel_id, bool energize);
fsp_err_t           R_APP_Relay_ToggleChannel(r_relay_id_t channel_id);
fsp_err_t           R_APP_Relay_PulseChannel(r_relay_id_t channel_id, uint32_t duration_ms);
fsp_err_t           R_APP_Relay_SetMask(uint32_t state_mask, uint32_t update_mask);
fsp_err_t           R_APP_Relay_AllOn(void);
fsp_err_t           R_APP_Relay_AllOff(void);
fsp_err_t           R_APP_Relay_SetAutoTest(bool enable);
r_app_relay_state_t R_APP_Relay_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_RELAY)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_RELAY_H_ */
