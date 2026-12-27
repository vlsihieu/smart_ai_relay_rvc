/*******************************************************************************************************************//**
 * @file r_display_service.h
 * @brief Public interface for the R_DISPLAY_SVC unified Display + Touch service layer.
 *
 * @details
 * Unifies ILI9341 display lifecycle, 2D graphics rendering (R_GFX), and non-blocking debounced resistive touch
 * acquisition (R_TOUCH) behind a single service boundary with zero debug-print dependencies.
 *
 * @req RDISP-CR-023, RDISP-CR-024, RDISP-CR-025, RDISP-CR-026, RDISP-CR-027, RDISP-CR-028, RDISP-CR-029
 **********************************************************************************************************************/

#ifndef R_DISPLAY_SERVICE_H_
#define R_DISPLAY_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_ili9341.h"
#include "r_touch.h"
#include "r_gfx.h"
#include "r_display_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_DISPLAY_SVC R_DISPLAY Unified Display & Touch Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Debounced touch event flags reported per R_DISPLAY_SVC_TouchProcess() tick.
 * @req RDISP-CR-024, RDISP-CR-027
 */
typedef enum e_r_display_svc_touch_event
{
    R_DISPLAY_SVC_TOUCH_NONE     = 0x00U, /**< No touch edge transition this cycle. */
    R_DISPLAY_SVC_TOUCH_PRESSED  = 0x01U, /**< Debounced touch-down edge. */
    R_DISPLAY_SVC_TOUCH_RELEASED = 0x02U  /**< Debounced touch-up edge. */
} r_display_svc_touch_event_t;

/**
 * @brief Rectangular bounding box used for UI rendering and touch hit-testing.
 * @req RDISP-CR-024, RDISP-CR-028
 */
typedef struct st_r_display_svc_rect
{
    uint16_t x;      /**< Left X coordinate in pixels. */
    uint16_t y;      /**< Top Y coordinate in pixels. */
    uint16_t width;  /**< Width in pixels. */
    uint16_t height; /**< Height in pixels. */
} r_display_svc_rect_t;

/**
 * @brief Debounced touchscreen state and coordinates returned by R_DISPLAY_SVC_TouchProcess().
 * @req RDISP-CR-024, RDISP-CR-027
 */
typedef struct st_r_display_svc_touch_state
{
    bool                        is_pressed;   /**< Current debounced touch state (true = pressed). */
    bool                        coords_valid; /**< True when (x, y) holds a valid calibrated sample. */
    uint16_t                    x;            /**< Clamped logical X coordinate [0, width - 1]. */
    uint16_t                    y;            /**< Clamped logical Y coordinate [0, height - 1]. */
    r_display_svc_touch_event_t event;        /**< Edge event generated during this tick. */
} r_display_svc_touch_state_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_DISPLAY_SVC_Init(void);
fsp_err_t R_DISPLAY_SVC_Close(void);
bool      R_DISPLAY_SVC_IsReady(void);

fsp_err_t R_DISPLAY_SVC_SetRotation(uint8_t rotation);
fsp_err_t R_DISPLAY_SVC_GetDimensions(uint16_t * const p_width, uint16_t * const p_height);
fsp_err_t R_DISPLAY_SVC_Clear(uint16_t color);
fsp_err_t R_DISPLAY_SVC_DrawRect(r_display_svc_rect_t const * const p_rect, uint16_t color, bool filled);
fsp_err_t R_DISPLAY_SVC_DrawText(char const * const p_text,
                                 uint16_t x,
                                 uint16_t y,
                                 uint16_t color,
                                 uint16_t size,
                                 uint16_t bg_color);
fsp_err_t R_DISPLAY_SVC_DrawRgb565Block(r_display_svc_rect_t const * const p_rect,
                                        uint16_t const * const p_pixels);
fsp_err_t R_DISPLAY_SVC_BlitRgb565(uint16_t x,
                                   uint16_t y,
                                   uint16_t width,
                                   uint16_t height,
                                   uint16_t const * const p_pixels_be);

/** Completion callback for R_DISPLAY_SVC_BlitRgb565Async() (called from SPI/DTC completion ISR). */
typedef void (*r_display_svc_async_cb_t)(fsp_err_t err, void * p_context);

/**
 * @brief Non-blocking variant of R_DISPLAY_SVC_BlitRgb565() for DMA/DTC-ready RGB565 panels.
 *
 * @details Prepares the GRAM window and starts one asynchronous raw transfer; done_cb runs on completion. When
 *          async transport is disabled or DTC is not wired the call returns FSP_ERR_UNSUPPORTED and CS is released.
 */
fsp_err_t R_DISPLAY_SVC_BlitRgb565Async(uint16_t x,
                                        uint16_t y,
                                        uint16_t width,
                                        uint16_t height,
                                        uint16_t const * const p_pixels_be,
                                        r_display_svc_async_cb_t done_cb,
                                        void * p_context);
fsp_err_t R_DISPLAY_SVC_DrawImage(uint8_t const * const p_image_bytes, uint8_t orientation);

fsp_err_t R_DISPLAY_SVC_TouchProcess(uint32_t elapsed_ms, r_display_svc_touch_state_t * const p_state);
bool      R_DISPLAY_SVC_RectContains(r_display_svc_rect_t const * const p_rect, uint16_t x, uint16_t y);

/* Touch calibration and diagnostics wrappers (UI/runtime never call R_TOUCH_* directly). */
bool      R_DISPLAY_SVC_TouchIsPressed(void);
bool      R_DISPLAY_SVC_TouchReadRaw(uint16_t p_raw[2]);
bool      R_DISPLAY_SVC_TouchReadCoordinates(uint16_t p_coordinates[2]);
bool      R_DISPLAY_SVC_TouchCalibrationLoad(void);
bool      R_DISPLAY_SVC_TouchCalibrationApply(uint16_t const p_raw[4][2], uint16_t const p_target[4][2]);
bool      R_DISPLAY_SVC_TouchCalibrationSave(void);
bool      R_DISPLAY_SVC_TouchCalibrationClear(void);
void      R_DISPLAY_SVC_TouchCalibrationReset(void);
bool      R_DISPLAY_SVC_TouchCalibrationIsCustom(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_DISPLAY_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_DISPLAY_SERVICE_H_ */
