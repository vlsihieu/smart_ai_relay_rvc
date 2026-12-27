/*******************************************************************************************************************//**
 * @file r_display_service.c
 * @brief Implementation of the R_DISPLAY_SVC unified Display + Touch service layer.
 *
 * @req RDISP-CR-023, RDISP-CR-024, RDISP-CR-025, RDISP-CR-026, RDISP-CR-027, RDISP-CR-028, RDISP-CR-029
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_display_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_display_svc_touch_rt
{
    bool     raw_pressed;
    bool     stable_pressed;
    bool     coords_valid;
    uint16_t last_x;
    uint16_t last_y;
    uint32_t debounce_elapsed_ms;
} r_display_svc_touch_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_display_svc_sat_add(uint32_t value, uint32_t increment);
static uint16_t r_display_svc_clamp_u16(uint16_t value, uint16_t max_exclusive);
static void     r_display_svc_reset_touch(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static bool                     g_r_display_svc_opened = false;
static r_display_svc_touch_rt_t g_r_display_svc_touch  = {0};
static uint32_t                 s_disp_fail_blits;       /**< Consecutive failed blits since the last recovery attempt. */
static uint32_t                 s_disp_recover_attempts; /**< Consecutive failed recovery attempts (drives backoff). */

/*******************************************************************************************************************//**
 * @addtogroup R_DISPLAY_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the ILI9341 panel, configures default orientation, clears screen, and resets touch filter.
 * @req RDISP-CR-025
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_Init(void)
{
    fsp_err_t err;

    /* [RDISP-CR-025] Prevent double initialization. */
    if (g_r_display_svc_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    err = R_ILI9341_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_ILI9341_SetRotation(R_DISPLAY_SVC_DEFAULT_ROTATION);
    if (FSP_SUCCESS != err)
    {
        (void) R_ILI9341_Close();
        return err;
    }

    err = R_ILI9341_FillScreen(R_DISPLAY_SVC_DEFAULT_BG_COLOR);
    if (FSP_SUCCESS != err)
    {
        (void) R_ILI9341_Close();
        return err;
    }

    r_display_svc_reset_touch();
    g_r_display_svc_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the display service and underlying ILI9341 SPI transport.
 * @req RDISP-CR-025
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_Close(void)
{
    fsp_err_t err;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err                    = R_ILI9341_Close();
    g_r_display_svc_opened = false;
    r_display_svc_reset_touch();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_DISPLAY_SVC is initialized.
 * @req RDISP-CR-025
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_IsReady(void)
{
    return g_r_display_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Sets active display orientation through the service boundary.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_SetRotation(uint8_t rotation)
{
    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_ILI9341_SetRotation(rotation);
}

/*******************************************************************************************************************//**
 * @brief Returns current active display width and height.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_GetDimensions(uint16_t * const p_width, uint16_t * const p_height)
{
    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_width) || (NULL == p_height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_width  = R_ILI9341_GetWidth();
    *p_height = R_ILI9341_GetHeight();

    return FSP_SUCCESS;
}

/* Shared LCD recovery policy: count consecutive failed draws across all service entry points and, past an
 * exponential backoff (200 << attempts failed draws, capped at 3 shifts), rerun the driver init and restore
 * the service rotation. Returns true when the panel was reinitialized and the caller should retry once.
 * A timed-out SPI transfer closes the transport in the driver, which would otherwise leave the panel
 * black until reboot. */
static bool r_display_svc_maybe_recover(void)
{
    uint32_t const shift = (s_disp_recover_attempts < 3U) ? s_disp_recover_attempts : 3U;

    s_disp_fail_blits++;
    if (s_disp_fail_blits < (200U << shift))
    {
        return false;
    }
    s_disp_fail_blits = 0U;
    s_disp_recover_attempts++;

    if (FSP_SUCCESS != R_ILI9341_Recover())
    {
        return false;
    }
    s_disp_recover_attempts = 0U;
    (void) R_ILI9341_SetRotation(R_DISPLAY_SVC_DEFAULT_ROTATION);

    return true;
}

/*******************************************************************************************************************//**
 * @brief Clears the entire screen to the specified RGB565 color.
 * @req RDISP-CR-026
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_Clear(uint16_t color)
{
    fsp_err_t err;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_ILI9341_FillScreen(color);
    if ((FSP_SUCCESS != err) && r_display_svc_maybe_recover())
    {
        err = R_ILI9341_FillScreen(color);
    }
    if (FSP_SUCCESS == err)
    {
        s_disp_fail_blits       = 0U;
        s_disp_recover_attempts = 0U;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Draws a filled or hollow rectangle defined by p_rect.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_DrawRect(r_display_svc_rect_t const * const p_rect, uint16_t color, bool filled)
{
    fsp_err_t err;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_rect) || (0U == p_rect->width) || (0U == p_rect->height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (filled)
    {
        err = R_ILI9341_DrawRectangle(p_rect->x, p_rect->y, p_rect->width, p_rect->height, color);
    }
    else
    {
        err = R_GFX_DrawHollowRectCoord(p_rect->x,
                                        p_rect->y,
                                        (uint16_t) (p_rect->x + p_rect->width - 1U),
                                        (uint16_t) (p_rect->y + p_rect->height - 1U),
                                        color);
    }

    if ((FSP_SUCCESS != err) && r_display_svc_maybe_recover())
    {
        err = filled ? R_ILI9341_DrawRectangle(p_rect->x, p_rect->y, p_rect->width, p_rect->height, color) :
                       R_GFX_DrawHollowRectCoord(p_rect->x,
                                                 p_rect->y,
                                                 (uint16_t) (p_rect->x + p_rect->width - 1U),
                                                 (uint16_t) (p_rect->y + p_rect->height - 1U),
                                                 color);
    }
    if (FSP_SUCCESS == err)
    {
        s_disp_fail_blits       = 0U;
        s_disp_recover_attempts = 0U;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Draws a scaled ASCII string through R_GFX.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_DrawText(char const * const p_text,
                                 uint16_t x,
                                 uint16_t y,
                                 uint16_t color,
                                 uint16_t size,
                                 uint16_t bg_color)
{
    fsp_err_t err;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_GFX_DrawText(p_text, x, y, color, size, bg_color);
    if ((FSP_SUCCESS != err) && r_display_svc_maybe_recover())
    {
        err = R_GFX_DrawText(p_text, x, y, color, size, bg_color);
    }
    if (FSP_SUCCESS == err)
    {
        s_disp_fail_blits       = 0U;
        s_disp_recover_attempts = 0U;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Draws a host-endian RGB565 pixel block within p_rect.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_DrawRgb565Block(r_display_svc_rect_t const * const p_rect,
                                        uint16_t const * const p_pixels)
{
    fsp_err_t err;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_rect) || (NULL == p_pixels))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_GFX_DrawRgb565Block(p_rect->x, p_rect->y, p_rect->width, p_rect->height, p_pixels);
    if ((FSP_SUCCESS != err) && r_display_svc_maybe_recover())
    {
        err = R_GFX_DrawRgb565Block(p_rect->x, p_rect->y, p_rect->width, p_rect->height, p_pixels);
    }
    if (FSP_SUCCESS == err)
    {
        s_disp_fail_blits       = 0U;
        s_disp_recover_attempts = 0U;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Streams a big-endian (wire-order) RGB565 pixel block into the addressed window without per-pixel conversion.
 *
 * @details
 * Intended for already byte-swapped frame buffers such as LVGL's draw buffer with LV_COLOR_16_SWAP=1. Each 16-bit
 * element is stored in panel wire order (MSB first), and the raw stream is passed straight to the LCD controller via
 * R_ILI9341_SetAddressKeepCs() + R_ILI9341_WriteRawStream().
 *
 * @req RDISP-CR-026, RDISP-CR-029
 *
 * @param[in] x           Left pixel coordinate in the active logical panel.
 * @param[in] y           Top pixel coordinate in the active logical panel.
 * @param[in] width       Block width in pixels (must be > 0 and fit within the panel).
 * @param[in] height      Block height in pixels (must be > 0 and fit within the panel).
 * @param[in] p_pixels_be Big-endian RGB565 pixel block of width * height elements.
 *
 * @retval FSP_SUCCESS              Block streamed to the panel.
 * @retval FSP_ERR_NOT_OPEN         Service not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT NULL pointer, zero size, or out-of-bounds rectangle.
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_BlitRgb565(uint16_t x,
                                   uint16_t y,
                                   uint16_t width,
                                   uint16_t height,
                                   uint16_t const * const p_pixels_be)
{
    fsp_err_t err;
    uint16_t  lcd_w;
    uint16_t  lcd_h;
    uint32_t  byte_count;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_pixels_be) || (0U == width) || (0U == height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    lcd_w = R_ILI9341_GetWidth();
    lcd_h = R_ILI9341_GetHeight();

    if ((x >= lcd_w) || (y >= lcd_h) ||
        (width > (uint16_t) (lcd_w - x)) ||
        (height > (uint16_t) (lcd_h - y)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    byte_count = (uint32_t) width * (uint32_t) height * 2U;

    err = R_ILI9341_SetAddressKeepCs(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U));
    if (FSP_SUCCESS == err)
    {
        err = R_ILI9341_WriteRawStream((uint8_t const *) p_pixels_be, byte_count);
    }

    if (FSP_SUCCESS == err)
    {
        s_disp_fail_blits       = 0U;
        s_disp_recover_attempts = 0U;

        return FSP_SUCCESS;
    }

    /* Recovery via the shared policy (see r_display_svc_maybe_recover): re-issue this block once after a
     * successful re-init so the current flush chunk is not lost. */
    if (r_display_svc_maybe_recover())
    {
        err = R_ILI9341_SetAddressKeepCs(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U));
        if (FSP_SUCCESS == err)
        {
            err = R_ILI9341_WriteRawStream((uint8_t const *) p_pixels_be, byte_count);
        }
        if (FSP_SUCCESS == err)
        {
            s_disp_fail_blits = 0U;
        }
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Non-blocking RGB565 block start (DMA/DTC scaffold). Falls back with FSP_ERR_UNSUPPORTED when DTC is absent.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_BlitRgb565Async(uint16_t x,
                                        uint16_t y,
                                        uint16_t width,
                                        uint16_t height,
                                        uint16_t const * const p_pixels_be,
                                        r_display_svc_async_cb_t done_cb,
                                        void * p_context)
{
    fsp_err_t err;
    uint16_t  lcd_w;
    uint16_t  lcd_h;
    uint32_t  byte_count;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_pixels_be) || (NULL == done_cb) || (0U == width) || (0U == height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    lcd_w = R_ILI9341_GetWidth();
    lcd_h = R_ILI9341_GetHeight();

    if ((x >= lcd_w) || (y >= lcd_h) ||
        (width > (uint16_t) (lcd_w - x)) ||
        (height > (uint16_t) (lcd_h - y)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    byte_count = (uint32_t) width * (uint32_t) height * 2U;

    err = R_ILI9341_SetAddressKeepCs(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U));
    if (FSP_SUCCESS == err)
    {
        err = R_ILI9341_WriteRawStreamAsync((uint8_t const *) p_pixels_be, byte_count, done_cb, p_context);
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Draws a full-screen RGB565 image in the specified orientation.
 * @req RDISP-CR-026, RDISP-CR-029
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_DrawImage(uint8_t const * const p_image_bytes, uint8_t orientation)
{
    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_GFX_DrawImage(p_image_bytes, orientation);
}

/*******************************************************************************************************************//**
 * @brief Polls resistive touchscreen non-blockingly, applies debounce, and outputs clamped coordinates & edges.
 *
 * @req RDISP-CR-027, RDISP-CR-029
 *
 * @param[in]  elapsed_ms Milliseconds elapsed since previous call (must be > 0U).
 * @param[out] p_state    Debounced touch state, coordinates, and edge event.
 *
 * @retval FSP_SUCCESS              Touch state updated successfully.
 * @retval FSP_ERR_NOT_OPEN         Service not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT elapsed_ms == 0U or p_state == NULL.
 **********************************************************************************************************************/
fsp_err_t R_DISPLAY_SVC_TouchProcess(uint32_t elapsed_ms, r_display_svc_touch_state_t * const p_state)
{
    bool                        raw_pressed;
    uint16_t                    coords[2];
    r_display_svc_touch_event_t edge = R_DISPLAY_SVC_TOUCH_NONE;

    if (!g_r_display_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_state))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    raw_pressed = (R_TOUCH_PRESSED == R_TOUCH_IsPressed());

    /* [RDISP-CR-027] Sample coordinates whenever panel is physically pressed. */
    if (raw_pressed)
    {
        if (R_TOUCH_DATA_OK == R_TOUCH_ReadCoordinates(coords))
        {
            g_r_display_svc_touch.last_x       = r_display_svc_clamp_u16(coords[0], R_ILI9341_GetWidth());
            g_r_display_svc_touch.last_y       = r_display_svc_clamp_u16(coords[1], R_ILI9341_GetHeight());
            g_r_display_svc_touch.coords_valid = true;
        }
    }

    /* [RDISP-CR-027] Software debounce filter for touch press/release transitions. */
    if (raw_pressed != g_r_display_svc_touch.raw_pressed)
    {
        g_r_display_svc_touch.raw_pressed         = raw_pressed;
        g_r_display_svc_touch.debounce_elapsed_ms = 0U;
    }
    else if (raw_pressed != g_r_display_svc_touch.stable_pressed)
    {
        g_r_display_svc_touch.debounce_elapsed_ms =
            r_display_svc_sat_add(g_r_display_svc_touch.debounce_elapsed_ms, elapsed_ms);

        if (g_r_display_svc_touch.debounce_elapsed_ms >= R_DISPLAY_SVC_TOUCH_DEBOUNCE_MS)
        {
            g_r_display_svc_touch.stable_pressed      = raw_pressed;
            g_r_display_svc_touch.debounce_elapsed_ms = 0U;
            edge = raw_pressed ? R_DISPLAY_SVC_TOUCH_PRESSED : R_DISPLAY_SVC_TOUCH_RELEASED;
        }
    }
    else
    {
        g_r_display_svc_touch.debounce_elapsed_ms = 0U;
    }

    p_state->is_pressed   = g_r_display_svc_touch.stable_pressed;
    p_state->coords_valid = g_r_display_svc_touch.coords_valid;
    p_state->x            = g_r_display_svc_touch.last_x;
    p_state->y            = g_r_display_svc_touch.last_y;
    p_state->event        = edge;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true while the touch panel IRQ reports an active press.
 * @req RDISP-CR-013
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchIsPressed(void)
{
    return (R_TOUCH_PRESSED == R_TOUCH_IsPressed());
}

/*******************************************************************************************************************//**
 * @brief Reads one filtered raw touch coordinate pair without applying calibration.
 * @req RDISP-CR-014, RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchReadRaw(uint16_t p_raw[2])
{
    return (R_TOUCH_DATA_OK == R_TOUCH_ReadRawCoordinates(p_raw));
}

/*******************************************************************************************************************//**
 * @brief Reads calibrated touch coordinates (stored affine calibration, else legacy fallback).
 * @req RDISP-CR-014, RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchReadCoordinates(uint16_t p_coordinates[2])
{
    return (R_TOUCH_DATA_OK == R_TOUCH_ReadCoordinates(p_coordinates));
}

/*******************************************************************************************************************//**
 * @brief Loads and validates the stored 4-corner affine touch calibration.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchCalibrationLoad(void)
{
    return R_TOUCH_CalibrationLoad();
}

/*******************************************************************************************************************//**
 * @brief Solves and applies a 4-corner affine touch calibration in RAM.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchCalibrationApply(uint16_t const p_raw[4][2], uint16_t const p_target[4][2])
{
    return R_TOUCH_CalibrationApply(p_raw, p_target);
}

/*******************************************************************************************************************//**
 * @brief Saves the active affine touch calibration to the reserved Data Flash block.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchCalibrationSave(void)
{
    return R_TOUCH_CalibrationSave();
}

/*******************************************************************************************************************//**
 * @brief Clears the stored touch calibration block and reverts to the legacy transform.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchCalibrationClear(void)
{
    return R_TOUCH_CalibrationClear();
}

/*******************************************************************************************************************//**
 * @brief Drops the runtime affine touch calibration (legacy transform active).
 * @req RDISP-CR-015
 **********************************************************************************************************************/
void R_DISPLAY_SVC_TouchCalibrationReset(void)
{
    R_TOUCH_CalibrationReset();
}

/*******************************************************************************************************************//**
 * @brief Returns true when a runtime affine touch calibration is active.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_TouchCalibrationIsCustom(void)
{
    return R_TOUCH_CalibrationIsCustom();
}

/*******************************************************************************************************************//**
 * @brief Tests whether point (x, y) lies inside p_rect.
 * @req RDISP-CR-028, RDISP-CR-029
 **********************************************************************************************************************/
bool R_DISPLAY_SVC_RectContains(r_display_svc_rect_t const * const p_rect, uint16_t x, uint16_t y)
{
    uint32_t right;
    uint32_t bottom;

    if ((NULL == p_rect) || (0U == p_rect->width) || (0U == p_rect->height))
    {
        return false;
    }

    right  = (uint32_t) p_rect->x + (uint32_t) p_rect->width;
    bottom = (uint32_t) p_rect->y + (uint32_t) p_rect->height;

    return (((uint32_t) x >= (uint32_t) p_rect->x) &&
            ((uint32_t) x < right) &&
            ((uint32_t) y >= (uint32_t) p_rect->y) &&
            ((uint32_t) y < bottom));
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_display_svc_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static uint16_t r_display_svc_clamp_u16(uint16_t value, uint16_t max_exclusive)
{
    if (0U == max_exclusive)
    {
        return 0U;
    }

    return (value >= max_exclusive) ? (uint16_t) (max_exclusive - 1U) : value;
}

static void r_display_svc_reset_touch(void)
{
    memset(&g_r_display_svc_touch, 0, sizeof(g_r_display_svc_touch));
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_DISPLAY_SVC)
 **********************************************************************************************************************/
