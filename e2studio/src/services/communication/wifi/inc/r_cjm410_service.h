/*******************************************************************************************************************//**
 * @file r_cjm410_service.h
 * @brief Public interface for the R_CJM410_SVC RA6M5 FSP transport adapter & Wi-Fi service layer.
 *
 * @details
 * Bridges the portable CJM410 AT v2.6 driver onto Renesas RA6M5 FSP r_sci_uart (and optional r_ioport reset)
 * with an interrupt-safe 1 KB RX ring, automatic RX re-arming on RX completion, cooperative idle hook support
 * (keeping USB CDC & RS485 responsive during AT/boot waits, but suppressed while Init is still running),
 * SoftAP/Station provisioning helpers, and non-blocking transparent CR/LF line & raw binary I/O.
 *
 * @req RCJM410-CR-017, RCJM410-CR-018, RCJM410-CR-019, RCJM410-CR-020, RCJM410-CR-021, RCJM410-CR-022,
 *      RCJM410-CR-023, RCJM410-CR-024
 **********************************************************************************************************************/

#ifndef R_CJM410_SERVICE_H_
#define R_CJM410_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_cjm410.h"
#include "r_cjm410_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_CJM410_SVC R_CJM410 RA6M5 FSP Transport & Wi-Fi Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Cooperative idle callback invoked during blocking UART TX or AT/boot delays (e.g., USB/RS485 poll).
 * @req RCJM410-CR-018
 */
typedef void (*r_cjm410_svc_idle_hook_t)(void);

/**
 * @brief Live Watch / diagnostic snapshot for the RA6M5 CJM410 UART transport and service.
 * @req RCJM410-CR-018, RCJM410-CR-023
 */
typedef struct st_r_cjm410_svc_diag
{
    volatile uint32_t        rx_byte_count;
    volatile uint32_t        rx_overflow_count;
    volatile uint32_t        uart_error_count;
    volatile uint32_t        uart_last_event;
    volatile bool            uart_tx_done;
    volatile bool            uart_rx_started;
    volatile fsp_err_t       uart_open_err;
    volatile fsp_err_t       uart_read_err;
    volatile fsp_err_t       uart_write_err;
    volatile cjm410_status_t last_driver_status;
    volatile cjm410_at_error_t last_at_error;
} r_cjm410_svc_diag_t;

/**
 * @brief Completed CR/LF line delivered by R_CJM410_SVC_PollLine() in transparent mode.
 * @req RCJM410-CR-018, RCJM410-CR-021
 */
typedef struct st_r_cjm410_svc_line
{
    char     text[R_CJM410_SVC_LINE_BUF_SIZE]; /**< Null-terminated line with CR/LF stripped. */
    uint16_t length;                           /**< Character count in text[] (excluding NUL). */
    bool     truncated;                        /**< True if incoming line exceeded LINE_BUF_SIZE - 1. */
} r_cjm410_svc_line_t;

/** Live Watch diagnostic instance exported for e2 studio Expressions. @req RCJM410-CR-023 */
extern r_cjm410_svc_diag_t g_r_cjm410_svc_diag;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

cjm410_status_t R_CJM410_SVC_Init(r_cjm410_svc_idle_hook_t idle_hook);
cjm410_status_t R_CJM410_SVC_Close(void);
bool            R_CJM410_SVC_IsReady(void);
bool            R_CJM410_SVC_IsTransparent(void);
cjm410_t      * R_CJM410_SVC_GetDriver(void);

cjm410_status_t R_CJM410_SVC_Probe(char * const p_version, size_t version_cap);
cjm410_status_t R_CJM410_SVC_StartSoftApTcpServer(char const * const p_ssid,
                                                  char const * const p_passphrase,
                                                  uint16_t tcp_port,
                                                  bool enter_transparent);
cjm410_status_t R_CJM410_SVC_ConnectStation(char const * const p_ssid,
                                            cjm410_security_t security,
                                            cjm410_cipher_t cipher,
                                            char const * const p_passphrase,
                                            char * const p_link_resp,
                                            size_t resp_cap);

cjm410_status_t R_CJM410_SVC_EnterCommandMode(void);
cjm410_status_t R_CJM410_SVC_EnterTransparentMode(void);
cjm410_status_t R_CJM410_SVC_SendTransparent(uint8_t const * const p_data,
                                             size_t length,
                                             uint32_t timeout_ms);
cjm410_status_t R_CJM410_SVC_SendTransparentLine(char const * const p_line, uint32_t timeout_ms);
cjm410_status_t R_CJM410_SVC_PollLine(bool * const p_line_ready, r_cjm410_svc_line_t * const p_line);
cjm410_status_t R_CJM410_SVC_ReadRaw(uint8_t * const p_buf, size_t max_len, size_t * const p_read);

void            R_CJM410_SVC_FlushRx(void);
cjm410_status_t R_CJM410_SVC_GetDiag(r_cjm410_svc_diag_t * const p_diag);
void            R_CJM410_SVC_ResetDiag(void);

/**
 * @brief FSP SCI UART interrupt callback (configure Callback = wifi_cjm410_uart_callback in FSP Configurator).
 * @req RCJM410-CR-022
 */
void wifi_cjm410_uart_callback(uart_callback_args_t * p_args);

/*******************************************************************************************************************//**
 * @} (end defgroup R_CJM410_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_CJM410_SERVICE_H_ */
