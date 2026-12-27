/*******************************************************************************************************************//**
 * @file r_gfx.c
 * @brief Implementation of the R_GFX 2D graphics middleware above the R_ILI9341 LCD driver.
 *
 * @details
 * Completely decoupled from GPIO/SPI hardware pins: all GRAM transfers delegate cleanly to R_ILI9341 APIs.
 * Fixes uint8_t X-coordinate truncation (now uint16_t for full 320px width), ASCII font bounds clamping [0x20..0x7F],
 * negative signed-to-unsigned circle coordinate wraparound, and duplicate orientation branches in DrawImage().
 *
 * @req RDISP-CR-016, RDISP-CR-017, RDISP-CR-018, RDISP-CR-019, RDISP-CR-020, RDISP-CR-021, RDISP-CR-022
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "5x5_font.h"
#include "r_gfx.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_GFX_ASCII_FIRST_PRINTABLE    (0x20U)
#define R_GFX_FONT_GLYPH_COUNT         (96U)

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static fsp_err_t r_gfx_draw_checked_pixel(int32_t px, int32_t py, uint16_t color);
static fsp_err_t r_gfx_draw_clipped_hline(int32_t x0, int32_t x1, int32_t y, uint16_t color);

/*******************************************************************************************************************//**
 * @addtogroup R_GFX
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Draws a hollow circle using the midpoint circle algorithm with bounds checking.
 * @req RDISP-CR-017
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawHollowCircle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color)
{
    fsp_err_t err;
    int32_t   cx = (int32_t) x;
    int32_t   cy = (int32_t) y;
    int32_t   px;
    int32_t   py;
    int32_t   decision_err;

    /* [RDISP-CR-017] Radius must be at least 1 pixel. */
    if (0U == radius)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Standard midpoint circle: bounding box is (2*radius + 1) x (2*radius + 1). */
    px           = (int32_t) radius;
    py           = 0;
    decision_err = 1 - (int32_t) radius;

    while (px >= py)
    {
        /* [RDISP-CR-017] Draw eight symmetrical octant points with signed bounds check. */
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx + px, cy + py, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx + py, cy + px, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx - py, cy + px, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx - px, cy + py, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx - px, cy - py, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx - py, cy - px, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx + py, cy - px, color))) { return err; }
        if (FSP_SUCCESS != (err = r_gfx_draw_checked_pixel(cx + px, cy - py, color))) { return err; }

        py++;

        if (decision_err < 0)
        {
            decision_err += (2 * py) + 1;
        }
        else
        {
            px--;
            decision_err += (2 * (py - px)) + 1;
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Draws a filled circle using bounds-checked horizontal span fills.
 * @req RDISP-CR-018
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawFilledCircle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color)
{
    fsp_err_t err;
    int32_t   cx = (int32_t) x;
    int32_t   cy = (int32_t) y;
    int32_t   px;
    int32_t   py;
    int32_t   x_change;
    int32_t   y_change;
    int32_t   radius_err;
    int32_t   w = (int32_t) R_ILI9341_GetWidth();
    int32_t   h = (int32_t) R_ILI9341_GetHeight();

    /* [RDISP-CR-018] Radius 0 draws a single pixel at (x, y). */
    if (0U == radius)
    {
        return R_ILI9341_DrawPixel(x, y, color);
    }

    /* [RDISP-CR-018] Circles partly outside the panel are clipped per span (not rejected wholesale). */
    (void) w;
    (void) h;

    px         = (int32_t) radius;
    py         = 0;
    x_change   = 1 - ((int32_t) radius * 2);
    y_change   = 0;
    radius_err = 0;

    while (px >= py)
    {
        err = r_gfx_draw_clipped_hline(cx - px, cx + px, cy + py, color);
        if (FSP_SUCCESS != err) { return err; }

        if (0 != py)
        {
            err = r_gfx_draw_clipped_hline(cx - px, cx + px, cy - py, color);
            if (FSP_SUCCESS != err) { return err; }
        }

        err = r_gfx_draw_clipped_hline(cx - py, cx + py, cy + px, color);
        if (FSP_SUCCESS != err) { return err; }

        err = r_gfx_draw_clipped_hline(cx - py, cx + py, cy - px, color);
        if (FSP_SUCCESS != err) { return err; }

        py++;
        radius_err += y_change;
        y_change += 2;

        if (((radius_err * 2) + x_change) > 0)
        {
            px--;
            radius_err += x_change;
            x_change += 2;
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Draws a hollow rectangle defined by two inclusive corner coordinates.
 * @req RDISP-CR-019
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawHollowRectCoord(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color)
{
    fsp_err_t err;
    uint16_t  left   = (x0 < x1) ? x0 : x1;
    uint16_t  right  = (x0 < x1) ? x1 : x0;
    uint16_t  top    = (y0 < y1) ? y0 : y1;
    uint16_t  bottom = (y0 < y1) ? y1 : y0;
    uint16_t  width  = (uint16_t) ((right - left) + 1U);
    uint16_t  height = (uint16_t) ((bottom - top) + 1U);

    err = R_ILI9341_DrawHorizontalLine(left, top, width, color);
    if (FSP_SUCCESS != err) { return err; }

    if (bottom != top)
    {
        err = R_ILI9341_DrawHorizontalLine(left, bottom, width, color);
        if (FSP_SUCCESS != err) { return err; }
    }

    err = R_ILI9341_DrawVerticalLine(left, top, height, color);
    if (FSP_SUCCESS != err) { return err; }

    if (right != left)
    {
        err = R_ILI9341_DrawVerticalLine(right, top, height, color);
        if (FSP_SUCCESS != err) { return err; }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Draws a filled rectangle defined by two inclusive corner coordinates.
 * @req RDISP-CR-019
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawFilledRectCoord(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color)
{
    uint16_t left   = (x0 < x1) ? x0 : x1;
    uint16_t right  = (x0 < x1) ? x1 : x0;
    uint16_t top    = (y0 < y1) ? y0 : y1;
    uint16_t bottom = (y0 < y1) ? y1 : y0;
    uint16_t lcd_w  = R_ILI9341_GetWidth();
    uint16_t lcd_h  = R_ILI9341_GetHeight();
    uint32_t width;
    uint32_t height;

    /* Clip the inclusive corners to the active display first so width/height can never wrap to 0
     * (e.g. x0 = 0, x1 = 65535 would otherwise truncate (right - left) + 1 to 0). */
    if ((left >= lcd_w) || (top >= lcd_h))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (right >= lcd_w)
    {
        right = (uint16_t) (lcd_w - 1U);
    }

    if (bottom >= lcd_h)
    {
        bottom = (uint16_t) (lcd_h - 1U);
    }

    width  = (uint32_t) (right - left) + 1U;
    height = (uint32_t) (bottom - top) + 1U;

    return R_ILI9341_DrawRectangle(left, top, (uint16_t) width, (uint16_t) height, color);
}

/*******************************************************************************************************************//**
 * @brief Renders one scaled 6x8 ASCII character at uint16_t position (x, y).
 * @req RDISP-CR-020
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawChar(char character,
                         uint16_t x,
                         uint16_t y,
                         uint16_t color,
                         uint16_t size,
                         uint16_t bg_color)
{
    fsp_err_t err;
    uint8_t   ch_raw = (uint8_t) character;
    uint8_t   glyph_idx;
    uint8_t   col;
    uint8_t   row;
    uint32_t  bg_w;
    uint32_t  bg_h;
    uint16_t  lcd_w = R_ILI9341_GetWidth();
    uint16_t  lcd_h = R_ILI9341_GetHeight();

    /* [RDISP-CR-020] Reject zero scaling factor. */
    if (0U == size)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Fully off-screen characters are clipped silently (consistent with the per-pixel foreground clip below
     * and with R_GFX_DrawText, which stops advancing once the left edge leaves the screen). */
    if ((x >= lcd_w) || (y >= lcd_h))
    {
        return FSP_SUCCESS;
    }

    /* [RDISP-CR-020] Clamp non-printable or extended bytes (> 0x7F) safely to space (index 0). */
    if (ch_raw < R_GFX_ASCII_FIRST_PRINTABLE)
    {
        glyph_idx = 0U;
    }
    else
    {
        uint16_t shifted = (uint16_t) (ch_raw - R_GFX_ASCII_FIRST_PRINTABLE);
        glyph_idx        = (shifted < R_GFX_FONT_GLYPH_COUNT) ? (uint8_t) shifted : 0U;
    }

    bg_w = (uint32_t) CHAR_WIDTH * (uint32_t) size;
    bg_h = (uint32_t) CHAR_HEIGHT * (uint32_t) size;

    if ((bg_w > 65535U) || (bg_h > 65535U))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Clip the character cell explicitly to the display so the background and foreground use the same bounds. */
    if (bg_w > (uint32_t) (lcd_w - x))
    {
        bg_w = (uint32_t) (lcd_w - x);
    }

    if (bg_h > (uint32_t) (lcd_h - y))
    {
        bg_h = (uint32_t) (lcd_h - y);
    }

    /* Draw character background cell. */
    err = R_ILI9341_DrawRectangle(x, y, (uint16_t) bg_w, (uint16_t) bg_h, bg_color);
    if (FSP_SUCCESS != err) { return err; }

    /* Draw enabled foreground glyph pixels. */
    for (col = 0U; col < (uint8_t) CHAR_WIDTH; col++)
    {
        uint8_t const col_bits = (uint8_t) font[glyph_idx][col];

        for (row = 0U; row < (uint8_t) CHAR_HEIGHT; row++)
        {
            if (0U != (col_bits & (uint8_t) (1U << row)))
            {
                uint32_t px = (uint32_t) x + ((uint32_t) col * (uint32_t) size);
                uint32_t py = (uint32_t) y + ((uint32_t) row * (uint32_t) size);

                if ((px >= (uint32_t) lcd_w) || (py >= (uint32_t) lcd_h))
                {
                    continue;
                }

                if (1U == size)
                {
                    err = R_ILI9341_DrawPixel((uint16_t) px, (uint16_t) py, color);
                }
                else
                {
                    err = R_ILI9341_DrawRectangle((uint16_t) px, (uint16_t) py, size, size, color);
                }

                if (FSP_SUCCESS != err)
                {
                    return err;
                }
            }
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Renders a null-terminated ASCII string horizontally starting at uint16_t (x, y).
 * @req RDISP-CR-021
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawText(char const * const p_text,
                         uint16_t x,
                         uint16_t y,
                         uint16_t color,
                         uint16_t size,
                         uint16_t bg_color)
{
    fsp_err_t    err;
    char const * p_cur;
    uint32_t     cur_x = (uint32_t) x;
    uint32_t     step_x;

    /* [RDISP-CR-021] Validate string pointer and scale factor. */
    if (NULL == p_text)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (0U == size)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    step_x = (uint32_t) CHAR_WIDTH * (uint32_t) size;
    p_cur  = p_text;

    while ('\0' != *p_cur)
    {
        if (cur_x >= (uint32_t) R_ILI9341_GetWidth())
        {
            break;
        }

        err = R_GFX_DrawChar(*p_cur, (uint16_t) cur_x, y, color, size, bg_color);
        if (FSP_SUCCESS != err) { return err; }

        p_cur++;
        cur_x += step_x;
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Draws a host-endian RGB565 pixel block within the active logical display dimensions.
 * @req RDISP-CR-022
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawRgb565Block(uint16_t x,
                                uint16_t y,
                                uint16_t width,
                                uint16_t height,
                                uint16_t const * const p_pixels)
{
    fsp_err_t err;
    uint16_t  lcd_w = R_ILI9341_GetWidth();
    uint16_t  lcd_h = R_ILI9341_GetHeight();

    /* [RDISP-CR-022] Validate pointer, dimensions, and active logical display bounds. */
    if ((NULL == p_pixels) || (0U == width) || (0U == height) ||
        (x >= lcd_w) || (y >= lcd_h) ||
        (width > (uint16_t) (lcd_w - x)) ||
        (height > (uint16_t) (lcd_h - y)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_ILI9341_SetAddress(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U));
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_WritePixelStream(p_pixels, (uint32_t) width * (uint32_t) height);
}

/*******************************************************************************************************************//**
 * @brief Draws a full-screen pre-formatted RGB565 image in any of the four supported orientations.
 * @req RDISP-CR-022
 **********************************************************************************************************************/
fsp_err_t R_GFX_DrawImage(uint8_t const * const p_image_bytes, uint8_t orientation)
{
    fsp_err_t err;
    uint16_t  w;
    uint16_t  h;
    uint8_t   prev_rotation;
    fsp_err_t restore_err;

    if (NULL == p_image_bytes)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Save the caller's orientation so drawing a full-screen image does not permanently change the rotation
     * (and therefore the logical width/height) used by every later GFX call. */
    prev_rotation = R_ILI9341_GetRotation();

    /* [RDISP-CR-022] Translate the R_GFX orientation flags to R_ILI9341 rotations. The flag values are
     * intentionally NOT the R_ILI9341_ROT_* values (HORIZONTAL flag is 0, ROT_VERTICAL_1 is 0), so passing
     * them straight through rotated every image by 90 degrees. Only horizontal/vertical image layouts are
     * supported here; 180-degree variants must use the R_ILI9341 streaming APIs directly. */
    switch (orientation)
    {
        case R_GFX_IMAGE_HORIZONTAL:
            err = R_ILI9341_SetRotation(R_ILI9341_ROT_HORIZONTAL_1);
            break;

        case R_GFX_IMAGE_VERTICAL:
            err = R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
            break;

        default:
            return FSP_ERR_INVALID_ARGUMENT;
    }

    if (FSP_SUCCESS != err) { return err; }

    w = R_ILI9341_GetWidth();
    h = R_ILI9341_GetHeight();

    err = R_ILI9341_SetAddressKeepCs(0U, 0U, (uint16_t) (w - 1U), (uint16_t) (h - 1U));

    if (FSP_SUCCESS == err)
    {
        err = R_ILI9341_WriteRawStream(p_image_bytes, (uint32_t) w * (uint32_t) h * 2U);
    }

    /* Always restore the previous rotation, even if the image transfer failed. */
    restore_err = R_ILI9341_SetRotation(prev_rotation);

    return (FSP_SUCCESS != err) ? err : restore_err;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Draws a pixel after verifying signed coordinates lie within active display bounds.
 * @req RDISP-CR-017
 **********************************************************************************************************************/
static fsp_err_t r_gfx_draw_checked_pixel(int32_t px, int32_t py, uint16_t color)
{
    /* Out-of-panel points are simply clipped (skipped), not an error that aborts the whole shape. */
    if ((px < 0) || (py < 0) ||
        (px >= (int32_t) R_ILI9341_GetWidth()) ||
        (py >= (int32_t) R_ILI9341_GetHeight()))
    {
        return FSP_SUCCESS;
    }

    return R_ILI9341_DrawPixel((uint16_t) px, (uint16_t) py, color);
}

static fsp_err_t r_gfx_draw_clipped_hline(int32_t x0, int32_t x1, int32_t y, uint16_t color)
{
    int32_t const w = (int32_t) R_ILI9341_GetWidth();
    int32_t const h = (int32_t) R_ILI9341_GetHeight();
    int32_t       lo = (x0 < 0) ? 0 : x0;
    int32_t       hi = (x1 >= w) ? (w - 1) : x1;

    if ((y < 0) || (y >= h) || (lo > hi))
    {
        return FSP_SUCCESS;
    }

    return R_ILI9341_DrawHorizontalLine((uint16_t) lo, (uint16_t) y, (uint16_t) ((hi - lo) + 1), color);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_GFX)
 **********************************************************************************************************************/
