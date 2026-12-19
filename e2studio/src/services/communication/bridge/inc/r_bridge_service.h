/*******************************************************************************************************************//**
 * @file r_bridge_service.h
 * @brief Public interface for the R_BRIDGE_SVC industrial USB CDC <-> RS485 converter service.
 *
 * @details
 * Orchestrates one selected USB CDC port (USBFS COM0 or USBHS COM1) and R_RS485 at the Service layer with:
 * - Zero-conflict coexistence with R_USB_SVC on the second USB port (via R_USB_SVC_SetPortMode).
 * - Full CDC SET_LINE_CODING synchronization (Baudrate + Data bits 7/8 + Parity N/O/E + Stop bits 1/2).
 * - Host USB_PCDC_SET_SEND_BREAK forwarding to RS485 line-break pulses.
 * - Zero-drop bidirectional backpressure or 1-way sniffer mode, configurable disconnect drop policy,
 *   live enable/pause, hot port swapping, and comprehensive combined diagnostics.
 *
 * @req RBRIDGE-CR-006, RBRIDGE-CR-007, RBRIDGE-CR-008, RBRIDGE-CR-009, RBRIDGE-CR-010, RBRIDGE-CR-011,
 *      RBRIDGE-CR-012, RBRIDGE-CR-013, RBRIDGE-CR-014, RBRIDGE-CR-015, RBRIDGE-CR-016, RBRIDGE-CR-017,
 *      RBRIDGE-CR-018, RBRIDGE-CR-019
 **********************************************************************************************************************/

#ifndef R_BRIDGE_SERVICE_H_
#define R_BRIDGE_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_rs485.h"
#include "r_usb.h"
#include "r_usb_service.h"
#include "r_bridge_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_BRIDGE_SVC R_BRIDGE_SVC Industrial USB-to-RS485 Converter Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Data forwarding direction modes supported by R_BRIDGE_SVC.
 * @req RBRIDGE-CR-007, RBRIDGE-CR-013
 */
typedef enum e_r_bridge_svc_dir
{
    R_BRIDGE_SVC_DIR_RS485_TO_USB_ONLY = 0U, /**< 1-way sniffer: forward RS485 RX -> USB TX only. */
    R_BRIDGE_SVC_DIR_USB_TO_RS485_ONLY = 1U, /**< 1-way injector: forward USB RX -> RS485 TX only. */
    R_BRIDGE_SVC_DIR_BIDIRECTIONAL     = 2U  /**< Full 2-way transparent USB <-> RS485 converter. */
} r_bridge_svc_dir_t;

/**
 * @brief Initialization configuration for R_BRIDGE_SVC (pass NULL for defaults).
 * @req RBRIDGE-CR-007, RBRIDGE-CR-008
 */
typedef struct st_r_bridge_svc_cfg
{
    r_usb_cdc_port_t   usb_port;                  /**< Selected USB port: FS (COM0) or HS (COM1). */
    r_bridge_svc_dir_t direction;                 /**< Transfer direction mode. */
    bool               enabled_on_init;           /**< True to start forwarding immediately after Init(). */
    bool               sync_line_format;          /**< Sync Baud + Data/Parity/Stop from USB SET_LINE_CODING. */
    bool               forward_break;             /**< Forward USB SET_SEND_BREAK to R_RS485_SendBreak(). */
    bool               drop_rx_when_disconnected; /**< Discard RS485 RX when USB host is not ready (no overflow). */
} r_bridge_svc_cfg_t;

/**
 * @brief Aggregated runtime health, line format, and diagnostic snapshot for R_BRIDGE_SVC.
 * @req RBRIDGE-CR-007, RBRIDGE-CR-017
 */
typedef struct st_r_bridge_svc_status
{
    bool                  initialized;               /**< True when R_BRIDGE_SVC is open. */
    bool                  enabled;                   /**< True when data forwarding is actively enabled. */
    r_usb_cdc_port_t      usb_port;                  /**< Currently bound USB CDC port. */
    r_bridge_svc_dir_t    direction;                 /**< Currently active direction mode. */
    bool                  usb_configured;            /**< Bound USB port enumerated and awake. */
    bool                  usb_ready;                 /**< Bound USB port ready (configured + DTR if required). */
    bool                  dtr;                       /**< Bound USB port DTR state. */
    bool                  rts;                       /**< Bound USB port RTS state. */
    r_rs485_line_format_t active_format;             /**< Active RS485 Baud/Data/Parity/Stop format. */
    uint32_t              rs485_to_usb_bytes;        /**< Total bytes forwarded RS485 -> USB. */
    uint32_t              usb_to_rs485_bytes;        /**< Total bytes forwarded USB -> RS485. */
    uint32_t              dropped_rs485_bytes;       /**< RS485 RX bytes intentionally dropped while USB closed. */
    uint32_t              line_format_sync_count;    /**< Successful USB -> RS485 line-format syncs. */
    uint32_t              line_format_reject_count;  /**< Unsupported USB line codings rejected (e.g., 5-bit/1.5-stop). */
    uint32_t              break_forward_count;       /**< Break pulses forwarded to RS485. */
    uint32_t              rs485_tx_err_count;        /**< R_RS485_WriteAsync() errors during forwarding. */
    r_rs485_stats_t       rs485_stats;               /**< Snapshot from R_RS485_GetStats(). */
    r_usb_cdc_stats_t     usb_stats;                 /**< Snapshot from R_USB_CDC_GetStats(usb_port). */
} r_bridge_svc_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t          R_BRIDGE_SVC_Init(r_bridge_svc_cfg_t const * const p_cfg);
fsp_err_t          R_BRIDGE_SVC_Close(void);
bool               R_BRIDGE_SVC_IsReady(void);
fsp_err_t          R_BRIDGE_SVC_Process(uint32_t elapsed_ms);

fsp_err_t          R_BRIDGE_SVC_SetEnabled(bool enabled);
bool               R_BRIDGE_SVC_IsEnabled(void);
fsp_err_t          R_BRIDGE_SVC_SetPort(r_usb_cdc_port_t new_port);
r_usb_cdc_port_t   R_BRIDGE_SVC_GetPort(void);
fsp_err_t          R_BRIDGE_SVC_SetDirection(r_bridge_svc_dir_t direction);
fsp_err_t          R_BRIDGE_SVC_SetLineFormatSync(bool enable);
fsp_err_t          R_BRIDGE_SVC_SetDropWhenDisconnected(bool enable);
fsp_err_t          R_BRIDGE_SVC_ApplyLineFormat(r_rs485_line_format_t const * const p_format);
fsp_err_t          R_BRIDGE_SVC_SendBreak(uint16_t duration_ms);
fsp_err_t          R_BRIDGE_SVC_Flush(void);
fsp_err_t          R_BRIDGE_SVC_GetStatus(r_bridge_svc_status_t * const p_status);
void               R_BRIDGE_SVC_ResetStats(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_BRIDGE_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_BRIDGE_SERVICE_H_ */
