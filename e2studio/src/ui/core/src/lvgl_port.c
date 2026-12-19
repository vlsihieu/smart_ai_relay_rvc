/*******************************************************************************************************************//**
 * @file lvgl_port.c
 * @brief LVGL 8.3 display/input port for the EEZ Studio UI on RA6M5 + 3.5" ILI9488 (480x320) + XPT2046 touch.
 *
 * @details
 * - Display: the EEZ Studio screens are designed at 320x240 (screens.c root objects are 320x240). LVGL therefore
 *   renders at 320x240 with one partial draw buffer (320x20), and lvgl_port_flush() scales each flushed area
 *   into the physical 480x320 panel (x * 3/2, y * 4/3) before streaming it through R_ILI9341_WriteRawStream().
 *   The screen fills the whole 3.5" panel without touching the EEZ-generated layout (slight 12.5% vertical
 *   aspect change, 4:3 design on a 3:2 panel). lv_conf sets LV_COLOR_16_SWAP=1, so the framebuffer bytes are
 *   already big-endian RGB565; the driver converts them to the ILI9488 18-bit SPI wire format.
 * - Input: XPT2046 bit-bang driver. R_TOUCH_ReadCoordinates() returns physical 480x320 coordinates, mapped
 *   back to the 320x240 LVGL design space here. Touch calibration is OPEN-009 (see r_touch.h).
 * - Tick: LV_TICK_CUSTOM=0; the integrator feeds elapsed time through lvgl_port_handler().
 **********************************************************************************************************************/

#include "lvgl_port.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lvgl/lvgl.h"
#include "r_ili9341.h"
#include "r_touch.h"
#include "ui.h"

/* EEZ Studio UI logical design resolution (screens.c root objects are 320x240). */
#define LVGL_PORT_HOR_RES       (320U)
#define LVGL_PORT_VER_RES       (240U)
#define LVGL_PORT_BUF_LINES     (20U)

/* Physical panel resolution reported by the display driver (480x320 with R_LCD_CONTROLLER_ILI9488=1). */
#define LVGL_PORT_PHYS_HOR_RES  ((uint32_t) R_ILI9341_SCREEN_WIDTH)
#define LVGL_PORT_PHYS_VER_RES  ((uint32_t) R_ILI9341_SCREEN_HEIGHT)

/* Max scaled flush height: ceil(20 * 320 / 240) = 27 rows, +1 row margin -> 28 rows (480 x 28 px). */
#define LVGL_PORT_SCALED_LINES  ((((LVGL_PORT_BUF_LINES * LVGL_PORT_PHYS_VER_RES) + LVGL_PORT_VER_RES - 1U) / LVGL_PORT_VER_RES) + 1U)

static lv_disp_draw_buf_t g_lvgl_draw_buf;
static lv_color_t         g_lvgl_buf[LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES];
static uint16_t           g_lvgl_scaled_buf[LVGL_PORT_PHYS_HOR_RES * LVGL_PORT_SCALED_LINES];
static lv_disp_drv_t      g_lvgl_disp_drv;
static lv_indev_drv_t     g_lvgl_indev_drv;

/*******************************************************************************************************************//**
 * @brief Scales one LVGL flush area from 320x240 design space to the physical 480x320 panel and streams it.
 **********************************************************************************************************************/
