/*******************************************************************************************************************//**
 * @file r_demo_iopin.c
 * @brief Standalone demo for driver 03: 12 opto-isolated digital inputs (R_IOPIN + R_IOPIN_SVC).
 *
 * @details
 * The IOPIN module is blocked by OPEN-001: the FSP pin configuration does not define X1_Pin..X12_Pin yet and
 * the driver's fallback pins collide with IIC1 (P511/P512), OSPI0 (P102..P105) and LED1 (P006).
 * By default this demo refuses to read the fallback pins and prints commissioning instructions instead.
 * Once X1_Pin..X12_Pin exist in ra_cfg/.../bsp_pin_cfg.h (FSP Pins tab -> Generate), the same demo runs
 * automatically. Set R_DEMO_IOPIN_FORCE_FALLBACK to 1 in r_app_config.h to read the fallback pins anyway.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include "r_app_config.h"
#include "r_demo.h"
#include "r_iopin_service.h"
#include "common_utils.h"

#define R_DEMO_IOPIN_TICK_MS    (10U)
#define R_DEMO_IOPIN_LOG_TICKS  (100U)   /* 100 x 10 ms = 1 s */

static void demo_iopin_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

void R_DEMO_IoPin_Run(void)
{
#if !defined(X1_Pin) || !defined(X12_Pin)
#if (0 == R_DEMO_IOPIN_FORCE_FALLBACK)
    APP_PRINT("[IOPIN] BLOCKED by OPEN-001: X1_Pin..X12_Pin are not defined in the FSP pin configuration.\r\n");
    APP_PRINT("[IOPIN] Fallback pins collide with IIC1 (P511/P512), OSPI0 (P102..P105), LED1 (P006) and EK switches.\r\n");
    APP_PRINT("[IOPIN] Commissioning: assign X1..X12 as GPIO inputs in FSP Pins tab, regenerate, then rebuild this demo.\r\n");
    APP_PRINT("[IOPIN] See docs/modules/03-iopin.md. To read fallback pins anyway set R_DEMO_IOPIN_FORCE_FALLBACK to 1.\r\n");
    demo_iopin_halt();
#else
    APP_PRINT("[IOPIN] WARNING: X1_Pin..X12_Pin absent; reading fallback pins (OPEN-001, bench only, expect conflicts).\r\n");
#endif
#else
    APP_PRINT("[IOPIN] X1_Pin..X12_Pin found in the FSP pin configuration.\r\n");
#endif

    fsp_err_t            err;
    r_iopin_svc_output_t output;
    uint32_t             tick = 0U;
    uint32_t             ch;
    bool                 first = true;

    err = R_IOPIN_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[IOPIN] R_IOPIN_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
        demo_iopin_halt();
    }

    APP_PRINT("[IOPIN] 12-channel demo ready (PC847 front end, active-LOW: pull Xn to COM = active).\r\n");
    APP_PRINT("[IOPIN] Edge transitions print as changed/rising/falling/active masks; pulse counters every 1 s.\r\n");

    for (;;)
    {
        err = R_IOPIN_SVC_Process(R_DEMO_IOPIN_TICK_MS, &output);
        if (FSP_SUCCESS != err)
        {
            APP_PRINT("[IOPIN] Process failed: 0x%X\r\n", (unsigned int) err);
        }
        else
        {
            if (first)
            {
                first = false;
                APP_PRINT("[IOPIN] initial active=0x%X\r\n", (unsigned int) output.active_mask);
            }

            if (0U != output.changed_mask)
            {
                APP_PRINT("[IOPIN] changed=0x%X rising=0x%X falling=0x%X active=0x%X\r\n",
                          (unsigned int) output.changed_mask,
                          (unsigned int) output.rising_mask,
                          (unsigned int) output.falling_mask,
                          (unsigned int) output.active_mask);
            }
        }

        tick++;
        if ((tick % R_DEMO_IOPIN_LOG_TICKS) == 0U)
        {
            APP_PRINT("[IOPIN] pulse_count:");
            for (ch = 0U; ch < (uint32_t) R_IOPIN_ID_MAX; ++ch)
            {
                uint32_t count = 0U;

                if (FSP_SUCCESS == R_IOPIN_SVC_GetPulseCount((r_iopin_id_t) ch, &count, false))
                {
                    APP_PRINT(" X%u=%u", (unsigned int) (ch + 1U), (unsigned int) count);
                }
            }
            APP_PRINT("\r\n");
        }

        R_BSP_SoftwareDelay(R_DEMO_IOPIN_TICK_MS, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
