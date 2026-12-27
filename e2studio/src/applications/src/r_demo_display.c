/*******************************************************************************************************************//**
 * @file r_demo_display.c
 * @brief Standalone demo for driver 04: 3.5" ILI9488 480x320 LCD + GFX + XPT2046 touch (via R_DISPLAY_SVC).
 *
 * @details
 * Draws a test pattern for the 480x320 frame (title, RGB swatches, shapes, TOUCH ME button), then polls touch
 * every 10 ms:
 *  - any touch prints "PRESSED x,y" and draws a small dot at that position;
 *  - touching the "TOUCH ME" button changes its colour and increments a hit counter;
 *  - release prints "RELEASED".
 * Touch coordinates are in the physical 480x320 frame (r_touch.h calibration OPEN-009 needs a bench check).
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "r_demo.h"
#include "r_display_service.h"
#include "common_utils.h"

#define R_DEMO_DISPLAY_TICK_MS          (10U)

#if (R_LCD_CTRL_ILI9341 == R_LCD_CONTROLLER)
/* 2.8" ILI9341 320x240 layout. */
#define R_DEMO_DISPLAY_BTN_X            (80U)
#define R_DEMO_DISPLAY_BTN_Y            (150U)
#define R_DEMO_DISPLAY_BTN_W            (160U)
#define R_DEMO_DISPLAY_BTN_H            (56U)
#define R_DEMO_DISPLAY_BTN_FONT_SIZE    (2U)
#define R_DEMO_DISPLAY_BTN_GLYPH_W      (12U)   /* CHAR_WIDTH 6 * size 2 */
#define R_DEMO_DISPLAY_BTN_GLYPH_H      (16U)   /* CHAR_HEIGHT 8 * size 2 */
#else
/* 3.5" 480x320 layout. */
#define R_DEMO_DISPLAY_BTN_X            (140U)
#define R_DEMO_DISPLAY_BTN_Y            (146U)
#define R_DEMO_DISPLAY_BTN_W            (200U)
#define R_DEMO_DISPLAY_BTN_H            (72U)
#define R_DEMO_DISPLAY_BTN_FONT_SIZE    (3U)
#define R_DEMO_DISPLAY_BTN_GLYPH_W      (18U)   /* CHAR_WIDTH 6 * size 3 */
#define R_DEMO_DISPLAY_BTN_GLYPH_H      (24U)   /* CHAR_HEIGHT 8 * size 3 */
#endif

static void demo_display_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

static char const * demo_display_ctrl_name(void)
{
    uint32_t const ctrl = (uint32_t) R_ILI9341_GetController();

    if (R_LCD_CTRL_ILI9488 == ctrl) { return "ILI9488 480x320 RGB666 (3 bytes/px)"; }
    if (R_LCD_CTRL_ST7796 == ctrl) { return "ST7796S 480x320 RGB565 (2 bytes/px)"; }
    if (R_LCD_CTRL_ILI9341 == ctrl) { return "ILI9341 320x240 RGB565 (2 bytes/px)"; }
    return "unknown";
}

static void demo_display_log_lcd_id(void)
{
    uint8_t   id[4] = { 0U, 0U, 0U, 0U };
    fsp_err_t id_err;

    id_err = R_ILI9341_SpiInit();
    if (FSP_SUCCESS == id_err)
    {
        id_err = R_ILI9341_Reset();
    }
    if (FSP_SUCCESS == id_err)
    {
        id_err = R_ILI9341_ReadId(id);
    }

    if (FSP_SUCCESS == id_err)
    {
        APP_PRINT("[DISPLAY] LCD ID4 (0xD3) = %02X %02X %02X %02X\r\n",
                  (unsigned int) id[0], (unsigned int) id[1], (unsigned int) id[2], (unsigned int) id[3]);
        APP_PRINT("[DISPLAY] Expected ILI9488: 00 94 88 00; ILI9341: 00 93 41 00; ST7796: 00 77 96 F6 (approx).\r\n");
    }
    else
    {
        APP_PRINT("[DISPLAY] LCD ID4 read failed: 0x%X\r\n", (unsigned int) id_err);
    }
}

