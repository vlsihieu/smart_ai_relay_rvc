/*******************************************************************************************************************//**
 * @file r_gfx.h
 * @brief Public interface for the R_GFX 2D graphics middleware above the R_ILI9341 LCD driver.
 *
 * @details
 * Provides hardware-pin-independent 2D drawing primitives (hollow/filled circles, coordinate rectangles, scaled
 * 6x8 ASCII characters and strings, RGB565 pixel blocks, and full-screen RGB565 images).
 *
 * @req RDISP-CR-016, RDISP-CR-017, RDISP-CR-018, RDISP-CR-019, RDISP-CR-020, RDISP-CR-021, RDISP-CR-022
 **********************************************************************************************************************/

#ifndef R_GFX_H_
#define R_GFX_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdint.h>
#include "r_ili9341.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_GFX R_GFX 2D Graphics Middleware
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RDISP-CR-016] Image orientation helper flags. */
#define R_GFX_IMAGE_HORIZONTAL    (0U)
#define R_GFX_IMAGE_VERTICAL      (1U)

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_GFX_DrawHollowCircle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color);
fsp_err_t R_GFX_DrawFilledCircle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color);
fsp_err_t R_GFX_DrawHollowRectCoord(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
fsp_err_t R_GFX_DrawFilledRectCoord(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
fsp_err_t R_GFX_DrawChar(char character,
                         uint16_t x,
                         uint16_t y,
                         uint16_t color,
                         uint16_t size,
                         uint16_t bg_color);
fsp_err_t R_GFX_DrawText(char const * const p_text,
                         uint16_t x,
                         uint16_t y,
                         uint16_t color,
                         uint16_t size,
                         uint16_t bg_color);
fsp_err_t R_GFX_DrawRgb565Block(uint16_t x,
                                uint16_t y,
                                uint16_t width,
                                uint16_t height,
                                uint16_t const * const p_pixels);
fsp_err_t R_GFX_DrawImage(uint8_t const * const p_image_bytes, uint8_t orientation);

/*******************************************************************************************************************//**
 * @} (end defgroup R_GFX)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_GFX_H_ */
