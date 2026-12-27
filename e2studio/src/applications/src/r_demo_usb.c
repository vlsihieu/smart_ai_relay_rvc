/*******************************************************************************************************************//**
 * @file r_demo_usb.c
 * @brief Standalone demo for driver 09: USB CDC-ACM device (R_USB_CDC_* driver directly).
 *
 * @details
 * The USB *service* is not used here because its bridge/break integration is still open (OPEN-002/003/004,
 * see docs/modules/09-usb-cdc.md). This demo drives the R_USB_CDC driver directly and is the sole owner
 * of R_USB_CDC_Poll(now_ms), called every 1 ms.
 *
 *  - Default port is USBHS (R_USB_PORT_HS_ENABLE=1): enumerates as VID 0x045B / PID 0x5311.
 *  - When the host opens the COM port (DTR asserted) the demo sends a banner.
 *  - Lines are assembled on CR/LF. "PING" is answered with "PONG"; any other line is echoed as "ECHO: <line>".
 *  - Prints host line-coding changes (baud/data/parity/stop) and transfer statistics.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "r_demo.h"
#include "r_usb.h"
#include "common_utils.h"

#if (defined(R_USB_PORT_HS_ENABLE) && (1U == R_USB_PORT_HS_ENABLE))
#define R_DEMO_USB_PORT       (R_USB_CDC_PORT_HS)
#define R_DEMO_USB_PORT_NAME  "USBHS COM1 (PID 0x5311, 115200 8N1)"
#elif (defined(R_USB_PORT_FS_ENABLE) && (1U == R_USB_PORT_FS_ENABLE))
#define R_DEMO_USB_PORT       (R_USB_CDC_PORT_FS)
#define R_DEMO_USB_PORT_NAME  "USBFS COM0 (PID 0x5310, 115200 8N1)"
#else
#error "R_DEMO_USB: both USB CDC ports are compiled out"
#endif

static void demo_usb_halt(void)
{
    for (;;)
    {
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

static void demo_usb_send(char const * const p_text)
{
    size_t   const len = strlen(p_text);
    uint32_t       queued;

    if (0U == len)
    {
        return;
    }

    queued = R_USB_CDC_WriteAsync(R_DEMO_USB_PORT, (uint8_t const *) p_text, (uint32_t) len);
    if (queued < (uint32_t) len)
    {
        APP_PRINT("[USB] TX ring full: queued %u/%u bytes\r\n",
                  (unsigned int) queued, (unsigned int) len);
    }
}

static void demo_usb_handle_line(char const * const p_line, bool truncated)
{
    APP_PRINT("[USB] LINE received%s: %s\r\n", truncated ? " (truncated)" : "", p_line);

    if (0 == strcmp(p_line, "PING"))
    {
        demo_usb_send("PONG\r\n");
        APP_PRINT("[USB] TX: PONG\r\n");
    }
    else
    {
        demo_usb_send("ECHO: ");
        demo_usb_send(p_line);
        demo_usb_send("\r\n");
        APP_PRINT("[USB] TX: ECHO\r\n");
    }
}

/*******************************************************************************************************************//**
 * @brief Demo entry point: initializes USB CDC and echoes diagnostic text.
 **********************************************************************************************************************/

