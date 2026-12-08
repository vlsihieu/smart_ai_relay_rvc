/*******************************************************************************************************************//**
 * @file r_bridge_service_cfg.h
 * @brief Smart Relay v2 board & policy configuration for the R_BRIDGE_SVC USB-to-RS485 converter service.
 *
 * @req RBRIDGE-CR-006
 **********************************************************************************************************************/

#ifndef R_BRIDGE_SERVICE_CFG_H_
#define R_BRIDGE_SERVICE_CFG_H_

#include "r_usb.h"
#include "r_rs485.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RBRIDGE-CR-006] Default USB port bound to RS485 bridge (COM1 = USBHS; COM0 = USBFS remains free for CLI). */
#define R_BRIDGE_SVC_DEFAULT_USB_PORT            (R_USB_CDC_PORT_HS)

/** [RBRIDGE-CR-006] Default bridge transfer direction (bidirectional USB <-> RS485). */
#define R_BRIDGE_SVC_DEFAULT_DIRECTION           (R_BRIDGE_SVC_DIR_BIDIRECTIONAL)

/** [RBRIDGE-CR-006] Default runtime policies for industrial USB-to-RS485 conversion. */
#define R_BRIDGE_SVC_DEFAULT_ENABLED_ON_INIT     (true)
#define R_BRIDGE_SVC_DEFAULT_SYNC_LINE_FORMAT    (true)
#define R_BRIDGE_SVC_DEFAULT_FORWARD_BREAK       (true)
#define R_BRIDGE_SVC_DEFAULT_DROP_WHEN_DISCONN   (true)

/** [RBRIDGE-CR-006] Per-pump stack chunk size (bytes) and recommended poll period (ms). */
#define R_BRIDGE_SVC_CHUNK_SIZE                  (64U)
#define R_BRIDGE_SVC_POLL_PERIOD_MS              (5U)

#ifdef __cplusplus
}
#endif

#endif /* R_BRIDGE_SERVICE_CFG_H_ */