static void demo_display_draw_button(uint16_t fill_color, uint32_t hits)
{
    r_display_svc_rect_t rect;
    r_display_svc_rect_t inner;
    char                 label[24];
    uint16_t             label_len;
    uint16_t             text_w;
    uint16_t             text_x;
    uint16_t             text_y;

    rect.x      = R_DEMO_DISPLAY_BTN_X;
    rect.y      = R_DEMO_DISPLAY_BTN_Y;
    rect.width  = R_DEMO_DISPLAY_BTN_W;
    rect.height = R_DEMO_DISPLAY_BTN_H;
    (void) R_DISPLAY_SVC_DrawRect(&rect, R_ILI9341_COLOR_WHITE, true);

    inner.x      = (uint16_t) (rect.x + 3U);
    inner.y      = (uint16_t) (rect.y + 3U);
    inner.width  = (uint16_t) (rect.width - 6U);
    inner.height = (uint16_t) (rect.height - 6U);
    (void) R_DISPLAY_SVC_DrawRect(&inner, fill_color, true);

    if (0U == hits)
    {
        (void) snprintf(label, sizeof(label), "TOUCH ME");
    }
    else
    {
        (void) snprintf(label, sizeof(label), "HIT %u", (unsigned int) hits);
    }

    label_len = (uint16_t) strlen(label);
    text_w    = (uint16_t) (label_len * R_DEMO_DISPLAY_BTN_GLYPH_W);
    text_x    = (uint16_t) (rect.x + ((rect.width - text_w) / 2U));
    text_y    = (uint16_t) (rect.y + ((rect.height - R_DEMO_DISPLAY_BTN_GLYPH_H) / 2U));
    (void) R_DISPLAY_SVC_DrawText(label, text_x, text_y, R_ILI9341_COLOR_WHITE, R_DEMO_DISPLAY_BTN_FONT_SIZE, fill_color);
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: initializes panel/touch and runs the display diagnostic loop.
 **********************************************************************************************************************/

void R_DEMO_Display_Run(void)
{
    fsp_err_t                    err;
    r_display_svc_touch_state_t  touch;
    r_display_svc_rect_t         button_rect;
    r_display_svc_rect_t         swatch;
    uint16_t                     width = 0U;
    uint16_t                     height = 0U;
    uint32_t                     hits = 0U;
    uint32_t                     releases = 0U;
    static uint16_t const        button_colors[] =
    {
        R_ILI9341_COLOR_BLUE, R_ILI9341_COLOR_ORANGE, R_ILI9341_COLOR_MAGENTA, R_ILI9341_COLOR_GREEN
    };

    demo_display_log_lcd_id();

    err = R_DISPLAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[DISPLAY] R_DISPLAY_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
        demo_display_halt();
    }

    (void) R_DISPLAY_SVC_GetDimensions(&width, &height);
    APP_PRINT("[DISPLAY] Init OK (%ux%u). Auto-detected controller: %s\r\n",
              (unsigned int) width, (unsigned int) height, demo_display_ctrl_name());
    APP_PRINT("[DISPLAY] Expect title, RGB swatches, circles/rects and a TOUCH ME button on the full frame.\r\n");
    APP_PRINT("[DISPLAY] Note: init does not verify the image; a missing panel can still return OK.\r\n");
    APP_PRINT("[DISPLAY] Tap the button: RTT logs PRESSED x,y + Button hit; RELEASED on lift.\r\n");

    (void) R_DISPLAY_SVC_Clear(R_ILI9341_COLOR_BLACK);

#if (R_LCD_CTRL_ILI9341 == R_LCD_CONTROLLER)
    /* 2.8" ILI9341 320x240 test pattern. */
    (void) R_DISPLAY_SVC_DrawText("RA6M5 DISPLAY DEMO", 12U, 8U, R_ILI9341_COLOR_CYAN, 2U, R_ILI9341_COLOR_BLACK);
    (void) R_DISPLAY_SVC_DrawText("ILI9341 320x240 + XPT2046 touch", 12U, 32U, R_ILI9341_COLOR_WHITE, 1U, R_ILI9341_COLOR_BLACK);

    swatch.x      = 12U;
    swatch.y      = 50U;
    swatch.width  = 60U;
    swatch.height = 28U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_RED, true);
    swatch.x = 80U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_GREEN, true);
    swatch.x = 148U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_BLUE, true);

    button_rect.x      = 232U;
    button_rect.y      = 46U;
    button_rect.width  = 76U;
    button_rect.height = 76U;
    (void) R_DISPLAY_SVC_DrawRect(&button_rect, R_ILI9341_COLOR_WHITE, false);

    (void) R_GFX_DrawFilledCircle(48U, 112U, 20U, R_ILI9341_COLOR_YELLOW);
    (void) R_GFX_DrawHollowCircle(104U, 112U, 20U, R_ILI9341_COLOR_MAGENTA);
    (void) R_GFX_DrawFilledRectCoord(150U, 96U, 210U, 128U, R_ILI9341_COLOR_CYAN);
    (void) R_GFX_DrawHollowRectCoord(226U, 92U, 296U, 124U, R_ILI9341_COLOR_GREEN);

    demo_display_draw_button(button_colors[0], hits);

    (void) R_DISPLAY_SVC_DrawText("Tap TOUCH ME; coordinates print on RTT", 12U, 218U, R_ILI9341_COLOR_LIGHTGREY, 1U, R_ILI9341_COLOR_BLACK);
