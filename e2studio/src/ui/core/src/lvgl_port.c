/*******************************************************************************************************************//**
 * @file lvgl_port.c
 * @brief LVGL 8.3 display/input port for the EEZ Studio UI on RA6M5, built on the R_DISPLAY_SVC service.
 *
 * @details
 * - Display: the EEZ Studio screens are designed at 320x240 (screens.c root objects are 320x240). LVGL therefore
 *   renders at 320x240 with one partial draw buffer (320x20), and lvgl_port_flush() scales each flushed area
 *   into the physical panel (e.g. 480x320) before streaming it through R_DISPLAY_SVC_BlitRgb565().
 *   The screen fills the whole panel without touching the EEZ-generated layout (slight aspect change on 3.5"
 *   panels). lv_conf sets LV_COLOR_16_SWAP=1, so the framebuffer bytes are already big-endian RGB565; the
 *   display service passes the raw stream to the LCD driver, which converts it to the panel wire format.
 * - Input: R_DISPLAY_SVC_TouchProcess() provides the debounced touch state in physical panel coordinates,
 *   mapped back to the 320x240 LVGL design space here. Touch calibration is OPEN-009 (see r_touch.h).
 * - Tick: 1 ms SysTick ISR increments the LVGL tick; lvgl_port_delay_ms() waits with WFI to save CPU.
 **********************************************************************************************************************/

#include "lvgl_port.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bsp_api.h"
#include "r_app_config.h"
#include "r_display_service.h"
#include "r_system_service.h"
#include "r_wdt_ext.h"

/* LVGL/EEZ headers are third-party; keep this strict project's warning set applicable to our own code only. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "lvgl/lvgl.h"
#include "ui.h"
#pragma GCC diagnostic pop

/* EEZ Studio UI logical design resolution (screens.c root objects are 320x240). */
#define LVGL_PORT_HOR_RES       (320U)
#define LVGL_PORT_VER_RES       (240U)
#define LVGL_PORT_BUF_LINES     (20U)

/**
 * Async double-buffered flush scaffold (off by default). Set to 1 together with R_ILI9341_ASYNC_ENABLE once the
 * FSP DTC TX instance is wired to g_spi_master; if DTC is still missing the flush falls back to the blocking path.
 */
#ifndef LVGL_PORT_ASYNC_FLUSH
#define LVGL_PORT_ASYNC_FLUSH   (0)
#endif

/* Physical panel resolution exposed by the display service (e.g. 480x320 for ILI9488/ST7796). */
#define LVGL_PORT_PHYS_HOR_RES  ((uint32_t) R_DISPLAY_SVC_PANEL_WIDTH)
#define LVGL_PORT_PHYS_VER_RES  ((uint32_t) R_DISPLAY_SVC_PANEL_HEIGHT)

/* Max scaled flush height: ceil(20 * 320 / 240) = 27 rows, +1 row margin -> 28 rows (480 x 28 px). */
#define LVGL_PORT_SCALED_LINES  ((((LVGL_PORT_BUF_LINES * LVGL_PORT_PHYS_VER_RES) + LVGL_PORT_VER_RES - 1U) / LVGL_PORT_VER_RES) + 1U)

static lv_disp_draw_buf_t g_lvgl_draw_buf;
static lv_color_t         g_lvgl_buf[LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES];
#if (LVGL_PORT_ASYNC_FLUSH != 0)
static lv_color_t         g_lvgl_buf2[LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES];
static lv_disp_drv_t *    g_lvgl_flush_drv;
static volatile bool      g_lvgl_flush_busy;
#endif
static uint16_t           g_lvgl_scaled_buf[LVGL_PORT_PHYS_HOR_RES * LVGL_PORT_SCALED_LINES];
static uint16_t           g_lvgl_x_map[LVGL_PORT_PHYS_HOR_RES];
static lv_disp_drv_t      g_lvgl_disp_drv;
static lv_indev_drv_t     g_lvgl_indev_drv;
static uint32_t           g_lvgl_touch_last_tick;
static bool               g_lvgl_systick_ok;
static uint32_t           s_lvgl_wdt_kick_tick;

#if (APP_DEMO_SELECT == APP_DEMO_APP) || (APP_DEMO_SELECT == APP_DEMO_UI)
void SysTick_Handler(void);

/*******************************************************************************************************************//**
 * @brief 1 ms SysTick ISR feeding the LVGL tick so animations/input stay real-time even while the main loop renders.
 **********************************************************************************************************************/
void SysTick_Handler(void)
{
    lv_tick_inc(1U);
    R_WDT_EXT_TickIsr();
}
#endif

