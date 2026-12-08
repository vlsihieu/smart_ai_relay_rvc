/*******************************************************************************************************************//**
 * @file r_iopin_service_cfg.h
 * @brief Smart Relay v2 board configuration for the R_IOPIN_SVC 12-channel digital input service.
 *
 * @details
 * Isolates PC847 optocoupler active-low polarity, default debounce timing, polling cadence, and X1..X12 GPIO
 * pin bindings from the core R_IOPIN_SVC service logic.
 *
 * @req RIOPIN-CR-019
 **********************************************************************************************************************/

#ifndef R_IOPIN_SERVICE_CFG_H_
#define R_IOPIN_SERVICE_CFG_H_

#include "r_iopin.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RIOPIN-CR-019] Recommended periodic polling period and software debounce time (milliseconds). */
#define R_IOPIN_SVC_PROCESS_PERIOD_MS       (10U)
#define R_IOPIN_SVC_DEBOUNCE_TIME_MS        (20U)

/** [RIOPIN-CR-019] PC847 optocoupler electrical active polarity (LOW = input energized). */
#define R_IOPIN_SVC_ACTIVE_LEVEL            (BSP_IO_LEVEL_LOW)

/** [RIOPIN-CR-019] Default logical inversion mask (0x0000U = all 12 channels Normally-Open / non-inverted). */
#define R_IOPIN_SVC_DEFAULT_INVERT_MASK     (0x0000U)

/** [RIOPIN-CR-019] Board GPIO pin bindings for Smart Relay v2 channels X1..X12. */
#define R_IOPIN_SVC_X1_PIN                  (R_IOPIN_X1_PIN)
#define R_IOPIN_SVC_X2_PIN                  (R_IOPIN_X2_PIN)
#define R_IOPIN_SVC_X3_PIN                  (R_IOPIN_X3_PIN)
#define R_IOPIN_SVC_X4_PIN                  (R_IOPIN_X4_PIN)
#define R_IOPIN_SVC_X5_PIN                  (R_IOPIN_X5_PIN)
#define R_IOPIN_SVC_X6_PIN                  (R_IOPIN_X6_PIN)
#define R_IOPIN_SVC_X7_PIN                  (R_IOPIN_X7_PIN)
#define R_IOPIN_SVC_X8_PIN                  (R_IOPIN_X8_PIN)
#define R_IOPIN_SVC_X9_PIN                  (R_IOPIN_X9_PIN)
#define R_IOPIN_SVC_X10_PIN                 (R_IOPIN_X10_PIN)
#define R_IOPIN_SVC_X11_PIN                 (R_IOPIN_X11_PIN)
#define R_IOPIN_SVC_X12_PIN                 (R_IOPIN_X12_PIN)

#ifdef __cplusplus
}
#endif

#endif /* R_IOPIN_SERVICE_CFG_H_ */
