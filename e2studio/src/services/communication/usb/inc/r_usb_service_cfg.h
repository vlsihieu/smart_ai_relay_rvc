/*******************************************************************************************************************//**
 * @file r_usb_service_cfg.h
 * @brief Smart Relay v2 board & line-framing configuration for the R_USB_SVC Dual USB CDC service layer.
 *
 * @req RUSB-CR-019
 **********************************************************************************************************************/

#ifndef R_USB_SERVICE_CFG_H_
#define R_USB_SERVICE_CFG_H_

#include "r_usb.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RUSB-CR-019] Maximum ASCII line buffer capacity per USB CDC port (including null terminator). */
#define R_USB_SVC_MAX_LINE_LEN          (256U)

/** [RUSB-CR-019] Recommended periodic service polling cadence (ms). */
#define R_USB_SVC_POLL_PERIOD_MS        (5U)

#ifdef __cplusplus
}
#endif

#endif /* R_USB_SERVICE_CFG_H_ */