/* A full redraw (screen change / menu entry) renders + flushes the whole 480x320 frame inside one
 * lv_task_handler() call. At 20 MHz SPI the pixel stream alone takes ~120 ms, so the interval between the
 * watchdog services at the top of R_APP_Runtime_Loop5ms() can exceed the ~200 ms external / ~210 ms internal
 * watchdog timeouts and reset the MCU mid-transition. The flush callback runs per 20-line chunk, so service
 * both watchdogs from there (rate-limited to 20 ms) to keep long redraws alive. Both calls are no-ops until
 * the respective watchdog is actually enabled/opened. */
static void lvgl_port_service_watchdogs(void)
{
    uint32_t const now = lv_tick_get();

    if ((uint32_t) (now - s_lvgl_wdt_kick_tick) >= 20U)
    {
        s_lvgl_wdt_kick_tick = now;
        R_WDT_EXT_KickNow();
        (void) R_SYS_SVC_WdtRefreshForce();
    }
}

#if (LVGL_PORT_ASYNC_FLUSH != 0)
/*******************************************************************************************************************//**
 * @brief SPI/DTC completion callback: releases the buffer and tells LVGL the async flush finished.
 **********************************************************************************************************************/
static void lvgl_port_flush_done(fsp_err_t err, void * p_context)
{
    (void) err;
    (void) p_context;

    g_lvgl_flush_busy = false;
    if (NULL != g_lvgl_flush_drv)
    {
        lv_disp_flush_ready(g_lvgl_flush_drv);
    }
}
#endif

/*******************************************************************************************************************//**
 * @brief Scales one LVGL flush area from 320x240 design space to the physical panel and streams it.
 *
 * @note  Native 320x240 panels use a zero-copy fast path: the LVGL draw buffer is already big-endian RGB565
 *        (LV_COLOR_16_SWAP=1) in the exact physical coordinates. Larger panels use a precomputed X map to avoid
 *        integer divisions in the per-pixel loop.
 **********************************************************************************************************************/
static void lvgl_port_flush(lv_disp_drv_t * p_drv, lv_area_t const * const p_area, lv_color_t * p_color)
{
    lvgl_port_service_watchdogs();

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
    uint32_t        dy;
    uint32_t        dx;
    fsp_err_t       blit_err;

    /* Native 320x240 panel: stream LVGL's RGB565 buffer directly (no scaling copy, no per-pixel conversion). */
    if ((LVGL_PORT_PHYS_HOR_RES == LVGL_PORT_HOR_RES) && (LVGL_PORT_PHYS_VER_RES == LVGL_PORT_VER_RES))
    {
#if (LVGL_PORT_ASYNC_FLUSH != 0)
        while (g_lvgl_flush_busy)
        {
            __WFI();
        }
        g_lvgl_flush_drv  = p_drv;
        g_lvgl_flush_busy = true;
        if (FSP_SUCCESS == R_DISPLAY_SVC_BlitRgb565Async((uint16_t) src_x1,
                                                         (uint16_t) src_y1,
                                                         (uint16_t) src_w,
                                                         (uint16_t) ((src_y2 - src_y1) + 1U),
                                                         src,
                                                         lvgl_port_flush_done,
                                                         NULL))
        {
            return;
        }
        g_lvgl_flush_busy = false;
        g_lvgl_flush_drv  = NULL;
#endif
        blit_err = R_DISPLAY_SVC_BlitRgb565((uint16_t) src_x1,
                                            (uint16_t) src_y1,
                                            (uint16_t) src_w,
                                            (uint16_t) ((src_y2 - src_y1) + 1U),
                                            src);
        if (FSP_SUCCESS != blit_err)
        {
            /* Panel transport failed (service recovery may not have fired yet): redraw the whole screen
             * next frame so GRAM garbage from a partial transfer does not stick. */
            lv_obj_t * const act = lv_scr_act();
            if (NULL != act)
            {
                lv_obj_invalidate(act);
            }
        }
        lv_disp_flush_ready(p_drv);
        return;
    }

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
            uint32_t       sx = (uint32_t) g_lvgl_x_map[gx];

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

    blit_err = R_DISPLAY_SVC_BlitRgb565((uint16_t) dst_x1,
                                        (uint16_t) dst_y1,
                                        (uint16_t) dst_w,
                                        (uint16_t) dst_h,
                                        g_lvgl_scaled_buf);

    if (FSP_SUCCESS != blit_err)
    {
        /* See the native-panel path above: force a full redraw after a failed transfer. */
        lv_obj_t * const act = lv_scr_act();
        if (NULL != act)
        {
            lv_obj_invalidate(act);
        }
    }

    lv_disp_flush_ready(p_drv);
}

