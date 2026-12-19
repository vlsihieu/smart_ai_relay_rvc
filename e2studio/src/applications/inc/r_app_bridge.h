/*******************************************************************************************************************//**
 * @file r_app_bridge.h
 * @brief Public interface for the R_APP_BRIDGE USB-to-RS485 converter application controller.
 *
 * @details
 * Exposes high-level lifecycle, runtime enable/pause (e.g., from ILI9341 UI or COM0 CLI), hot USB port switching,
 * direction selection, combined status reporting, and FAULT recovery strictly above R_BRIDGE_SVC.
 *
 * @req RBRIDGE-CR-020, RBRIDGE-CR-021, RBRIDGE-CR-022, RBRIDGE-CR-023, RBRIDGE-CR-024, RBRIDGE-CR-025
 **********************************************************************************************************************/

#ifndef R_APP_BRIDGE_H_
#define R_APP_BRIDGE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_bridge_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_BRIDGE R_APP_BRIDGE USB-to-RS485 Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of R_APP_BRIDGE.
 * @req RBRIDGE-CR-020, RBRIDGE-CR-021, RBRIDGE-CR-024
 */
typedef enum e_r_app_bridge_state
{
    R_APP_BRIDGE_STATE_UNINITIALIZED = 0U, /**< Bridge service is closed. */
    R_APP_BRIDGE_STATE_READY,              /**< Active pass-through forwarding. */
    R_APP_BRIDGE_STATE_PAUSED,             /**< Service open, forwarding paused via SetEnabled(false). */
    R_APP_BRIDGE_STATE_FAULT               /**< Lower-layer error latched; awaits R_APP_Bridge_Recover(). */
} r_app_bridge_state_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t            R_APP_Bridge_Init(r_bridge_svc_cfg_t const * const p_cfg);
fsp_err_t            R_APP_Bridge_Close(void);
fsp_err_t            R_APP_Bridge_Process(uint32_t elapsed_ms, r_bridge_svc_status_t * const p_status);
fsp_err_t            R_APP_Bridge_Recover(void);
fsp_err_t            R_APP_Bridge_SetEnabled(bool enabled);
fsp_err_t            R_APP_Bridge_SetPort(r_usb_cdc_port_t port);
fsp_err_t            R_APP_Bridge_SetDirection(r_bridge_svc_dir_t direction);
fsp_err_t            R_APP_Bridge_Flush(void);
fsp_err_t            R_APP_Bridge_GetStatus(r_bridge_svc_status_t * const p_status);
r_app_bridge_state_t R_APP_Bridge_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_BRIDGE)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_BRIDGE_H_ */
