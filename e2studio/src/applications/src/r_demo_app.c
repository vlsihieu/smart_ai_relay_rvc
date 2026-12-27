/*******************************************************************************************************************//**
 * @file r_demo_app.c
 * @brief Entry point of the full Smart AI Relay application firmware (APP_DEMO_SELECT == APP_DEMO_APP).
 *
 * @details
 *  - R_APP_Runtime_Init() brings up display + LVGL (EEZ screens) first, then system/relay/button/RTC services and
 *    binds the UI adapter.
 *  - The main loop runs at a nominal 5 ms period: R_APP_Runtime_Loop5ms() polls the services, feeds LVGL and
 *    refreshes the UI adapter every 200 ms. LVGL owns the touch controller.
 **********************************************************************************************************************/

#include <stdint.h>
#include "r_demo.h"
#include "r_app_runtime.h"
#include "r_app_config.h"
#include "r_ili9341.h"
#include "lvgl_port.h"
#include "common_utils.h"

static char const * demo_app_panel_name(uint8_t controller)
{
    switch (controller)
    {
        case R_LCD_CTRL_ILI9488:
            return "ILI9488 480x320 RGB666";
        case R_LCD_CTRL_ST7796:
            return "ST7796 480x320 RGB565";
        case R_LCD_CTRL_ST7789:
            return "ST7789 240x320 RGB565";
        case R_LCD_CTRL_ILI9486:
            return "ILI9486 480x320 RGB565";
        case R_LCD_CTRL_HX8357D:
            return "HX8357D 480x320 RGB565";
        default:
            return "ILI9341 320x240 RGB565";
    }
}

static void demo_app_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: runs the full Smart AI Relay application (runtime init + 5 ms loop).
 **********************************************************************************************************************/

void R_DEMO_App_Run(void)
{
    if (!R_APP_Runtime_Init())
    {
        APP_PRINT("[APP] Runtime init failed (display/LVGL) - halting\r\n");
        demo_app_halt();
    }

    APP_PRINT("[APP] Smart AI Relay application running: 5 ms cooperative loop\r\n");
    APP_PRINT("[APP] TFT panel: %s (%ux%u, R_LCD_PANEL_SELECT=%u, detected ctrl=%u)\r\n",
              demo_app_panel_name(R_ILI9341_GetController()),
              (unsigned int) R_ILI9341_GetWidth(),
              (unsigned int) R_ILI9341_GetHeight(),
              (unsigned int) R_LCD_PANEL_SELECT,
              (unsigned int) R_ILI9341_GetController());

    for (;;)
    {
        R_APP_Runtime_Loop5ms();
        lvgl_port_delay_ms(R_APP_RUNTIME_STEP_MS);
    }
}
