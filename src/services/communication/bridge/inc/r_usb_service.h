/*******************************************************************************************************************//**
 * @file r_usb_service.h
 * @brief Public interface for the R_USB_SVC Dual-Port USB CDC line & stream service layer.
 *
 * @details
 * Wraps the R_USB_CDC driver (USBFS COM0 + USBHS COM1) with automatic monotonic watchdog pumping, per-port
 * CR/LF line assembly, connection/DTR & line-coding edge latching, and non-blocking raw/line transmission with
 * zero debug-print or blocking-delay dependency.
 *
 * @req RUSB-CR-019, RUSB-CR-020, RUSB-CR-021, RUSB-CR-022, RUSB-CR-023, RUSB-CR-024, RUSB-CR-025
 **********************************************************************************************************************/

#ifndef R_USB_SERVICE_H_
#define R_USB_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_usb.h"
#include "r_usb_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_USB_SVC R_USB_SVC Dual USB CDC Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Bitmask-encoded per-port event flags reported by R_USB_SVC_Process().
 * @req RUSB-CR-020, RUSB-CR-022
 */
/**
 * @brief Per-port ownership mode enabling simultaneous CLI (Port A) + External Raw Bridge (Port B).
 * @req RBRIDGE-CR-005
 */
typedef enum e_r_usb_svc_port_mode
{
    R_USB_SVC_PORT_MODE_CLI_LINE     = 0U, /**< Managed by R_USB_SVC (CR/LF line framing & callbacks). */
    R_USB_SVC_PORT_MODE_EXTERNAL_RAW = 1U  /**< Claimed by external service (e.g., R_BRIDGE_SVC); RX untouched. */
} r_usb_svc_port_mode_t;

typedef enum e_r_usb_svc_event
{
    R_USB_SVC_EVT_NONE                = 0x00U, /**< No port state event this cycle. */
    R_USB_SVC_EVT_CONNECTED           = 0x01U, /**< Port transitioned to ready (configured + DTR if required). */
    R_USB_SVC_EVT_DISCONNECTED        = 0x02U, /**< Port transitioned from ready to not ready. */
    R_USB_SVC_EVT_LINE_CODING_CHANGED = 0x04U, /**< Host issued CDC SET_LINE_CODING (e.g., new baudrate). */
    R_USB_SVC_EVT_LINE_STATE_CHANGED  = 0x08U  /**< Host toggled DTR or RTS via SET_CONTROL_LINE_STATE. */
} r_usb_svc_event_t;

/**
 * @brief Per-port snapshot produced by R_USB_SVC_Process().
 * @req RUSB-CR-020, RUSB-CR-022
 */
typedef struct st_r_usb_svc_port_event
{
    bool                    ready;                          /**< Current R_USB_CDC_IsReady(port) state. */
    bool                    dtr;                            /**< Current host DTR state. */
    bool                    rts;                            /**< Current host RTS state. */
    uint32_t                events;                         /**< OR-mask of r_usb_svc_event_t flags this cycle. */
    r_usb_cdc_line_coding_t line_coding;                    /**< Current decoded CDC line coding. */
    bool                    line_ready;                     /**< True if a complete CR/LF line arrived this tick. */
    bool                    line_truncated;                 /**< True if incoming line exceeded R_USB_SVC_MAX_LINE_LEN-1. */
    char                    line[R_USB_SVC_MAX_LINE_LEN];   /**< Null-terminated line string (valid if line_ready). */
    uint16_t                line_len;                       /**< Character length of line[] (excluding null). */
} r_usb_svc_port_event_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_USB_SVC_Init(void);
fsp_err_t R_USB_SVC_Close(void);
bool      R_USB_SVC_IsReady(void);
bool      R_USB_SVC_IsPortReady(r_usb_cdc_port_t port);
fsp_err_t R_USB_SVC_SetPortMode(r_usb_cdc_port_t port, r_usb_svc_port_mode_t mode);
fsp_err_t R_USB_SVC_GetPortMode(r_usb_cdc_port_t port, r_usb_svc_port_mode_t * const p_mode);

fsp_err_t R_USB_SVC_Process(uint32_t elapsed_ms,
                            r_usb_svc_port_event_t p_port_events[R_USB_CDC_PORT_COUNT]);
fsp_err_t R_USB_SVC_SendRaw(r_usb_cdc_port_t port,
                            uint8_t const * const p_data,
                            uint32_t length,
                            uint32_t * const p_written);
fsp_err_t R_USB_SVC_SendLine(r_usb_cdc_port_t port, char const * const p_line);
fsp_err_t R_USB_SVC_ReadRaw(r_usb_cdc_port_t port,
                            uint8_t * const p_buf,
                            uint32_t max_len,
                            uint32_t * const p_read);
fsp_err_t R_USB_SVC_GetLineCoding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t * const p_coding);
fsp_err_t R_USB_SVC_GetStats(r_usb_cdc_port_t port, r_usb_cdc_stats_t * const p_stats);
fsp_err_t R_USB_SVC_Flush(r_usb_cdc_port_t port);

/*******************************************************************************************************************//**
 * @} (end defgroup R_USB_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_USB_SERVICE_H_ */