static void lvgl_port_flush(lv_disp_drv_t * p_drv, lv_area_t const * const p_area, lv_color_t * p_color)
{
    uint32_t const src_x1      = (uint32_t) p_area->x1;
    uint32_t const src_y1      = (uint32_t) p_area->y1;
    uint32_t const src_x2      = (uint32_t) p_area->x2;
    uint32_t const src_y2      = (uint32_t) p_area->y2;
    uint32_t const src_w       = (src_x2 - src_x1) + 1U;
    /* Round the destination bounds UP so adjacent partial flushes tile the physical frame without gaps
     * (floor rounding loses/duplicates a row or column at 4/3 and 3/2 scale boundaries). */
    uint32_t const dst_x1      = ((src_x1 * LVGL_PORT_PHYS_HOR_RES) + LVGL_PORT_HOR_RES - 1U) / LVGL_PORT_HOR_RES;
    uint32_t const dst_x2_excl = (((src_x2 + 1U) * LVGL_PORT_PHYS_HOR_RES) + LVGL_PORT_HOR_RES - 1U) / LVGL_PORT_HOR_RES;
    uint32_t const dst_y1      = ((src_y1 * LVGL_PORT_PHYS_VER_RES) + LVGL_PORT_VER_RES - 1U) / LVGL_PORT_VER_RES;
    uint32_t const dst_y2_excl = (((src_y2 + 1U) * LVGL_PORT_PHYS_VER_RES) + LVGL_PORT_VER_RES - 1U) / LVGL_PORT_VER_RES;
    uint32_t const dst_w       = dst_x2_excl - dst_x1;
    uint32_t const dst_h       = dst_y2_excl - dst_y1;
    uint16_t const * src       = (uint16_t const *) p_color;
    fsp_err_t       err;
    uint32_t        dy;
    uint32_t        dx;

    for (dy = 0U; dy < dst_h; ++dy)
    {
        uint32_t const   gy = dst_y1 + dy;
        uint32_t         sy = (gy * LVGL_PORT_VER_RES) / LVGL_PORT_PHYS_VER_RES;
        uint16_t const * src_row;
        uint16_t *       dst_row = &g_lvgl_scaled_buf[dy * dst_w];

        if (sy < src_y1)
        {
            sy = src_y1;
        }
        else if (sy > src_y2)
        {
            sy = src_y2;
        }

        src_row = &src[(sy - src_y1) * src_w];

        for (dx = 0U; dx < dst_w; ++dx)
        {
            uint32_t const gx = dst_x1 + dx;
            uint32_t       sx = (gx * LVGL_PORT_HOR_RES) / LVGL_PORT_PHYS_HOR_RES;

            if (sx < src_x1)
            {
                sx = src_x1;
            }
            else if (sx > src_x2)
            {
                sx = src_x2;
            }

            dst_row[dx] = src_row[sx - src_x1];
        }
    }

    err = R_ILI9341_SetAddressKeepCs((uint16_t) dst_x1,
                                     (uint16_t) dst_y1,
                                     (uint16_t) (dst_x2_excl - 1U),
                                     (uint16_t) (dst_y2_excl - 1U));

    if (FSP_SUCCESS == err)
    {
        (void) R_ILI9341_WriteRawStream((uint8_t const *) g_lvgl_scaled_buf, dst_w * dst_h * 2U);
    }

    lv_disp_flush_ready(p_drv);
}

/*******************************************************************************************************************//**
 * @brief Reads the resistive-touch state/coordinate and maps physical 480x320 coordinates to 320x240 UI space.
 **********************************************************************************************************************/
static void lvgl_port_touch_read(lv_indev_drv_t * p_drv, lv_indev_data_t * p_data)
{
    uint16_t coords[2];
    uint32_t x;
    uint32_t y;

    (void) p_drv;

    if (R_TOUCH_NOT_PRESSED == R_TOUCH_IsPressed())
    {
        p_data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    if (R_TOUCH_DATA_OK != R_TOUCH_ReadCoordinates(coords))
    {
        p_data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    x = (uint32_t) coords[0];
    y = (uint32_t) coords[1];

    if (x >= LVGL_PORT_PHYS_HOR_RES)
    {
        x = LVGL_PORT_PHYS_HOR_RES - 1U;
    }
    if (y >= LVGL_PORT_PHYS_VER_RES)
    {
        y = LVGL_PORT_PHYS_VER_RES - 1U;
    }

    x = (x * LVGL_PORT_HOR_RES) / LVGL_PORT_PHYS_HOR_RES;
    y = (y * LVGL_PORT_VER_RES) / LVGL_PORT_PHYS_VER_RES;

    if (x >= LVGL_PORT_HOR_RES)
    {
        x = LVGL_PORT_HOR_RES - 1U;
    }
    if (y >= LVGL_PORT_VER_RES)
    {
        y = LVGL_PORT_VER_RES - 1U;
    }

    p_data->point.x = (lv_coord_t) x;
    p_data->point.y = (lv_coord_t) y;
    p_data->state   = LV_INDEV_STATE_PRESSED;
}

void lvgl_port_init(void)
{
    lv_init();

    lv_disp_draw_buf_init(&g_lvgl_draw_buf, g_lvgl_buf, NULL, LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES);

    lv_disp_drv_init(&g_lvgl_disp_drv);
    g_lvgl_disp_drv.hor_res  = LVGL_PORT_HOR_RES;
    g_lvgl_disp_drv.ver_res  = LVGL_PORT_VER_RES;
    g_lvgl_disp_drv.flush_cb = lvgl_port_flush;
    g_lvgl_disp_drv.draw_buf = &g_lvgl_draw_buf;
    (void) lv_disp_drv_register(&g_lvgl_disp_drv);

    lv_indev_drv_init(&g_lvgl_indev_drv);
    g_lvgl_indev_drv.type    = LV_INDEV_TYPE_POINTER;
    g_lvgl_indev_drv.read_cb = lvgl_port_touch_read;
    (void) lv_indev_drv_register(&g_lvgl_indev_drv);

    /* EEZ entry point: create_screens() + loadScreen(SCREEN_ID_HOME). Display must be registered
     * first because create_screens() queries lv_disp_get_default() to install the default theme. */
    ui_init();
}

void lvgl_port_handler(uint32_t elapsed_ms)
{
    lv_tick_inc((uint32_t) elapsed_ms);
    (void) lv_task_handler();
}
