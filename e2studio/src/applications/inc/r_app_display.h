/*******************************************************************************************************************//**
 * @file r_app_display.h
 * @brief Public interface for the R_APP_DISPLAY Display & Touch application controller.
 *
 * @details
 * Manages high-level display lifecycle, periodic non-blocking touch polling, button UI rendering/hit-testing,
 * and fault recovery above R_DISPLAY_SVC without any dependency on debug printing or blocking delays.
 *
 * @req RDISP-CR-030, RDISP-CR-031, RDISP-CR-032, RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/

#ifndef R_APP_DISPLAY_H_
#define R_APP_DISPLAY_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_display_service.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_DISPLAY R_APP_DISPLAY Application Controller
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Operational health state of the R_APP_DISPLAY controller.
 * @req RDISP-CR-030, RDISP-CR-031, RDISP-CR-034
 */
typedef enum e_r_app_display_state
{
    R_APP_DISPLAY_STATE_UNINITIALIZED = 0U, /**< Display service closed. */
    R_APP_DISPLAY_STATE_READY,              /**< Operational display and touch polling. */
    R_APP_DISPLAY_STATE_FAULT               /**< Lower-layer display error occurred; awaits Recover(). */
} r_app_display_state_t;

/**
 * @brief Initialization configuration for R_APP_DISPLAY.
 * @req RDISP-CR-030, RDISP-CR-031
 */
typedef struct st_r_app_display_cfg
{
    uint8_t  rotation;  /**< Startup orientation (R_ILI9341_ROT_*). */
    uint16_t bg_color;  /**< Startup screen clear color (RGB565). */
} r_app_display_cfg_t;

/**
 * @brief Per-tick status returned by R_APP_Display_Process().
 * @req RDISP-CR-030, RDISP-CR-032
 */
typedef struct st_r_app_display_status
{
    r_app_display_state_t       state;        /**< Current controller health state. */
    r_display_svc_touch_state_t touch;        /**< Current debounced touch state & edge event. */
    uint32_t                    touch_count;  /**< Total debounced touch-press events since Init/Recover. */
    uint32_t                    ticks_run;    /**< Total Process() ticks executed since Init/Recover. */
} r_app_display_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t             R_APP_Display_Init(r_app_display_cfg_t const * const p_cfg);
fsp_err_t             R_APP_Display_Close(void);
fsp_err_t             R_APP_Display_Process(uint32_t elapsed_ms, r_app_display_status_t * const p_status);
fsp_err_t             R_APP_Display_Recover(void);
fsp_err_t             R_APP_Display_Clear(uint16_t color);
fsp_err_t             R_APP_Display_ShowBanner(char const * const p_title, uint16_t fg_color, uint16_t bg_color);
fsp_err_t             R_APP_Display_DrawButton(r_display_svc_rect_t const * const p_rect,
                                               char const * const p_label,
                                               uint16_t fill_color,
                                               uint16_t border_color,
                                               uint16_t text_color);
bool                  R_APP_Display_IsButtonTouched(r_display_svc_rect_t const * const p_rect,
                                                    r_app_display_status_t const * const p_status);
r_app_display_state_t R_APP_Display_GetState(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_DISPLAY)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_DISPLAY_H_ */
