/*******************************************************************************************************************//**
 * @file r_demo_rs485.c
 * @brief Standalone demo for driver 06: half-duplex RS485 on SCI3 (R_RS485 + R_RS485_SVC).
 *
 * @details
 *  - 115200 8N1, DE/RE on P311 driven automatically by the driver (asserted for TX, released in TX-complete).
 *  - Sends a heartbeat "PING RA6M5 RS485\r\n" every 3 s.
 *  - Prints every received frame (length, CRC-valid flag, first bytes in hex).
 *  - If the received frame starts with "PING" (e.g. "PING" or "PING\r\n" sent from a PC terminal),
 *    replies with "PONG RA6M5 RS485\r\n".
 *  - R_RS485_SVC_Process() runs every 5 ms as the sole owner of the inter-byte silence / TX watchdog timing.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "r_demo.h"
#include "r_rs485_service.h"
#include "common_utils.h"

#define R_DEMO_RS485_BAUD         (115200U)
#define R_DEMO_RS485_TICK_MS      (5U)
#define R_DEMO_RS485_HEARTBEAT_MS (3000U)
#define R_DEMO_RS485_HEX_LIMIT    (32U)

static void demo_rs485_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

static void demo_rs485_log_frame(r_rs485_svc_frame_t const * const p_frame)
{
    uint16_t limit;
    uint16_t i;

    limit = (p_frame->length > R_DEMO_RS485_HEX_LIMIT) ? R_DEMO_RS485_HEX_LIMIT : p_frame->length;

    APP_PRINT("[RS485] RX len=%u crc_valid=%u truncated=%u data=",
              (unsigned int) p_frame->length,
              (unsigned int) p_frame->crc_valid,
              (unsigned int) p_frame->truncated);

    for (i = 0U; i < limit; ++i)
    {
        APP_PRINT("%02X ", (unsigned int) p_frame->data[i]);
    }
    if (p_frame->length > limit)
    {
        APP_PRINT("...");
    }
    APP_PRINT("\r\n");
}

static void demo_rs485_send_text(char const * const p_text)
{
    size_t    const len = strlen(p_text);
    fsp_err_t       err;

    if (R_RS485_SVC_IsTxBusy())
    {
        APP_PRINT("[RS485] TX busy, skipped: %s\r\n", p_text);
        return;
    }

    err = R_RS485_SVC_SendFrame((uint8_t const *) p_text, (uint16_t) len);
    if (FSP_SUCCESS == err)
    {
        APP_PRINT("[RS485] TX %u bytes: %s\r\n", (unsigned int) len, p_text);
    }
    else
    {
        APP_PRINT("[RS485] TX failed: 0x%X\r\n", (unsigned int) err);
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: initializes RS485 and runs the diagnostic traffic loop.
 **********************************************************************************************************************/

void R_DEMO_Rs485_Run(void)
{
    fsp_err_t               err;
    static r_rs485_svc_frame_t frame;
    bool                    frame_ready = false;
    uint32_t                elapsed_ms = 0U;
    uint32_t                process_errors = 0U;

    APP_PRINT("[RS485] Init SCI3: RXD3=P309, TXD3=P310, DE/RE=P311, 115200 8N1.\r\n");
    err = R_RS485_SVC_Init(R_DEMO_RS485_BAUD);
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[RS485] R_RS485_SVC_Init failed: 0x%X\r\n", (unsigned int) err);
        demo_rs485_halt();
    }

    APP_PRINT("[RS485] Wire A-A, B-B, GND-GND to a USB-RS485 adapter (115200 8N1).\r\n");
    APP_PRINT("[RS485] Heartbeat 'PING RA6M5 RS485' every 3 s; send 'PING' from PC to get 'PONG RA6M5 RS485'.\r\n");

    for (;;)
    {
        frame_ready = false;
        err = R_RS485_SVC_Process(R_DEMO_RS485_TICK_MS, &frame_ready, &frame);
        if (FSP_SUCCESS != err)
        {
            if (0U == process_errors)
            {
                APP_PRINT("[RS485] Process failed: 0x%X\r\n", (unsigned int) err);
            }
            process_errors++;
        }
        else
        {
            process_errors = 0U;
            if (frame_ready)
            {
                demo_rs485_log_frame(&frame);
                if ((frame.length >= 4U) && (0 == memcmp(frame.data, "PING", 4U)))
                {
                    demo_rs485_send_text("PONG RA6M5 RS485\r\n");
                }
            }
        }

        elapsed_ms += R_DEMO_RS485_TICK_MS;
        if (elapsed_ms >= R_DEMO_RS485_HEARTBEAT_MS)
        {
            elapsed_ms = 0U;
            demo_rs485_send_text("PING RA6M5 RS485\r\n");
        }

        R_BSP_SoftwareDelay(R_DEMO_RS485_TICK_MS, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
