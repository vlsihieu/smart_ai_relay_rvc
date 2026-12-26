/*******************************************************************************************************************//**
 * @file r_app_usb.h
 * @brief Public interface for the R_APP_USB Dual-Port USB CDC application controller.
 *
 * @details
 * Manages dual-port USBFS (COM0) & USBHS (COM1) host connectivity, CR/LF command-line dispatch, optional local
 * echo, line-coding baudrate sync tracking (for USB-to-RS485 bridge integration), and READY/FAULT recovery
 * without any debug-print or blocking-delay dependency.
 *
 * @req RUSB-CR-026, RUSB-CR-027, RUSB-CR-028, RUSB-CR-029, RUSB-CR-030, RUSB-CR-031
 **********************************************************************************************************************/

#ifndef R_APP_USB_H_
#define R_APP_USB_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_usb_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_USB R_APP_USB Dual-Port USB CDC Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of R_APP_USB.
 * @req RUSB-CR-026, RUSB-CR-027, RUSB-CR-030
 */
typedef enum e_r_app_usb_state
{
    R_APP_USB_STATE_UNINITIALIZED = 0U, /**< USB service is closed. */
    R_APP_USB_STATE_READY,              /**< Operational dual-port polling. */
    R_APP_USB_STATE_FAULT               /**< Lower-layer fault occurred; awaits R_APP_Usb_Recover(). */
} r_app_usb_state_t;

/**
 * @brief Optional configuration passed to R_APP_Usb_Init() (NULL selects defaults).
 * @req RUSB-CR-026, RUSB-CR-027
 */
typedef struct st_r_app_usb_cfg
{
    bool auto_echo_lines; /**< If true, echoes completed CR/LF lines back to the originating COM port. */
} r_app_usb_cfg_t;

/**
 * @brief Per-tick dual-port status snapshot returned by R_APP_Usb_Process().
 * @req RUSB-CR-026, RUSB-CR-028
 */
typedef struct st_r_app_usb_status
{
    r_app_usb_state_t      state;                           /**< Current application controller state. */
    r_usb_svc_port_event_t ports[R_USB_CDC_PORT_COUNT];     /**< Per-port ready, events, coding & line data. */
    uint32_t               lines_rx[R_USB_CDC_PORT_COUNT];  /**< Total lines received per port. */
    uint32_t               lines_tx[R_USB_CDC_PORT_COUNT];  /**< Total lines sent per port. */
    uint32_t               ticks_run;                       /**< Total Process() ticks executed since Init/Recover. */
} r_app_usb_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t         R_APP_Usb_Init(r_app_usb_cfg_t const * const p_cfg);
fsp_err_t         R_APP_Usb_Close(void);
fsp_err_t         R_APP_Usb_Process(uint32_t elapsed_ms, r_app_usb_status_t * const p_status);
fsp_err_t         R_APP_Usb_Recover(void);
fsp_err_t         R_APP_Usb_SendLine(r_usb_cdc_port_t port, char const * const p_line);
fsp_err_t         R_APP_Usb_SendRaw(r_usb_cdc_port_t port,
                                    uint8_t const * const p_data,
                                    uint32_t length,
                                    uint32_t * const p_written);
/** D1-PROTO-004: drain raw RX bytes tapped during R_APP_Usb_Process() (call Process first). Used by GENIE. */
fsp_err_t         R_APP_Usb_ReadRaw(r_usb_cdc_port_t port,
                                    uint8_t * const p_buf,
                                    uint32_t max_len,
                                    uint32_t * const p_read);
bool              R_APP_Usb_IsPortConnected(r_usb_cdc_port_t port);
r_app_usb_state_t R_APP_Usb_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_USB)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_USB_H_ */
