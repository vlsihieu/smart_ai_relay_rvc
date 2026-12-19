/*******************************************************************************************************************//**
 * @file r_rs485_service.h
 * @brief Public interface for the R_RS485_SVC framed RS485 & Modbus RTU transport service.
 *
 * @details
 * Wraps the R_RS485 driver with monotonic watchdog maintenance, inter-byte silence RX frame assembly,
 * CRC-16/Modbus calculation and validation, non-blocking frame transmission, and clean baudrate control
 * with zero debug-print or blocking-delay dependency.
 *
 * @req RRS485-CR-018, RRS485-CR-019, RRS485-CR-020, RRS485-CR-021, RRS485-CR-022, RRS485-CR-023, RRS485-CR-024
 **********************************************************************************************************************/

#ifndef R_RS485_SERVICE_H_
#define R_RS485_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_rs485.h"
#include "r_rs485_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_RS485_SVC R_RS485 Framed Transport Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Completed RS485 frame delivered by R_RS485_SVC_Process().
 * @req RRS485-CR-019, RRS485-CR-021
 */
typedef struct st_r_rs485_svc_frame
{
    uint8_t  data[R_RS485_SVC_MAX_FRAME_LEN]; /**< Assembled frame payload bytes. */
    uint16_t length;                          /**< Number of valid bytes in data[]. */
    bool     crc_valid;                       /**< True if length >= 4 and trailing LE CRC-16/Modbus matches. */
    bool     truncated;                       /**< True if incoming frame exceeded R_RS485_SVC_MAX_FRAME_LEN. */
} r_rs485_svc_frame_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_RS485_SVC_Init(uint32_t baud_rate);
fsp_err_t R_RS485_SVC_Close(void);
bool      R_RS485_SVC_IsReady(void);

fsp_err_t R_RS485_SVC_Process(uint32_t elapsed_ms,
                              bool * const p_frame_ready,
                              r_rs485_svc_frame_t * const p_frame);
fsp_err_t R_RS485_SVC_SendFrame(uint8_t const * const p_data, uint16_t length);
fsp_err_t R_RS485_SVC_SendModbusFrame(uint8_t const * const p_pdu, uint16_t pdu_length);
fsp_err_t R_RS485_SVC_SetBaudRate(uint32_t baud_rate);
fsp_err_t R_RS485_SVC_GetStats(r_rs485_stats_t * const p_stats);
bool      R_RS485_SVC_IsTxBusy(void);
void      R_RS485_SVC_Flush(void);

uint16_t  R_RS485_SVC_CalcCrc16(uint8_t const * const p_data, uint16_t length);
bool      R_RS485_SVC_VerifyModbusCrc(uint8_t const * const p_frame, uint16_t length);

/*******************************************************************************************************************//**
 * @} (end defgroup R_RS485_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_RS485_SERVICE_H_ */
