#ifndef LVGL_PORT_H_
#define LVGL_PORT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @brief Initialises LVGL 8.3 on top of the existing ILI9341 + XPT2046 drivers and loads the EEZ UI
 *        (ui_init() loads SCREEN_ID_MAIN_MENU — the home/menu screen — by default).
 * @note  Must be called after R_DISPLAY_SVC_Init() (SPI opened, rotation set to horizontal 320x240).
 **********************************************************************************************************************/
void lvgl_port_init(void);

/*******************************************************************************************************************//**
 * @brief Advances the LVGL tick by elapsed_ms and runs lv_task_handler().
 *        Call once per main-loop iteration (the integrator uses a nominal 5 ms period).
 **********************************************************************************************************************/
void lvgl_port_handler(uint32_t elapsed_ms);

#ifdef __cplusplus
}
#endif

#endif /* LVGL_PORT_H_ */
