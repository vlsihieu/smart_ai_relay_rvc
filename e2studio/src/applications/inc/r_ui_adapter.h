/*******************************************************************************************************************//**
 * @file r_ui_adapter.h
 * @brief Interface between the EEZ/LVGL screens (src/ui/core) and the Smart AI Relay runtime.
 *
 * @details
 *  - Keeps the EEZ-generated screens.c/screens.h untouched: all bindings go through the global `objects` struct.
 *  - Phase 1: binds the status bar of all 15 screens (relay count, clock, Wi-Fi icon, AI LED) and the Home
 *    overview / Main Menu footer from the runtime snapshot.
 *  - Must be called after lvgl_port_init() (which runs ui_init() and creates all screen objects).
 **********************************************************************************************************************/

#ifndef R_UI_ADAPTER_H_
#define R_UI_ADAPTER_H_

#ifdef __cplusplus
extern "C" {
#endif

void R_UI_Adapter_Init(void);
void R_UI_Adapter_Refresh(void);
/** Consume pending physical-button actions (R_BTN_SVC_ACTION_*) and drive navigation / selection. */
void R_UI_Adapter_ProcessInput(void);

#ifdef __cplusplus
}
#endif

#endif /* R_UI_ADAPTER_H_ */
