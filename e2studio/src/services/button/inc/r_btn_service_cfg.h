/*******************************************************************************************************************//**
 * @file r_btn_service_cfg.h
 * @brief Board-specific timing, polarity, and GPIO pin configuration for the R_BTN_SVC service layer.
 *
 * @details
 * Isolates Smart Relay RA6M5 board parameters (polling period, debounce/hold/repeat timings, active polarity, and
 * GPIO pin bindings) from the core R_BTN_SVC service logic to facilitate portability across hardware revisions.
 *
 * @req RBTN-CR-021
 **********************************************************************************************************************/

#ifndef R_BTN_SERVICE_CFG_H_
#define R_BTN_SERVICE_CFG_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include "r_btn.h"

/*******************************************************************************************************************//**
 * @defgroup R_BTN_SVC_CFG R_BTN Service Configuration
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RBTN-CR-021] Recommended periodic polling interval and timing thresholds (milliseconds). */
#define R_BTN_SVC_PROCESS_PERIOD_MS       (10U)
#define R_BTN_SVC_DEBOUNCE_TIME_MS        (20U)
#define R_BTN_SVC_LONG_PRESS_TIME_MS      (1000U)
#define R_BTN_SVC_REPEAT_START_TIME_MS    (200U)
#define R_BTN_SVC_REPEAT_PERIOD_MS        (70U)

/** [RBTN-CR-021] Active electrical polarity for all seven Smart Relay buttons (active-low with pull-up). */
#define R_BTN_SVC_ACTIVE_LEVEL            (BSP_IO_LEVEL_LOW)

/** [RBTN-CR-021] Board GPIO pin bindings for the seven Smart Relay navigation and command buttons. */
#define R_BTN_SVC_UP_PIN                  (R_BTN_UP_PIN)
#define R_BTN_SVC_DOWN_PIN                (R_BTN_DOWN_PIN)
#define R_BTN_SVC_LEFT_PIN                (R_BTN_LEFT_PIN)
#define R_BTN_SVC_RIGHT_PIN               (R_BTN_RIGHT_PIN)
#define R_BTN_SVC_OK_PIN                  (R_BTN_OK_PIN)
#define R_BTN_SVC_BACK_PIN                (R_BTN_BACK_PIN)
#define R_BTN_SVC_FRONT_PIN               (R_BTN_FRONT_PIN)

/*******************************************************************************************************************//**
 * @} (end defgroup R_BTN_SVC_CFG)
 **********************************************************************************************************************/

#endif /* R_BTN_SERVICE_CFG_H_ */
