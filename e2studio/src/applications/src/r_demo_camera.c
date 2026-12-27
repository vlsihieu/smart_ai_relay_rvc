/*******************************************************************************************************************//**
 * @file r_demo_camera.c
 * @brief Standalone demo for driver 07: HuskyLens AI camera (R_HUSKY + R_HUSKY_SVC).
 *
 * @details
 *  - Initializes the service (SCI7 9600 8N1, knock + default face-recognition algorithm + best-effort Pro probe).
 *    If the camera is absent the demo prints the status and retries every 5 s (a query can take a few seconds).
 *  - Queries all detected blocks/arrows every 200 ms and prints count/frame/algorithm and each result's geometry.
 *  - On 3 consecutive query failures it closes and re-initializes the service.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "r_demo.h"
#include "r_husky_service.h"
#include "common_utils.h"

static void demo_camera_log_snapshot(r_husky_svc_snapshot_t const * const p_snapshot)
{
    size_t                   i;
    r_husky_result_t const * p_item;

    APP_PRINT("[CAM] count=%u frame=%d learned=%d algo=%u status=%u\r\n",
              (unsigned int) p_snapshot->result_count,
              (int) p_snapshot->info.frame_number,
              (int) p_snapshot->info.learned_id_count,
              (unsigned int) p_snapshot->active_algorithm,
              (unsigned int) p_snapshot->last_status);

    for (i = 0U; i < p_snapshot->result_count; ++i)
    {
        p_item = R_HUSKY_SVC_GetResult(i);
        if (NULL == p_item)
        {
            continue;
        }

        if (R_HUSKY_RESULT_BLOCK == p_item->type)
        {
            APP_PRINT("[CAM]  #%u BLOCK x=%d y=%d w=%d h=%d id=%d\r\n",
                      (unsigned int) i,
                      (int) p_item->data.block.x_center,
                      (int) p_item->data.block.y_center,
                      (int) p_item->data.block.width,
                      (int) p_item->data.block.height,
                      (int) p_item->data.block.id);
        }
        else
        {
            APP_PRINT("[CAM]  #%u ARROW x0=%d y0=%d x1=%d y1=%d id=%d\r\n",
                      (unsigned int) i,
                      (int) p_item->data.arrow.x_origin,
                      (int) p_item->data.arrow.y_origin,
                      (int) p_item->data.arrow.x_target,
                      (int) p_item->data.arrow.y_target,
                      (int) p_item->data.arrow.id);
        }
    }
}

static void demo_camera_init_or_retry(void)
{
    r_husky_status_t status;

    for (;;)
    {
        APP_PRINT("[CAM] Probing HuskyLens on SCI7 (TXD7=P613, RXD7=P614, 9600 8N1); may take a few seconds...\r\n");
        status = R_HUSKY_SVC_Init();
        if (R_HUSKY_STATUS_OK == status)
        {
            APP_PRINT("[CAM] HuskyLens ready.\r\n");
            return;
        }

        APP_PRINT("[CAM] Init failed: status=%d fsp=0x%X. Retry in 5 s.\r\n",
                  (int) status, (unsigned int) R_HUSKY_SVC_GetLastFspError());
        APP_PRINT("[CAM] Check camera TX->P614(RXD7), RX->P613(TXD7), GND, 5 V supply and protocol mode.\r\n");
        R_BSP_SoftwareDelay(5000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: probes the HuskyLens, then loops querying detections.
 **********************************************************************************************************************/

void R_DEMO_Camera_Run(void)
{
    r_husky_status_t        status;
    r_husky_svc_snapshot_t  snapshot;
    bool                    is_pro = false;
    bool                    had_target = false;
    uint32_t                tick = 0U;
    uint32_t                consecutive_failures = 0U;

    demo_camera_init_or_retry();

    status = R_HUSKY_SVC_IsPro(&is_pro);
    APP_PRINT("[CAM] Pro probe: status=%d is_pro=%u. Startup algorithm: face recognition (0).\r\n",
              (int) status, (unsigned int) is_pro);
    APP_PRINT("[CAM] Point the camera at a face/object; detections print on RTT every 200 ms.\r\n");

    for (;;)
    {
        status = R_HUSKY_SVC_Update(R_HUSKY_SVC_QUERY_ALL, &snapshot);
        if (R_HUSKY_STATUS_OK == status)
        {
            bool const has_target = (0U != snapshot.result_count);

            consecutive_failures = 0U;
            if (has_target || had_target)
            {
                demo_camera_log_snapshot(&snapshot);
            }
            else if (0U == (tick % 20U))
            {
                APP_PRINT("[CAM] no target yet (frame=%d, learned=%d)\r\n",
                          (int) snapshot.info.frame_number,
                          (int) snapshot.info.learned_id_count);
            }
            had_target = has_target;
        }
        else
        {
            consecutive_failures++;
            APP_PRINT("[CAM] Update failed: status=%d fsp=0x%X (fail %u)\r\n",
                      (int) status,
                      (unsigned int) R_HUSKY_SVC_GetLastFspError(),
                      (unsigned int) consecutive_failures);

            if (consecutive_failures >= 3U)
            {
                APP_PRINT("[CAM] 3 consecutive failures -> close and re-initialize.\r\n");
                (void) R_HUSKY_SVC_Close();
                R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
                demo_camera_init_or_retry();
                consecutive_failures = 0U;
                had_target = false;
            }
        }

        tick++;
        R_BSP_SoftwareDelay(200U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
