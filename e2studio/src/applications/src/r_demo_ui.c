/*******************************************************************************************************************//**
 * @file r_demo_ui.c
 * @brief Standalone demo for module 10: LVGL 8.3 + EEZ Studio UI on ILI9341 + XPT2046.
 *
 * @details
 *  - Initializes the display service (3.5" ILI9488 480x320 panel + SPI + touch), then lvgl_port_init()
 *    (lv_init + display/indev drivers + ui_init(), which now loads SCREEN_ID_HOME first).
 *  - Calls lvgl_port_handler(5) every 5 ms to feed the LVGL tick and task handler. LVGL owns touch input.
 *  - The EEZ Studio layout is designed at 320x240; lvgl_port_flush() scales it to the full 480x320 panel.
 *  - Cycles through the 15 EEZ screens every 4 s with loadScreen() and logs the screen name over RTT.
 *    After QR_SCREEN it wraps to MAIN_MENU (HOME is shown first at boot).
 *  - The EEZ export currently has no widget actions bound (see docs/modules/10-ui-lvgl-eez.md); touch still gives
 *    LVGL press feedback.
 **********************************************************************************************************************/

#include <stdint.h>
#include "r_demo.h"
#include "r_display_service.h"
#include "lvgl_port.h"

/* ui.h pulls in the LVGL headers; keep this strict project's warning set applicable to our own code only. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "ui.h"
#pragma GCC diagnostic pop

#include "common_utils.h"

#define R_DEMO_UI_TICK_MS       (5U)
#define R_DEMO_UI_SCREEN_MS     (4000U)

static char const * const g_demo_ui_screen_names[] =
{
    "MAIN_MENU",
    "HOME",
    "PROGRAMS",
    "PROGRAM_DETAIL",
    "PROGRAM_ACTIONS",
    "AI_MODULES",
    "AI_DETAIL",
    "AI_ACTIONS",
    "RELAY_CONTROL",
    "RELAY_SCHEDULE",
    "STATUS_SYSTEM",
    "STATUS_NETWORK",
    "STATUS_DIAG",
    "SETTINGS",
    "QR_SCREEN"
};

static void demo_ui_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

static char const * demo_ui_ctrl_name(void)
{
    uint32_t const ctrl = (uint32_t) R_ILI9341_GetController();

    if (R_LCD_CTRL_ILI9488 == ctrl) { return "ILI9488 480x320 RGB666 (3 bytes/px)"; }
    if (R_LCD_CTRL_ST7796 == ctrl) { return "ST7796S 480x320 RGB565 (2 bytes/px)"; }
    if (R_LCD_CTRL_ILI9341 == ctrl) { return "ILI9341 320x240 RGB565 (2 bytes/px)"; }
    return "unknown";
}

static void demo_ui_log_lcd_id(void)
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
        APP_PRINT("[UI] LCD ID4 (0xD3) = %02X %02X %02X %02X\r\n",
                  (unsigned int) id[0], (unsigned int) id[1], (unsigned int) id[2], (unsigned int) id[3]);
        APP_PRINT("[UI] Expected ILI9488: 00 94 88 00; ILI9341: 00 93 41 00; ST7796: 00 77 96 F6 (approx).\r\n");
    }
    else
    {
        APP_PRINT("[UI] LCD ID4 read failed: 0x%X\r\n", (unsigned int) id_err);
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: runs the LVGL/EEZ UI demo (HOME first, no runtime services).
 **********************************************************************************************************************/

void R_DEMO_Ui_Run(void)
{
    fsp_err_t          err;
    enum ScreensEnum   screen = SCREEN_ID_HOME;
    uint32_t           elapsed_ms = 0U;

    demo_ui_log_lcd_id();

    err = R_DISPLAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[UI] R_DISPLAY_SVC_Init failed: 0x%X (LVGL needs the panel first)\r\n", (unsigned int) err);
        demo_ui_halt();
    }

    APP_PRINT("[UI] Display init OK. Auto-detected controller: %s\r\n", demo_ui_ctrl_name());

    lvgl_port_init();
    lvgl_port_handler(R_DEMO_UI_TICK_MS);

    APP_PRINT("[UI] LVGL 8.3 + EEZ UI ready on %ux%u (design 320x240): %d screens, touch owned by LVGL.\r\n",
              (unsigned int) R_ILI9341_SCREEN_WIDTH,
              (unsigned int) R_ILI9341_SCREEN_HEIGHT,
              (int) _SCREEN_ID_LAST);
    APP_PRINT("[UI] First screen at boot: %d/%d %s (HOME)\r\n",
              (int) screen,
              (int) _SCREEN_ID_LAST,
              g_demo_ui_screen_names[(int) screen - 1]);
    APP_PRINT("[UI] Auto-cycling screens every 4 s starting from HOME...\r\n");

    for (;;)
    {
        lvgl_port_handler(R_DEMO_UI_TICK_MS);
        lvgl_port_delay_ms(R_DEMO_UI_TICK_MS);

        elapsed_ms += R_DEMO_UI_TICK_MS;
        if (elapsed_ms >= R_DEMO_UI_SCREEN_MS)
        {
            int next;

            elapsed_ms = 0U;
            next = (int) screen + 1;
            if (next > (int) _SCREEN_ID_LAST)
            {
                next = (int) _SCREEN_ID_FIRST;
            }

            screen = (enum ScreensEnum) next;
            loadScreen(screen);
            APP_PRINT("[UI] Screen %d/%d: %s\r\n",
                      next,
                      (int) _SCREEN_ID_LAST,
                      g_demo_ui_screen_names[next - 1]);
        }
    }
}