#else
    /* 3.5" 480x320 test pattern. */
    (void) R_DISPLAY_SVC_DrawText("RA6M5 DISPLAY DEMO", 78U, 10U, R_ILI9341_COLOR_CYAN, 3U, R_ILI9341_COLOR_BLACK);
    (void) R_DISPLAY_SVC_DrawText("LCD 480x320 + XPT2046", 54U, 42U, R_ILI9341_COLOR_WHITE, 2U, R_ILI9341_COLOR_BLACK);

    swatch.x      = 24U;
    swatch.y      = 70U;
    swatch.width  = 64U;
    swatch.height = 36U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_RED, true);
    swatch.x = 96U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_GREEN, true);
    swatch.x = 168U;
    (void) R_DISPLAY_SVC_DrawRect(&swatch, R_ILI9341_COLOR_BLUE, true);

    (void) R_GFX_DrawFilledCircle(300U, 88U, 20U, R_ILI9341_COLOR_YELLOW);
    (void) R_GFX_DrawHollowCircle(352U, 88U, 20U, R_ILI9341_COLOR_MAGENTA);
    (void) R_GFX_DrawHollowRectCoord(392U, 68U, 458U, 108U, R_ILI9341_COLOR_CYAN);

    (void) R_DISPLAY_SVC_DrawText("----------------------------------------------------------------", 48U, 118U, R_ILI9341_COLOR_DARKGREY, 1U, R_ILI9341_COLOR_BLACK);

    demo_display_draw_button(button_colors[0], hits);

    (void) R_DISPLAY_SVC_DrawText("Tap TOUCH ME: button hit count + coordinates on RTT", 87U, 250U, R_ILI9341_COLOR_LIGHTGREY, 1U, R_ILI9341_COLOR_BLACK);
    (void) R_DISPLAY_SVC_DrawText("LCD 480x320 panel - XPT2046 touch", 114U, 270U, R_ILI9341_COLOR_LIGHTGREY, 1U, R_ILI9341_COLOR_BLACK);
#endif

    button_rect.x      = R_DEMO_DISPLAY_BTN_X;
    button_rect.y      = R_DEMO_DISPLAY_BTN_Y;
    button_rect.width  = R_DEMO_DISPLAY_BTN_W;
    button_rect.height = R_DEMO_DISPLAY_BTN_H;

    for (;;)
    {
        touch.is_pressed   = false;
        touch.coords_valid = false;
        touch.x            = 0U;
        touch.y            = 0U;
        touch.event        = R_DISPLAY_SVC_TOUCH_NONE;

        err = R_DISPLAY_SVC_TouchProcess(R_DEMO_DISPLAY_TICK_MS, &touch);
        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[DISPLAY] TouchProcess failed: 0x%X\r\n", (unsigned int) err);
        }
        else if (R_DISPLAY_SVC_TOUCH_PRESSED == touch.event)
        {
            APP_PRINT("[DISPLAY] PRESSED x=%u y=%u valid=%u\r\n",
                      (unsigned int) touch.x,
                      (unsigned int) touch.y,
                      (unsigned int) touch.coords_valid);

            if (touch.coords_valid)
            {
                (void) R_GFX_DrawFilledCircle(touch.x, touch.y, 4U, R_ILI9341_COLOR_WHITE);
                if (R_DISPLAY_SVC_RectContains(&button_rect, touch.x, touch.y))
                {
                    hits++;
                    demo_display_draw_button(button_colors[hits % (uint32_t) (sizeof(button_colors) / sizeof(button_colors[0]))], hits);
                    APP_PRINT("[DISPLAY] Button hit #%u\r\n", (unsigned int) hits);
                }
                else
                {
                    APP_PRINT("[DISPLAY] Touch outside button\r\n");
                }
            }
        }
        else if (R_DISPLAY_SVC_TOUCH_RELEASED == touch.event)
        {
            releases++;
            APP_PRINT("[DISPLAY] RELEASED x=%u y=%u (releases=%u)\r\n",
                      (unsigned int) touch.x,
                      (unsigned int) touch.y,
                      (unsigned int) releases);
        }
        else
        {
            /* No touch edge this tick. */
        }

        R_BSP_SoftwareDelay(R_DEMO_DISPLAY_TICK_MS, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
