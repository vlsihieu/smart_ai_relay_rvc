/*******************************************************************************************************************//**
 * @file r_app_main.c
 * @brief Dispatches to exactly one standalone driver demo selected by APP_DEMO_SELECT.
 *
 * @details
 * Log output goes to SEGGER RTT channel 0 (APP_PRINT). Open J-Link RTT Viewer and connect to
 * "R7FA6M5BH" (or the running target) to see the demo messages.
 **********************************************************************************************************************/

#include "r_app_config.h"
#include "r_app_main.h"
#include "r_demo.h"
#include "r_wdt_ext.h"
#include "common_utils.h"

/* Fail the build early for a mistyped APP_DEMO_SELECT value. */
#if (APP_DEMO_SELECT != APP_DEMO_BUTTON)  && \
    (APP_DEMO_SELECT != APP_DEMO_RELAY)   && \
    (APP_DEMO_SELECT != APP_DEMO_IOPIN)   && \
    (APP_DEMO_SELECT != APP_DEMO_DISPLAY) && \
    (APP_DEMO_SELECT != APP_DEMO_RTC)     && \
    (APP_DEMO_SELECT != APP_DEMO_RS485)   && \
    (APP_DEMO_SELECT != APP_DEMO_CAMERA)  && \
    (APP_DEMO_SELECT != APP_DEMO_WIFI)    && \
    (APP_DEMO_SELECT != APP_DEMO_USB)     && \
    (APP_DEMO_SELECT != APP_DEMO_UI)      && \
    (APP_DEMO_SELECT != APP_DEMO_LCDTEST) && \
    (APP_DEMO_SELECT != APP_DEMO_APP)
#error "APP_DEMO_SELECT must be one of the APP_DEMO_* values defined in r_app_config.h"
#endif

void R_APP_Main(void)
{
    /* [D2-WDT-001] Board WDT_EN has a 10K pull-up; hold it OFF during boot/demo bring-up. APP enables it later. */
    R_WDT_EXT_Init();

    APP_PRINT("\r\n\r\n============================================================\r\n");
    APP_PRINT("[DEMO] RA6M5 per-driver demo (APP_DEMO_SELECT=%u)\r\n", (unsigned int) APP_DEMO_SELECT);
    APP_PRINT("============================================================\r\n");

#if (APP_DEMO_SELECT == APP_DEMO_BUTTON)
    APP_PRINT("[DEMO] Driver: BUTTON (R_BTN / R_BTN_SVC)\r\n");
    R_DEMO_Button_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_RELAY)
    APP_PRINT("[DEMO] Driver: RELAY (R_RELAY / R_RELAY_SVC)\r\n");
    R_DEMO_Relay_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_IOPIN)
    APP_PRINT("[DEMO] Driver: IOPIN (R_IOPIN / R_IOPIN_SVC)\r\n");
    R_DEMO_IoPin_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_DISPLAY)
    APP_PRINT("[DEMO] Driver: DISPLAY + TOUCH (LCD auto-detect / GFX / XPT2046)\r\n");
    R_DEMO_Display_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_RTC)
    APP_PRINT("[DEMO] Driver: RTC (DS1307 / R_RTC / R_RTC_SVC)\r\n");
    R_DEMO_Rtc_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_RS485)
    APP_PRINT("[DEMO] Driver: RS485 (R_RS485 / R_RS485_SVC)\r\n");
    R_DEMO_Rs485_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_CAMERA)
    APP_PRINT("[DEMO] Driver: CAMERA (HuskyLens / R_HUSKY / R_HUSKY_SVC)\r\n");
    R_DEMO_Camera_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_WIFI)
    APP_PRINT("[DEMO] Driver: WIFI (CJM410 / R_CJM410 / R_CJM410_SVC)\r\n");
    R_DEMO_Wifi_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_USB)
    APP_PRINT("[DEMO] Driver: USB CDC (R_USB_CDC)\r\n");
    R_DEMO_Usb_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_UI)
    APP_PRINT("[DEMO] Driver: UI (LVGL 8.3 + EEZ Studio, HOME first)\r\n");
    R_DEMO_Ui_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_APP)
    APP_PRINT("[DEMO] Application: Smart AI Relay (LVGL UI + runtime + services)\r\n");
    R_DEMO_App_Run();
#elif (APP_DEMO_SELECT == APP_DEMO_LCDTEST)
    APP_PRINT("[DEMO] Diagnostic: multi-controller TFT probe (FSP SPI)\r\n");
    R_DEMO_LcdTest_Run();
#endif

    /* Demo functions never return; keep the MCU in a safe loop if one ever does. */
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
