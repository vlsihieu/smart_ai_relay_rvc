/*******************************************************************************************************************//**
 * @file r_demo.h
 * @brief Entry points of the standalone per-driver demos (selected by APP_DEMO_SELECT in r_app_config.h).
 **********************************************************************************************************************/

#ifndef R_DEMO_H_
#define R_DEMO_H_

#ifdef __cplusplus
extern "C" {
#endif

void R_DEMO_Button_Run(void);
void R_DEMO_Relay_Run(void);
void R_DEMO_IoPin_Run(void);
void R_DEMO_Display_Run(void);
void R_DEMO_Rtc_Run(void);
void R_DEMO_Rs485_Run(void);
void R_DEMO_Camera_Run(void);
void R_DEMO_Wifi_Run(void);
void R_DEMO_Usb_Run(void);
void R_DEMO_Ui_Run(void);
void R_DEMO_LcdTest_Run(void);
void R_DEMO_App_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* R_DEMO_H_ */
