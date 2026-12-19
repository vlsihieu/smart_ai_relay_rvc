/*******************************************************************************************************************//**
 * @file r_app_iopin.h
 * @brief Public interface for the R_APP_IOPIN 12-channel digital input application controller.
 *
 * @details
 * Monitors all 12 opto-isolated digital inputs above R_IOPIN_SVC, provides configurable watch/interlock channel
 * filtering, sustained active-hold dwell detection (e.g., alarm/stuck-sensor trigger after hold_threshold_ms),
 * and READY/FAULT health recovery without any debug-print or blocking-delay dependency.
 *
 * @req RIOPIN-CR-026, RIOPIN-CR-027, RIOPIN-CR-028, RIOPIN-CR-029, RIOPIN-CR-030, RIOPIN-CR-031
 **********************************************************************************************************************/

#ifndef R_APP_IOPIN_H_
#define R_APP_IOPIN_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_iopin_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_IOPIN R_APP_IOPIN Digital Input Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RIOPIN-CR-026] Default sustained active-hold threshold in ms (0U disables hold trigger). */
#define R_APP_IOPIN_DEFAULT_HOLD_MS     (1000U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of R_APP_IOPIN.
 * @req RIOPIN-CR-026, RIOPIN-CR-027, RIOPIN-CR-030
 */
typedef enum e_r_app_iopin_state
{
    R_APP_IOPIN_STATE_UNINITIALIZED = 0U, /**< Digital input service is closed. */
    R_APP_IOPIN_STATE_READY,              /**< Operational polling & edge/hold monitoring. */
    R_APP_IOPIN_STATE_FAULT               /**< Underlying IOPORT read error; awaits Recover(). */
} r_app_iopin_state_t;

/**
 * @brief Optional configuration passed to R_APP_IoPin_Init() (NULL selects defaults).
 * @req RIOPIN-CR-026, RIOPIN-CR-027
 */
typedef struct st_r_app_iopin_cfg
{
    uint16_t watch_mask;        /**< Bitmask of channels monitored for interlock/alarm (subset of 0x0FFFU). */
    uint16_t invert_mask;       /**< Per-channel NC/NO logical inversion mask (subset of 0x0FFFU). */
    uint32_t hold_threshold_ms; /**< Sustained active time in ms before setting held_mask bit (0U = disabled). */
} r_app_iopin_cfg_t;

/**
 * @brief Cycle status reported by R_APP_IoPin_Process().
 * @req RIOPIN-CR-026, RIOPIN-CR-028, RIOPIN-CR-029
 */
typedef struct st_r_app_iopin_status
{
    r_app_iopin_state_t  state;              /**< Current controller health state. */
    r_iopin_svc_output_t io;                 /**< Full 12-channel active/rising/falling/changed masks. */
    uint16_t             watched_active;     /**< io.active_mask & watch_mask. */
    uint16_t             held_mask;          /**< Channels continuously active >= hold_threshold_ms. */
    uint32_t             ticks_run;          /**< Saturating count of Process() ticks since Init/Recover. */
} r_app_iopin_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t           R_APP_IoPin_Init(r_app_iopin_cfg_t const * const p_cfg);
fsp_err_t           R_APP_IoPin_Close(void);
fsp_err_t           R_APP_IoPin_Process(uint32_t elapsed_ms, r_app_iopin_status_t * const p_status);
fsp_err_t           R_APP_IoPin_Recover(void);
fsp_err_t           R_APP_IoPin_SetWatchMask(uint16_t watch_mask);
fsp_err_t           R_APP_IoPin_SetInvertMask(uint16_t invert_mask);
fsp_err_t           R_APP_IoPin_IsChannelActive(r_iopin_id_t channel_id, bool * const p_active);
r_app_iopin_state_t R_APP_IoPin_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_IOPIN)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_IOPIN_H_ */