void R_DEMO_Usb_Run(void)
{
    fsp_err_t                err;
    bool                     was_ready = false;
    bool                     have_coding = false;
    bool                     line_overflow = false;
    uint32_t                 now_ms = 0U;
    uint32_t                 line_len = 0U;
    uint32_t                 last_coding_ms = 0U;
    uint32_t                 last_stats_ms = 0U;
    char                     line[128];
    uint8_t                  rx[64];
    r_usb_cdc_line_coding_t  coding;
    r_usb_cdc_line_coding_t  last_coding;
    r_usb_cdc_stats_t        stats;

    memset(line, 0, sizeof(line));
    memset(rx, 0, sizeof(rx));
    memset(&coding, 0, sizeof(coding));
    memset(&last_coding, 0, sizeof(last_coding));
    memset(&stats, 0, sizeof(stats));

    err = R_USB_CDC_Init();
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[USB] R_USB_CDC_Init failed: 0x%X\r\n", (unsigned int) err);
        demo_usb_halt();
    }

    APP_PRINT("[USB] R_USB_CDC_Init OK. Port: %s\r\n", R_DEMO_USB_PORT_NAME);
    APP_PRINT("[USB] Plug the USB HS connector into the PC, open the COM port, then send 'PING' or text + Enter.\r\n");
    APP_PRINT("[USB] Wait for the banner after opening the COM port (DTR must be asserted).\r\n");

    for (;;)
    {
        bool ready;

        R_USB_CDC_Poll(now_ms);
        ready = R_USB_CDC_IsReady(R_DEMO_USB_PORT);

        if (ready && !was_ready)
        {
            line_len = 0U;
            line_overflow = false;
            have_coding = false;
            APP_PRINT("[USB] t=%u ms: port READY (DTR=%u)\r\n",
                      (unsigned int) now_ms,
                      (unsigned int) R_USB_CDC_IsDtrActive(R_DEMO_USB_PORT));
            demo_usb_send("\r\nRA6M5 USB CDC DEMO ready\r\nType a line + Enter (try PING).\r\n");
        }
        else if (!ready && was_ready)
        {
            line_len = 0U;
            line_overflow = false;
            have_coding = false;
            APP_PRINT("[USB] t=%u ms: port disconnected (or DTR dropped)\r\n", (unsigned int) now_ms);
        }
        else
        {
            /* No ready-state change. */
        }
        was_ready = ready;

        if (ready)
        {
            uint32_t const count = R_USB_CDC_Read(R_DEMO_USB_PORT, rx, (uint32_t) sizeof(rx));
            uint32_t       i;

            for (i = 0U; i < count; ++i)
            {
                uint8_t const ch = rx[i];

                if (((uint8_t) '\r' == ch) || ((uint8_t) '\n' == ch))
                {
                    if (line_len > 0U)
                    {
                        line[line_len] = '\0';
                        demo_usb_handle_line(line, line_overflow);
                    }
                    line_len = 0U;
                    line_overflow = false;
                }
                else if (line_len < ((uint32_t) sizeof(line) - 1U))
                {
                    line[line_len] = (char) ch;
                    line_len++;
                }
                else
                {
                    line_overflow = true;
                }
            }

            if ((now_ms - last_coding_ms) >= 500U)
            {
                last_coding_ms = now_ms;
                if (FSP_SUCCESS == R_USB_CDC_GetLineCoding(R_DEMO_USB_PORT, &coding))
                {
                    if ((!have_coding) ||
                        (coding.baud_rate != last_coding.baud_rate) ||
                        (coding.data_bits != last_coding.data_bits) ||
                        (coding.parity != last_coding.parity) ||
                        (coding.stop_bits != last_coding.stop_bits))
                    {
                        APP_PRINT("[USB] Line coding: baud=%u data=%u parity=%u stop=%u\r\n",
                                  (unsigned int) coding.baud_rate,
                                  (unsigned int) coding.data_bits,
                                  (unsigned int) coding.parity,
                                  (unsigned int) coding.stop_bits);
                        last_coding = coding;
                        have_coding = true;
                    }
                }
            }

            if ((now_ms - last_stats_ms) >= 5000U)
            {
                last_stats_ms = now_ms;
                if (FSP_SUCCESS == R_USB_CDC_GetStats(R_DEMO_USB_PORT, &stats))
                {
                    APP_PRINT("[USB] stats: tx=%u rx=%u rx_ovf=%u rx_err=%u tx_timeout=%u\r\n",
                              (unsigned int) stats.tx_bytes,
                              (unsigned int) stats.rx_bytes,
                              (unsigned int) stats.rx_overflow_count,
                              (unsigned int) stats.rx_error_count,
                              (unsigned int) stats.tx_timeout_count);
                }
            }
        }

        now_ms++;
        R_BSP_SoftwareDelay(1U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}
