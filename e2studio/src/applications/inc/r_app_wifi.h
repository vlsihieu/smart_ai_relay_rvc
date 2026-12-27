/*******************************************************************************************************************//**
 * @file r_app_wifi.h
 * @brief Public interface for the R_APP_WIFI Smart Relay Wi-Fi TCP & Transparent controller.
 *
 * @details
 * Orchestrates R_CJM410_SVC lifecycle, optional SoftAP + TCP Server provisioning, non-blocking transparent
 * line dispatch (with built-in "PING_MCU" -> "ACK_MCU\r\n" heartbeat responder), and FAULT recovery without
 * any debug-print or blocking-delay dependency in Process().
 *
 * @req RCJM410-CR-025, RCJM410-CR-026, RCJM410-CR-027, RCJM410-CR-028, RCJM410-CR-029, RCJM410-CR-030
 **********************************************************************************************************************/

#ifndef R_APP_WIFI_H_
#define R_APP_WIFI_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_cjm410_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_WIFI R_APP_WIFI Smart Relay Wi-Fi Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational state of R_APP_WIFI.
 * @req RCJM410-CR-025, RCJM410-CR-026, RCJM410-CR-029
 */
typedef enum e_r_app_wifi_state
{
    R_APP_WIFI_STATE_UNINITIALIZED = 0U, /**< Wi-Fi service is closed. */
    R_APP_WIFI_STATE_COMMAND,            /**< Open in AT command mode. */
    R_APP_WIFI_STATE_TRANSPARENT,        /**< Active transparent TCP/UDP data mode. */
    R_APP_WIFI_STATE_FAULT               /**< Provisioning or transport fault; awaits R_APP_Wifi_Recover(). */
} r_app_wifi_state_t;

/**
 * @brief Initialization configuration for R_APP_WIFI (pass NULL for defaults).
 * @req RCJM410-CR-025, RCJM410-CR-026
 */
typedef struct st_r_app_wifi_cfg
{
    bool                     configure_ap_tcp;    /**< True: provision SoftAP + TCP server & enter ATO= on Init. */
    char const             * p_ap_ssid;           /**< Optional SoftAP SSID (NULL -> "CJN-WiFi"). */
    char const             * p_ap_passphrase;     /**< Optional SoftAP WPA2 pass (NULL -> "1234567890"). */
    uint16_t                 tcp_port;            /**< TCP server port (0U -> 5000U). */
    bool                     auto_reply_ping_mcu; /**< True: reply "ACK_MCU\r\n" upon exact "PING_MCU" line. */
    r_cjm410_svc_idle_hook_t idle_hook;           /**< Optional cooperative idle hook (USB/RS485 poll). */
} r_app_wifi_cfg_t;

/**
 * @brief Per-tick status snapshot returned by R_APP_Wifi_Process().
 * @req RCJM410-CR-025, RCJM410-CR-027
 */
typedef struct st_r_app_wifi_status
{
    r_app_wifi_state_t  state;          /**< Current controller state. */
    bool                line_received;  /**< True if a complete transparent CR/LF line arrived this tick. */
    bool                ping_replied;   /**< True if "PING_MCU" was received and "ACK_MCU\r\n" transmitted. */
    r_cjm410_svc_line_t rx_line;        /**< Valid when line_received == true. */
    uint32_t            lines_rx_total; /**< Total transparent lines received since Init/Recover. */
    uint32_t            ping_ack_count; /**< Total successful "PING_MCU" -> "ACK_MCU" replies. */
} r_app_wifi_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

cjm410_status_t    R_APP_Wifi_Init(r_app_wifi_cfg_t const * const p_cfg);
cjm410_status_t    R_APP_Wifi_Close(void);
cjm410_status_t    R_APP_Wifi_Process(r_app_wifi_status_t * const p_status);
cjm410_status_t    R_APP_Wifi_Recover(void);
cjm410_status_t    R_APP_Wifi_SendLine(char const * const p_line);
cjm410_status_t    R_APP_Wifi_SendRaw(uint8_t const * const p_data, size_t length);
cjm410_status_t    R_APP_Wifi_GetDiag(r_cjm410_svc_diag_t * const p_diag);
r_app_wifi_state_t R_APP_Wifi_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_WIFI)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_WIFI_H_ */
