/*******************************************************************************************************************//**
 * @file r_demo_button.c
 * @brief Standalone demo for driver 01: 7 push buttons (R_BTN + R_BTN_SVC).
 *
 * @details
 * Reuses the existing diagnostic runner R_BTN_Test_Run() (src/applications/src/r_app_btn.c), which polls the
 * seven active-LOW buttons every 10 ms, debounces them (20 ms) and prints every latched event over SEGGER RTT.
 **********************************************************************************************************************/

#include "r_demo.h"
#include "r_app_btn.h"
#include "common_utils.h"

void R_DEMO_Button_Run(void)
{
    APP_PRINT("[BUTTON] 7 buttons, active-LOW polling + 20 ms debounce + long-press/repeat.\r\n");
    APP_PRINT("[BUTTON] S1=UP  S2=DOWN  S3=LEFT  S4=RIGHT  S5=OK  S6=BACK  S7=FRONT/HOME\r\n");
    APP_PRINT("[BUTTON] Press/release each button: RTT logs ON, OFF, CLICKED.\r\n");
    APP_PRINT("[BUTTON] Hold > 1 s for LONG_PRESSED; keep holding S1/S2 for REPEAT every 70 ms.\r\n");

    R_BTN_Test_Run();

    /* R_BTN_Test_Run() only falls through when Init/Process fails; keep the MCU safe. */
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
