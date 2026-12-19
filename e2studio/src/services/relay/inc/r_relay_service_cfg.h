/*******************************************************************************************************************//**
 1* @file r_relay_service_cfg.h
 * @brief Smart Relay v2 board & safety configuration for the R_RELAY_SVC service layer.
 *
 * @req RRELAY-CR-018
 **********************************************************************************************************************/

#ifndef R_RELAY_SERVICE_CFG_H_
#define R_RELAY_SERVICE_CFG_H_

#include "r_relay.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RRELAY-CR-018] Recommended service polling period and contact protection timings (ms). */
#define R_RELAY_SVC_PROCESS_PERIOD_MS         (10U)
#define R_RELAY_SVC_MIN_SWITCH_INTERVAL_MS    (50U)
#define R_RELAY_SVC_MAX_PULSE_DURATION_MS     (3600000U)

/** [RRELAY-CR-018] Active electrical polarity on Smart Relay v2 (HIGH drives ULN2803 -> energizes coil). */
#define R_RELAY_SVC_ACTIVE_LEVEL              (BSP_IO_LEVEL_HIGH)

/** [RRELAY-CR-018] Default boot-up and fail-safe close relay masks (0x00U = all OFF). */
#define R_RELAY_SVC_INITIAL_STATE_MASK        (0x00U)
#define R_RELAY_SVC_SAFE_STATE_MASK           (0x00U)

/** [RRELAY-CR-018] Board GPIO pin bindings for Y1..Y8. */
#define R_RELAY_SVC_Y1_PIN                    (R_RELAY_Y1_PIN)
#define R_RELAY_SVC_Y2_PIN                    (R_RELAY_Y2_PIN)
#define R_RELAY_SVC_Y3_PIN                    (R_RELAY_Y3_PIN)
#define R_RELAY_SVC_Y4_PIN                    (R_RELAY_Y4_PIN)
#define R_RELAY_SVC_Y5_PIN                    (R_RELAY_Y5_PIN)
#define R_RELAY_SVC_Y6_PIN                    (R_RELAY_Y6_PIN)
#define R_RELAY_SVC_Y7_PIN                    (R_RELAY_Y7_PIN)
#define R_RELAY_SVC_Y8_PIN                    (R_RELAY_Y8_PIN)

#ifdef __cplusplus
}
#endif

#endif /* R_RELAY_SERVICE_CFG_H_ */
