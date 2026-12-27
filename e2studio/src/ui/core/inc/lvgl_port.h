/*******************************************************************************************************************//**
 * @file lvgl_port.h
 * @brief LVGL 8.3 port layer for the Smart AI Relay UI: display flush scaling, touch indev, 1 ms SysTick tick.
 *
 * @details Hand-written adaptation layer between LVGL/EEZ (src/ui/core/src/screens.c, generated - never edit)
 *          and R_DISPLAY_SVC. The adapter (r_app_runtime / r_ui_adapter) owns all widget logic; this port only
 *          moves pixels and points. Touch reads honor APP_INPUT_TOUCH_ENABLED (r_app_config.h).
 **********************************************************************************************************************/

#ifndef LVGL_PORT_H_
#define LVGL_PORT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @brief Initializes the display service's LVGL port (both EEZ enum/objects and dynamic screens)
 *        and loads SCREEN_ID_HOME by default. The port also starts the 1 ms SysTick tick source.
 * @note  Must be called after R_DISPLAY_SVC_Init() (panel ready, rotation set to horizontal 320x240).
 **********************************************************************************************************************/
void lvgl_port_init(void);

/*******************************************************************************************************************//**
 * @brief Advances LVGL work. With the 1 ms SysTick tick running (normal case) elapsed_ms is ignored; otherwise it
 *        falls back to lv_tick_inc(elapsed_ms). Call once per main-loop iteration.
 **********************************************************************************************************************/
void lvgl_port_handler(uint32_t elapsed_ms);

/*******************************************************************************************************************//**
 * @brief Returns the LVGL millisecond tick (SysTick-driven in normal operation).
 **********************************************************************************************************************/
uint32_t lvgl_port_get_tick_ms(void);

/*******************************************************************************************************************//**
 * @brief Waits until ms milliseconds elapsed using the SysTick tick and WFI (no busy spin). Falls back to
 *        R_BSP_SoftwareDelay when SysTick is unavailable.
 **********************************************************************************************************************/
void lvgl_port_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* LVGL_PORT_H_ */
