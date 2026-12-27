/*******************************************************************************************************************//**
 * @file r_demo_relay.c
 * @brief Standalone demo for driver 02: 8 relay outputs (R_RELAY + R_RELAY_SVC).
 *
 * @details
 * Repeats: Y1..Y8 one-by-one ON/OFF, ALL ON, ALL OFF, and a 300 ms pulse on Y1.
 * R_RELAY_SVC_Process() is called every 10 ms so the 50 ms anti-chatter dwell and pulse timers are honoured.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include "r_demo.h"
#include "r_relay_service.h"
#include "common_utils.h"

#define R_DEMO_RELAY_TICK_MS  (10U)

static char const * const g_relay_names[R_RELAY_CH_MAX] =
{
    "Y1", "Y2", "Y3", "Y4", "Y5", "Y6", "Y7", "Y8"
};

static void demo_relay_wait(uint32_t duration_ms, r_relay_svc_status_t * const p_status)
{
    uint32_t elapsed_ms = 0U;

    while (elapsed_ms < duration_ms)
    {
        (void) R_RELAY_SVC_Process(R_DEMO_RELAY_TICK_MS, p_status);
        R_BSP_SoftwareDelay(R_DEMO_RELAY_TICK_MS, BSP_DELAY_UNITS_MILLISECONDS);
        elapsed_ms += R_DEMO_RELAY_TICK_MS;
    }
}

static void demo_relay_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: exercises the relay channels in a diagnostic loop.
 **********************************************************************************************************************/

void R_DEMO_Relay_Run(void)
{
    fsp_err_t            err;
    r_relay_svc_status_t status = {0};
    uint32_t             ch;
    uint32_t             loop = 0U;

    err = R_RELAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[RELAY] R_RELAY_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
        demo_relay_halt();
    }

    APP_PRINT("[RELAY] 8 outputs, active-HIGH (ULN2803). Loop: Y1..Y8 ON/OFF, ALL ON, ALL OFF, Y1 pulse 300 ms.\r\n");
    APP_PRINT("[RELAY] Listen for relay clicks / check terminal continuity; active_mask should follow Y1..Y8.\r\n");

    for (;;)
    {
        loop++;

        for (ch = 0U; ch < (uint32_t) R_RELAY_CH_MAX; ++ch)
        {
            err = R_RELAY_SVC_SetChannel((r_relay_id_t) ch, true);
            if (FSP_SUCCESS != err)
            {
                APP_PRINT("[RELAY] SetChannel(%s, ON) failed: 0x%X\r\n", g_relay_names[ch], (unsigned int) err);
            }
            demo_relay_wait(400U, &status);
            APP_PRINT("[RELAY] loop %u  %s ON   active=0x%X pulsing=0x%X\r\n",
                      (unsigned int) loop,
                      g_relay_names[ch],
                      (unsigned int) status.active_mask,
                      (unsigned int) status.pulsing_mask);

            err = R_RELAY_SVC_SetChannel((r_relay_id_t) ch, false);
            if (FSP_SUCCESS != err)
            {
                APP_PRINT("[RELAY] SetChannel(%s, OFF) failed: 0x%X\r\n", g_relay_names[ch], (unsigned int) err);
            }
            demo_relay_wait(150U, &status);
            APP_PRINT("[RELAY] loop %u  %s OFF  active=0x%X\r\n",
                      (unsigned int) loop,
                      g_relay_names[ch],
                      (unsigned int) status.active_mask);
        }

        err = R_RELAY_SVC_AllOn();
        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[RELAY] AllOn failed: 0x%X\r\n", (unsigned int) err);
        }
        demo_relay_wait(1000U, &status);
        APP_PRINT("[RELAY] loop %u  ALL ON  active=0x%X\r\n", (unsigned int) loop, (unsigned int) status.active_mask);

        err = R_RELAY_SVC_AllOff();
        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[RELAY] AllOff failed: 0x%X\r\n", (unsigned int) err);
        }
        demo_relay_wait(1000U, &status);
        APP_PRINT("[RELAY] loop %u  ALL OFF active=0x%X\r\n", (unsigned int) loop, (unsigned int) status.active_mask);

        err = R_RELAY_SVC_PulseChannel(R_RELAY_CH_1, 300U);
        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[RELAY] PulseChannel(Y1, 300 ms) failed: 0x%X\r\n", (unsigned int) err);
        }
        demo_relay_wait(150U, &status);
        APP_PRINT("[RELAY] loop %u  Y1 PULSE active=0x%X pulsing=0x%X\r\n",
                  (unsigned int) loop,
                  (unsigned int) status.active_mask,
                  (unsigned int) status.pulsing_mask);
        demo_relay_wait(550U, &status);
        APP_PRINT("[RELAY] loop %u  Y1 after pulse active=0x%X pulsing=0x%X\r\n",
                  (unsigned int) loop,
                  (unsigned int) status.active_mask,
                  (unsigned int) status.pulsing_mask);
    }
}
