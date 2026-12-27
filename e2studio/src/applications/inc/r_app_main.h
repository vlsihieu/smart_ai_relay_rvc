/*******************************************************************************************************************//**
 * @file r_app_main.h
 * @brief Application entry point called by hal_entry().
 **********************************************************************************************************************/

#ifndef R_APP_MAIN_H_
#define R_APP_MAIN_H_

#ifdef __cplusplus
extern "C" {
#endif

/** Runs the single driver demo selected by APP_DEMO_SELECT (never returns). */
void R_APP_Main(void);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_MAIN_H_ */