/*******************************************************************************************************************//**
 * @brief Reads the debounced touch state through R_DISPLAY_SVC and maps physical panel coordinates to 320x240 UI space.
 **********************************************************************************************************************/
static void lvgl_port_touch_read(lv_indev_drv_t * p_drv, lv_indev_data_t * p_data)
{
#if (APP_INPUT_TOUCH_ENABLED == 0)
    /* Buttons-only mode (APP_INPUT_MODE_SELECT): the touch panel is never polled. */
    (void) p_drv;
    p_data->state = LV_INDEV_STATE_RELEASED;
#else
    r_display_svc_touch_state_t touch;
    uint32_t                    now;
    uint32_t                    elapsed;
    uint32_t                    x;
    uint32_t                    y;

    (void) p_drv;

    now                    = lv_tick_get();
    elapsed                = now - g_lvgl_touch_last_tick;
    g_lvgl_touch_last_tick = now;

    if (0U == elapsed)
    {
        elapsed = 1U;
    }

    if ((FSP_SUCCESS != R_DISPLAY_SVC_TouchProcess(elapsed, &touch)) ||
        (!touch.is_pressed) || (!touch.coords_valid))
    {
        p_data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    x = (uint32_t) touch.x;
    y = (uint32_t) touch.y;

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
#endif
}

/*******************************************************************************************************************//**
 * @brief Initializes LVGL, registers display/input drivers, loads the EEZ UI and starts the 1 ms SysTick.
 **********************************************************************************************************************/

void lvgl_port_init(void)
{
    uint32_t i;

    g_lvgl_touch_last_tick = 0U;
    g_lvgl_systick_ok      = false;
#if (LVGL_PORT_ASYNC_FLUSH != 0)
    g_lvgl_flush_drv       = NULL;
    g_lvgl_flush_busy      = false;
#endif

    for (i = 0U; i < LVGL_PORT_PHYS_HOR_RES; i++)
    {
        uint32_t const sx = (i * LVGL_PORT_HOR_RES) / LVGL_PORT_PHYS_HOR_RES;
        g_lvgl_x_map[i] = (uint16_t) ((sx >= LVGL_PORT_HOR_RES) ? (LVGL_PORT_HOR_RES - 1U) : sx);
    }

    lv_init();

#if (LVGL_PORT_ASYNC_FLUSH != 0)
    lv_disp_draw_buf_init(&g_lvgl_draw_buf, g_lvgl_buf, g_lvgl_buf2, LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES);
#else
    lv_disp_draw_buf_init(&g_lvgl_draw_buf, g_lvgl_buf, NULL, LVGL_PORT_HOR_RES * LVGL_PORT_BUF_LINES);
#endif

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

    /* Real 1 ms LVGL tick from SysTick; keeps animations/input hardware-timed even while flush blocks. */
#if (APP_DEMO_SELECT == APP_DEMO_APP) || (APP_DEMO_SELECT == APP_DEMO_UI)
    if (0U != SystemCoreClock)
    {
        g_lvgl_systick_ok = (0U == SysTick_Config(SystemCoreClock / 1000U));
    }
#endif
}

/*******************************************************************************************************************//**
 * @brief Runs the LVGL task handler for one loop iteration (watchdogs serviced inside).
 **********************************************************************************************************************/

void lvgl_port_handler(uint32_t elapsed_ms)
{
    if (!g_lvgl_systick_ok)
    {
        lv_tick_inc((uint32_t) elapsed_ms);
    }
    lvgl_port_service_watchdogs();
    (void) lv_task_handler();
}

/*******************************************************************************************************************//**
 * @brief Returns the current LVGL tick in milliseconds.
 **********************************************************************************************************************/

uint32_t lvgl_port_get_tick_ms(void)
{
    return (uint32_t) lv_tick_get();
}

/*******************************************************************************************************************//**
 * @brief Delays for the given milliseconds (WFI-based while SysTick runs).
 **********************************************************************************************************************/

void lvgl_port_delay_ms(uint32_t ms)
{
    uint32_t start;

    if (0U == ms)
    {
        return;
    }

    if (!g_lvgl_systick_ok)
    {
        R_BSP_SoftwareDelay(ms, BSP_DELAY_UNITS_MILLISECONDS);
        return;
    }

    start = lvgl_port_get_tick_ms();
    while ((uint32_t) (lvgl_port_get_tick_ms() - start) < ms)
    {
        __WFI();
    }
}
