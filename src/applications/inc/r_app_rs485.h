/*******************************************************************************************************************//**
 * @file r_app_rs485.h
 * @brief Public interface for the R_APP_RS485 Smart Relay RS485 bus & transaction controller.
 *
 * @details
 * Manages RS485 service lifecycle, half-duplex request-response timeout tracking, Modbus/raw frame dispatch,
 * consecutive bus error escalation (READY / DEGRADED / FAULT), and recovery without debug-print or delay dependencies.
 *
 * @req RRS485-CR-025, RRS485-CR-026, RRS485-CR-027, RRS485-CR-028, RRS485-CR-029, RRS485-CR-030
 **********************************************************************************************************************/

#ifndef R_APP_RS485_H_
#define R_APP_RS485_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_rs485_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_RS485 R_APP_RS485 Bus & Transaction Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RRS485-CR-025] Default response timeout (ms) and consecutive fault threshold. */
#define R_APP_RS485_DEFAULT_RESPONSE_TIMEOUT_MS  (250U)
#define R_APP_RS485_DEFAULT_MAX_ERRORS           (3U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of R_APP_RS485.
 * @req RRS485-CR-025, RRS485-CR-026, RRS485-CR-029
 */
typedef enum e_r_app_rs485_state
{
    R_APP_RS485_STATE_UNINITIALIZED = 0U, /**< RS485 service is closed. */
    R_APP_RS485_STATE_READY,              /**< Operational with zero consecutive transaction errors. */
    R_APP_RS485_STATE_DEGRADED,           /**< Experiencing transient timeouts/errors below threshold. */
    R_APP_RS485_STATE_FAULT               /**< Error threshold reached; awaits R_APP_Rs485_Recover(). */
} r_app_rs485_state_t;

/**
 * @brief Initialization configuration for R_APP_RS485 (pass NULL for defaults).
 * @req RRS485-CR-025, RRS485-CR-026
 */
typedef struct st_r_app_rs485_cfg
{
    uint32_t baud_rate;              /**< Startup baudrate (0U = R_RS485_SVC_DEFAULT_BAUDRATE). */
    uint32_t response_timeout_ms;    /**< Half-duplex request response timeout in ms (must be > 0U). */
    uint8_t  max_consecutive_errors; /**< Consecutive error threshold for FAULT (must be > 0U). */
} r_app_rs485_cfg_t;

/**
 * @brief Per-tick status reported by R_APP_Rs485_Process().
 * @req RRS485-CR-025, RRS485-CR-027
 */
typedef struct st_r_app_rs485_status
{
    r_app_rs485_state_t state;              /**< Current controller health state. */
    bool                frame_received;     /**< True if a complete RX frame arrived this cycle. */
    bool                response_timed_out; /**< True if an active request timed out waiting for reply. */
    bool                awaiting_response;  /**< True while a request is awaiting a bus reply. */
    r_rs485_svc_frame_t rx_frame;           /**< Valid when frame_received == true. */
    uint32_t            consecutive_errors; /**< Current consecutive bus error / timeout count. */
    uint32_t            frames_rx_total;    /**< Total frames received since Init/Recover. */
    uint32_t            frames_tx_total;    /**< Total frames transmitted since Init/Recover. */
} r_app_rs485_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t           R_APP_Rs485_Init(r_app_rs485_cfg_t const * const p_cfg);
fsp_err_t           R_APP_Rs485_Close(void);
fsp_err_t           R_APP_Rs485_Process(uint32_t elapsed_ms, r_app_rs485_status_t * const p_status);
fsp_err_t           R_APP_Rs485_Recover(void);
fsp_err_t           R_APP_Rs485_SendRaw(uint8_t const * const p_data, uint16_t length, bool expect_reply);
fsp_err_t           R_APP_Rs485_SendModbusRequest(uint8_t const * const p_pdu,
                                                  uint16_t pdu_length,
                                                  bool expect_reply);
fsp_err_t           R_APP_Rs485_SetBaudRate(uint32_t baud_rate);
r_app_rs485_state_t R_APP_Rs485_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_RS485)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_RS485_H_ */
