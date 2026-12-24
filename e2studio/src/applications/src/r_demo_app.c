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
#include "lvgl_port.h"
#include "common_utils.h"

static void demo_app_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

void R_DEMO_App_Run(void)
{
    if (!R_APP_Runtime_Init())
    {
        APP_PRINT("[APP] Runtime init failed (display/LVGL) - halting\r\n");
        demo_app_halt();
    }

    APP_PRINT("[APP] Smart AI Relay application running: 5 ms cooperative loop\r\n");

    for (;;)
    {
        R_APP_Runtime_Loop5ms();
        lvgl_port_delay_ms(R_APP_RUNTIME_STEP_MS);
    }
}
