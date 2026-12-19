/*******************************************************************************************************************//**
 * @file r_rs485_service_cfg.h
 * @brief Smart Relay v2 board & framing configuration for the R_RS485_SVC service layer.
 *
 * @req RRS485-CR-018
 **********************************************************************************************************************/

#ifndef R_RS485_SERVICE_CFG_H_
#define R_RS485_SERVICE_CFG_H_

#include "r_rs485.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RRS485-CR-018] Default RS485 bus baudrate applied on R_RS485_SVC_Init(). */
#define R_RS485_SVC_DEFAULT_BAUDRATE        (R_RS485_DEFAULT_BAUDRATE)

/** [RRS485-CR-018] Maximum half-duplex / Modbus RTU frame payload capacity (bytes). */
#define R_RS485_SVC_MAX_FRAME_LEN           (256U)

/** [RRS485-CR-018] Inter-byte silence gap (ms) terminating an incoming RS485 frame (Modbus RTU t3.5). */
#define R_RS485_SVC_INTERBYTE_SILENCE_MS    (5U)

/** [RRS485-CR-018] Default periodic service polling cadence (ms). */
#define R_RS485_SVC_POLL_PERIOD_MS          (5U)

#ifdef __cplusplus
}
#endif

#endif /* R_RS485_SERVICE_CFG_H_ */
