/*******************************************************************************************************************//**
 * @file r_demo_wifi.c
 * @brief Standalone demo for driver 08: CJM410 WiFi module (R_CJM410 + R_CJM410_SVC).
 *
 * @details
 *  - Initializes SCI6 (115200 8N1) and the portable CJM410 AT engine (boot wait can take ~5 s).
 *  - Probes AT+VER= (retries every 2 s if the module is not answering yet).
 *  - Provisions a WPA2 SoftAP + TCP server on port 5000 and enters transparent mode (ATO=).
 *  - Sends a transparent heartbeat every 3 s, prints every received line, and answers the exact line "PING" with "PONG".
 *  - Prints driver diagnostics periodically and on failure.
 *  - All AT commands are blocking at the service layer (only this demo runs, so that is acceptable).
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "r_app_config.h"
#include "r_demo.h"
#include "r_cjm410_service.h"
#include "common_utils.h"

#define R_DEMO_WIFI_TICK_MS         (5U)
#define R_DEMO_WIFI_HEARTBEAT_MS    (3000U)
#define R_DEMO_WIFI_DIAG_EVERY      (10U)   /* every 10 heartbeats = 30 s */

static void demo_wifi_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

static void demo_wifi_log_diag(void)
{
    r_cjm410_svc_diag_t diag;

    (void) R_CJM410_SVC_GetDiag(&diag);
    APP_PRINT("[WIFI] diag: rx_bytes=%u rx_ovf=%u uart_err=%u last_status=%d at_err=%d open_err=0x%X\r\n",
              (unsigned int) diag.rx_byte_count,
              (unsigned int) diag.rx_overflow_count,
              (unsigned int) diag.uart_error_count,
              (int) diag.last_driver_status,
              (int) diag.last_at_error,
              (unsigned int) diag.uart_open_err);
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: brings up the CJM410 Wi-Fi module and reports network state.
 **********************************************************************************************************************/

void R_DEMO_Wifi_Run(void)
{
    cjm410_status_t        status;
    static r_cjm410_svc_line_t line;
    static char            version[96];
    bool                   line_ready = false;
    uint32_t               elapsed_ms = 0U;
    uint32_t               heartbeat = 0U;
    uint32_t               last_diag_heartbeat = 0U;

    APP_PRINT("[WIFI] Init CJM410 on SCI6 (TXD6=P506, RXD6=P505, 115200 8N1): boot wait + AT init...\r\n");
    status = R_CJM410_SVC_Init(NULL);
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[WIFI] R_CJM410_SVC_Init failed: status=%d\r\n", (int) status);
        demo_wifi_log_diag();
        APP_PRINT("[WIFI] Check module power, JP6 TX/RX to P506/P505, 115200 8N1. Halting.\r\n");
        demo_wifi_halt();
    }

    for (;;)
    {
        APP_PRINT("[WIFI] Probing module with AT+VER= ...\r\n");
        version[0] = '\0';
        status = R_CJM410_SVC_Probe(version, sizeof(version));
        if (CJM410_STATUS_OK == status)
        {
            break;
        }

        APP_PRINT("[WIFI] Probe failed: status=%d; retry in 2 s...\r\n", (int) status);
        demo_wifi_log_diag();
        R_BSP_SoftwareDelay(2000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
    APP_PRINT("[WIFI] AT probe OK. Version reply: %s\r\n", version);

    APP_PRINT("[WIFI] Provisioning SoftAP SSID='%s' PASS='%s' TCP port %u, then entering ATO=...\r\n",
              R_DEMO_WIFI_AP_SSID,
              R_DEMO_WIFI_AP_PASSWORD,
              (unsigned int) R_DEMO_WIFI_TCP_PORT);
    status = R_CJM410_SVC_StartSoftApTcpServer(R_DEMO_WIFI_AP_SSID,
                                               R_DEMO_WIFI_AP_PASSWORD,
                                               (uint16_t) R_DEMO_WIFI_TCP_PORT,
                                               true);
    if (CJM410_STATUS_OK != status)
    {
        APP_PRINT("[WIFI] SoftAP/TCP provisioning failed: status=%d\r\n", (int) status);
        demo_wifi_log_diag();
        APP_PRINT("[WIFI] Check module AT firmware v2.6 / antenna / reset, then retry. Halting.\r\n");
        demo_wifi_halt();
    }

    APP_PRINT("[WIFI] Transparent TCP server ready. Join WiFi '%s' (pass '%s'), connect TCP 192.168.4.1:%u.\r\n",
              R_DEMO_WIFI_AP_SSID,
              R_DEMO_WIFI_AP_PASSWORD,
              (unsigned int) R_DEMO_WIFI_TCP_PORT);
    APP_PRINT("[WIFI] Board sends a heartbeat every 3 s; send the line 'PING' from the TCP client to get 'PONG'.\r\n");

    for (;;)
    {
        line_ready = false;
        status = R_CJM410_SVC_PollLine(&line_ready, &line);
        if ((CJM410_STATUS_OK == status) && line_ready)
        {
            APP_PRINT("[WIFI] RX line (%u bytes%s): %s\r\n",
                      (unsigned int) line.length,
                      line.truncated ? ", truncated" : "",
                      line.text);

            if (0 == strcmp(line.text, "PING"))
            {
                status = R_CJM410_SVC_SendTransparentLine("PONG", 500U);
                if (CJM410_STATUS_OK == status)
                {
                    APP_PRINT("[WIFI] TX: PONG\r\n");
                }
                else
                {
                    APP_PRINT("[WIFI] TX PONG failed: status=%d\r\n", (int) status);
                }
            }
        }

        elapsed_ms += R_DEMO_WIFI_TICK_MS;
        if (elapsed_ms >= R_DEMO_WIFI_HEARTBEAT_MS)
        {
            elapsed_ms = 0U;
            heartbeat++;
            status = R_CJM410_SVC_SendTransparentLine("RA6M5 CJM410 DEMO HELLO", 500U);
            if (CJM410_STATUS_OK == status)
            {
                APP_PRINT("[WIFI] TX heartbeat #%u\r\n", (unsigned int) heartbeat);
            }
            else
            {
                APP_PRINT("[WIFI] TX heartbeat #%u failed: status=%d\r\n", (unsigned int) heartbeat, (int) status);
            }

            if (heartbeat >= (last_diag_heartbeat + R_DEMO_WIFI_DIAG_EVERY))
            {
                last_diag_heartbeat = heartbeat;
                demo_wifi_log_diag();
            }
        }

        R_BSP_SoftwareDelay(R_DEMO_WIFI_TICK_MS, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
