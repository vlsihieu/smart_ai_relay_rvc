/*******************************************************************************************************************//**
 * @file r_app_btn.h
 * @brief Standalone diagnostic test harness interface for verifying the seven-button R_BTN_SVC service.
 *
 * @details
 * Separated from the production non-blocking R_BTN_SVC service layer so that debug logging (APP_PRINT) and
 * blocking delays (R_BSP_SoftwareDelay) remain strictly isolated inside test code.
 *
 * @req RBTN-CR-029
 **********************************************************************************************************************/

#ifndef R_APP_BTN_H_
#define R_APP_BTN_H_

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_APP_BTN R_APP_BTN Diagnostic Test Harness
 * @{
 **********************************************************************************************************************/

void R_BTN_Test_Run(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_APP_BTN)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_APP_BTN_H_ */