/*******************************************************************************************************************//**
 * @file r_app_btn.c
 * @brief Standalone diagnostic test runner for the Smart Relay seven-button R_BTN_SVC service.
 * NOTE: demo-only diagnostic entry point (R_BTN_Test_Run); the APP runtime uses R_BTN_SVC directly.
 *
 * @details
 * Initializes R_BTN_SVC, polls every R_BTN_SVC_PROCESS_PERIOD_MS (10 ms), logs all detected button events
 * (ON, OFF, CLICKED, LONG_PRESSED, REPEAT) via APP_PRINT, and prints the debounced ON/OFF snapshot of all seven
 * buttons whenever any press or release edge occurs.
 *
 * @req RBTN-CR-029, RBTN-CR-030
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_data.h"
#include "common_utils.h"
#include "r_btn_service.h"
#include "r_app_btn.h"

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void      r_btn_test_log_event_mask(uint32_t event_mask, char const * const p_event_name);
static fsp_err_t r_btn_test_log_states(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

/** [RBTN-CR-029] Human-readable button labels for diagnostic logging indexed by r_btn_id_t. */
static char const * const gp_r_btn_test_name[R_BTN_ID_MAX] =
{
    [R_BTN_ID_UP]    = "S1 - UP",
    [R_BTN_ID_DOWN]  = "S2 - DOWN",
    [R_BTN_ID_LEFT]  = "S3 - LEFT",
    [R_BTN_ID_RIGHT] = "S4 - RIGHT",
    [R_BTN_ID_OK]    = "S5 - OK",
    [R_BTN_ID_BACK]  = "S6 - BACK",
    [R_BTN_ID_FRONT] = "S7 - FRONT"
};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_BTN
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Runs the standalone seven-button diagnostic polling and logging loop.
 *
 * @req RBTN-CR-029
 *
 * @pre  BSP, IOPORT, and debug logging (APP_PRINT) are initialized.
 **********************************************************************************************************************/
void R_BTN_Test_Run(void)
{
    fsp_err_t          err;
    r_btn_svc_output_t button_output;

    /* [RBTN-CR-029] Initialize button service layer. */
    err = R_BTN_SVC_Init();

    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[BUTTON] Init failed: 0x%08X\r\n", (unsigned int) err);
        return;
    }

    APP_PRINT("\r\n[BUTTON] Seven-button test ready\r\n");

    while (true)
    {
        /* [RBTN-CR-029] Poll and consume button events for one 10 ms cycle. */
        err = R_BTN_SVC_Process(R_BTN_SVC_PROCESS_PERIOD_MS, &button_output);

        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[BUTTON] Process failed: 0x%08X\r\n", (unsigned int) err);
            return;
        }

        r_btn_test_log_event_mask(button_output.pressed,      "ON");
        r_btn_test_log_event_mask(button_output.released,     "OFF");
        r_btn_test_log_event_mask(button_output.clicked,      "CLICKED");
        r_btn_test_log_event_mask(button_output.long_pressed, "LONG_PRESSED");
        r_btn_test_log_event_mask(button_output.repeated,     "REPEAT");

        /* [RBTN-CR-029] Print debounced state of all seven buttons after any press or release transition. */
        if (0U != (button_output.pressed | button_output.released))
        {
            err = r_btn_test_log_states();

            if (FSP_SUCCESS != err)
            {
                APP_PRINT("[BUTTON] State read failed: 0x%08X\r\n", (unsigned int) err);
                return;
            }
        }

        R_BSP_SoftwareDelay(R_BTN_SVC_PROCESS_PERIOD_MS, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Logs every button whose bit is set in event_mask using APP_PRINT.
 *
 * @req RBTN-CR-029, RBTN-CR-030
 *
 * @param[in] event_mask   Bitmask of buttons (R_BTN_SVC_BUTTON_MASK) that triggered the event.
 * @param[in] p_event_name Null-terminated human-readable event label.
 **********************************************************************************************************************/
static void r_btn_test_log_event_mask(uint32_t event_mask, char const * const p_event_name)
{
    uint32_t index;

    /* [RBTN-CR-030] Defensive NULL check on event label string. */
    if (NULL == p_event_name)
    {
        return;
    }

    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        if (0U != (event_mask & R_BTN_SVC_BUTTON_MASK(index)))
        {
            APP_PRINT("[BUTTON] %-10s : %s\r\n", gp_r_btn_test_name[index], p_event_name);
        }
    }
}

/*******************************************************************************************************************//**
 * @brief Reads and prints the current debounced ON/OFF state of all seven buttons via R_BTN_SVC_IsPressed().
 *
 * @req RBTN-CR-029
 *
 * @retval FSP_SUCCESS All seven button states were read and logged successfully.
 * @return Any FSP error code propagated from R_BTN_SVC_IsPressed().
 **********************************************************************************************************************/
static fsp_err_t r_btn_test_log_states(void)
{
    fsp_err_t err;
    uint32_t  index;
    bool      pressed[R_BTN_ID_MAX];

    for (index = 0U; index < (uint32_t) R_BTN_ID_MAX; index++)
    {
        err = R_BTN_SVC_IsPressed((r_btn_id_t) index, &pressed[index]);

        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    APP_PRINT("[STATE] S1=%s S2=%s S3=%s S4=%s S5=%s S6=%s S7=%s\r\n",
              pressed[R_BTN_ID_UP]    ? "ON" : "OFF",
              pressed[R_BTN_ID_DOWN]  ? "ON" : "OFF",
              pressed[R_BTN_ID_LEFT]  ? "ON" : "OFF",
              pressed[R_BTN_ID_RIGHT] ? "ON" : "OFF",
              pressed[R_BTN_ID_OK]    ? "ON" : "OFF",
              pressed[R_BTN_ID_BACK]  ? "ON" : "OFF",
              pressed[R_BTN_ID_FRONT] ? "ON" : "OFF");

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_BTN)
 **********************************************************************************************************************/