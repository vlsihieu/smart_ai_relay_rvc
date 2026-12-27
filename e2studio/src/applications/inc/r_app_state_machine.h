/*******************************************************************************************************************//**
 * @file r_app_state_machine.h
 * @brief Central application lifecycle state machine for the Smart AI Relay bare-metal runtime.
 *
 * @details
 *  States: BOOT -> INIT -> RUN <-> SAFE, plus ERROR and RESET. The state machine is deterministic, has no dynamic
 *  allocation and runs in the 5 ms cooperative loop context. It does not replace module-local state machines
 *  (button debounce, relay pulse, PLC rule timer/counter, storage Flash operations, GENIE frame parser).
 *  Traceability: D1-SM-001..004.
 **********************************************************************************************************************/

#ifndef R_APP_STATE_MACHINE_H_
#define R_APP_STATE_MACHINE_H_

#include <stdbool.h>
#include <stdint.h>
#include "r_app_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Events accepted by the application lifecycle state machine. */
typedef enum e_r_app_sm_event
{
    R_APP_SM_EVT_NONE = 0,   /**< No event. */
    R_APP_SM_EVT_INIT_START, /**< BOOT/RESET -> INIT. */
    R_APP_SM_EVT_INIT_DONE,  /**< INIT -> RUN. */
    R_APP_SM_EVT_SAFE_ENTER, /**< RUN/ERROR -> SAFE. */
    R_APP_SM_EVT_SAFE_EXIT,  /**< SAFE -> RUN. */
    R_APP_SM_EVT_ERROR,      /**< INIT/RUN/SAFE -> ERROR. */
    R_APP_SM_EVT_RESET_REQ,  /**< Any non-RESET state -> RESET. */
    R_APP_SM_EVT_COUNT
} r_app_sm_event_t;

/** D1-SM-001: reset state machine to BOOT and publish initial state. */
void R_APP_SM_Init(r_app_snapshot_t * snap);

/** D1-SM-002: apply one event; returns true when the transition is accepted (or already in target state). */
bool R_APP_SM_Transition(r_app_sm_event_t event, char const * reason);

/**
 * D1-SM-003: sync SAFE/RUN from snapshot.safety_active while in RUN/SAFE, then publish state/diagnostics to snapshot.
 * Call every runtime loop; during INIT/BOOT/ERROR/RESET it only publishes the current state.
 */
void R_APP_SM_Sync(r_app_snapshot_t * snap);

/** D1-SM-004: state getters/names for logs, diagnostics and tests. */
r_app_sm_state_t R_APP_SM_GetState(void);
r_app_sm_state_t R_APP_SM_GetPrevState(void);
uint32_t         R_APP_SM_GetTransitionCount(void);
char const *     R_APP_SM_StateName(r_app_sm_state_t state);
char const *     R_APP_SM_EventName(r_app_sm_event_t event);
bool             R_APP_SM_IsRunning(void);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_STATE_MACHINE_H_ */
