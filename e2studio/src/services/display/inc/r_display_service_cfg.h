/*******************************************************************************************************************//**
 * @file r_display_service_cfg.h
 * @brief Board-specific display and touch configuration for the R_DISPLAY_SVC service layer.
 *
 * @req RDISP-CR-023
 **********************************************************************************************************************/

#ifndef R_DISPLAY_SERVICE_CFG_H_
#define R_DISPLAY_SERVICE_CFG_H_

#include "r_ili9341.h"

#ifdef __cplusplus
extern "C" {
#endif

/** [RDISP-CR-023] Physical panel resolution in pixels for the selected LCD controller. */
#define R_DISPLAY_SVC_PANEL_WIDTH            (R_ILI9341_SCREEN_WIDTH)
#define R_DISPLAY_SVC_PANEL_HEIGHT           (R_ILI9341_SCREEN_HEIGHT)

/** [RDISP-CR-023] Default panel orientation configured at R_DISPLAY_SVC_Init(). */
#define R_DISPLAY_SVC_DEFAULT_ROTATION       (R_ILI9341_ROT_HORIZONTAL_1)

/** [RDISP-CR-023] Default background clear color at startup. */
#define R_DISPLAY_SVC_DEFAULT_BG_COLOR       (R_ILI9341_COLOR_BLACK)

/** [RDISP-CR-023] Software debounce interval for touch press/release transitions (ms). */
#define R_DISPLAY_SVC_TOUCH_DEBOUNCE_MS      (20U)

/** [RDISP-CR-023] Recommended periodic polling interval (ms). */
#define R_DISPLAY_SVC_POLL_PERIOD_MS         (10U)

#ifdef __cplusplus
}
#endif

#endif /* R_DISPLAY_SERVICE_CFG_H_ */
