/*******************************************************************************************************************//**
 * @file r_usb.h
 * @brief Public interface for the R_USB_CDC Dual USB PCDC (USBFS + USBHS) IP driver on Renesas RA6M5 FSP.
 *
 * @details
 * Dispatches both USB_IP0 (USBFS / COM0) and USB_IP1 (USBHS / COM1) from a single unified R_USB_EventGet() loop
 * inside R_USB_CDC_Poll(now_ms), preventing cross-port event loss on FSP bare-metal. Features 4-byte aligned
 * DMA/DTC endpoint buffers, Bulk OUT hardware-NAK backpressure, ZLP-free exact-MPS packet splitting, idle-gap-safe
 * TX watchdog recovery, and CDC-ACM line-coding / DTR-RTS control callbacks.
 *
 * @note Uses R_USB_CDC_* prefix to avoid symbol collisions with Renesas FSP r_usb_basic (R_USB_Open/Read/Write).
 *
 * @req RUSB-CR-001, RUSB-CR-002, RUSB-CR-003
 **********************************************************************************************************************/

#ifndef R_USB_H_
#define R_USB_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_data.h"
#include "r_usb_basic.h"
#include "r_usb_pcdc_api.h"
#include "r_usb_desc.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_USB_CDC R_USB_CDC Dual USB PCDC (USBFS + USBHS) Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Configuration Macro definitions (Smart Relay v2 Dual Native USB PCDC)
 **********************************************************************************************************************/

/** [RUSB-CR-002] Compile-time port enables (override via compiler -D flags).
 *
 * Only ONE PCDC port may be open at a time on this FSP version: r_usb_basic keeps a single global
 * peripheral-driver/descriptor registration (g_usb_pstd_driver) and a single connected flag, so opening
 * FS after HS (or vice versa) makes the last-opened port's descriptor be served on both connectors.
 * Default therefore enables HS only; set FS=1/HS=0 via -D to use the USBFS connector instead. */
#ifndef R_USB_PORT_FS_ENABLE
#define R_USB_PORT_FS_ENABLE        (0U) /**< 1U: enable USBFS (g_basic0 / USB_IP0), 0U: compile out. */
#endif

#ifndef R_USB_PORT_HS_ENABLE
#define R_USB_PORT_HS_ENABLE        (1U) /**< 1U: enable USBHS (g_basic1 / USB_IP1), 0U: compile out. */
#endif

#if ((0U == R_USB_PORT_FS_ENABLE) && (0U == R_USB_PORT_HS_ENABLE))
#error "At least one USB CDC port (R_USB_PORT_FS_ENABLE or R_USB_PORT_HS_ENABLE) must be enabled."
#endif

#if ((1U == R_USB_PORT_FS_ENABLE) && (1U == R_USB_PORT_HS_ENABLE))
#error "Only one USB CDC port may be enabled (FSP r_usb_basic supports a single global driver/descriptor registration)."
#endif

#if (1U == R_USB_PORT_FS_ENABLE)
#define R_USB_FS_CTRL               g_basic0_ctrl
#define R_USB_FS_CFG                g_basic0_cfg
#define R_USB_FS_MODULE             USB_IP0
#endif

#if (1U == R_USB_PORT_HS_ENABLE)
#define R_USB_HS_CTRL               g_basic1_ctrl
#define R_USB_HS_CFG                g_basic1_cfg
#define R_USB_HS_MODULE             USB_IP1
#endif

/** [RUSB-CR-002] USB Full-Speed and High-Speed Bulk Maximum Packet Sizes. */
#define R_USB_FS_MPS                (64U)
#define R_USB_HS_MPS                (512U)

/** [RUSB-CR-002] Ring & endpoint buffer sizes (RX ring must strictly exceed HS MPS for Bulk OUT backpressure). */
#define R_USB_RX_RING_SIZE          (1024U)
#define R_USB_TX_RING_SIZE          (1024U)
#define R_USB_EP_BUF_SIZE           (R_USB_HS_MPS)
#define R_USB_LINE_CODING_LEN       (7U)

#if (R_USB_RX_RING_SIZE <= R_USB_HS_MPS)
#error "R_USB_RX_RING_SIZE must be greater than R_USB_HS_MPS (512U) to support Bulk OUT backpressure."
#endif

/**
 * [RUSB-CR-002] 1U: Require host DTR asserted (COM terminal open) before sending Bulk IN data.
 * 0U: Allow TX as soon as USB_STATUS_CONFIGURED is active.
 */
#ifndef R_USB_REQUIRE_DTR
#define R_USB_REQUIRE_DTR           (1U)
#endif

/** [RUSB-CR-002] 1U: Split exact-MPS final TX chunk into (MPS - 1) + 1 bytes to avoid host ZLP stall. */
#define R_USB_AVOID_EXACT_MPS_ZLP   (1U)

/** [RUSB-CR-002] Maximum duration (ms) a Bulk IN transfer can remain busy before R_USB_Stop() recovery. */
#define R_USB_TX_TIMEOUT_MS         (300U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Logical USB PCDC port identifiers on Smart Relay v2 RA6M5.
 * @req RUSB-CR-003
 */
typedef enum e_r_usb_cdc_port
{
    R_USB_CDC_PORT_FS    = 0U, /**< Port 0: USBFS (USB_IP0 / g_basic0 / COM0). */
    R_USB_CDC_PORT_HS    = 1U, /**< Port 1: USBHS (USB_IP1 / g_basic1 / COM1). */
    R_USB_CDC_PORT_COUNT = 2U  /**< Total number of USB CDC ports. */
} r_usb_cdc_port_t;

/**
 * @brief Decoded CDC-ACM SET_LINE_CODING / GET_LINE_CODING parameters.
 * @req RUSB-CR-003
 */
typedef struct st_r_usb_cdc_line_coding
{
    uint32_t baud_rate; /**< DTE bitrate in bps (default 115200). */
    uint8_t  stop_bits; /**< 0: 1 stop bit, 1: 1.5 stop bits, 2: 2 stop bits. */
    uint8_t  parity;    /**< 0: None, 1: Odd, 2: Even, 3: Mark, 4: Space. */
    uint8_t  data_bits; /**< 5, 6, 7, 8, or 16 data bits. */
} r_usb_cdc_line_coding_t;

/**
 * @brief Per-port diagnostic transfer and error counters.
 * @req RUSB-CR-003
 */
typedef struct st_r_usb_cdc_stats
{
    uint32_t tx_bytes;              /**< Total Bulk IN bytes confirmed transmitted. */
    uint32_t rx_bytes;              /**< Total Bulk OUT bytes stored in RX ring. */
    uint32_t rx_overflow_count;     /**< RX bytes dropped due to full ring. */
    uint32_t rx_error_count;        /**< Bulk OUT completions reported with a non-success status. */
    uint32_t rx_backpressure_count; /**< Times Bulk OUT re-arming was paused for flow control. */
    uint32_t tx_timeout_count;      /**< Bulk IN timeouts recovered via R_USB_Stop(). */
    uint32_t tx_error_count;        /**< R_USB_Write() invocation failures. */
} r_usb_cdc_stats_t;

/** @brief Notification callback fired after SET_LINE_CODING completes. @req RUSB-CR-003 */
typedef void (*r_usb_cdc_line_coding_cb_t)(r_usb_cdc_port_t port,
                                           r_usb_cdc_line_coding_t const * const p_coding);

/** @brief Notification callback fired when DTR or RTS state changes (or port detaches). @req RUSB-CR-003 */
typedef void (*r_usb_cdc_line_state_cb_t)(r_usb_cdc_port_t port, bool dtr, bool rts);

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_USB_CDC_Init(void);
fsp_err_t R_USB_CDC_Close(void);
fsp_err_t R_USB_CDC_RegisterCallbacks(r_usb_cdc_port_t port,
                                      r_usb_cdc_line_coding_cb_t line_coding_cb,
                                      r_usb_cdc_line_state_cb_t line_state_cb);
void      R_USB_CDC_Poll(uint32_t now_ms);

bool      R_USB_CDC_IsConfigured(r_usb_cdc_port_t port);
bool      R_USB_CDC_IsReady(r_usb_cdc_port_t port);
bool      R_USB_CDC_IsDtrActive(r_usb_cdc_port_t port);
bool      R_USB_CDC_IsRtsActive(r_usb_cdc_port_t port);
bool      R_USB_CDC_IsTxBusy(r_usb_cdc_port_t port);

uint32_t  R_USB_CDC_TxFreeSpace(r_usb_cdc_port_t port);
uint32_t  R_USB_CDC_RxFreeSpace(r_usb_cdc_port_t port);
uint32_t  R_USB_CDC_GetNegotiatedMps(r_usb_cdc_port_t port);
fsp_err_t R_USB_CDC_GetLineCoding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t * const p_out);

uint32_t  R_USB_CDC_WriteAsync(r_usb_cdc_port_t port, uint8_t const * const p_data, uint32_t length);
fsp_err_t R_USB_CDC_WriteBlocking(r_usb_cdc_port_t port,
                                  uint8_t const * const p_data,
                                  uint32_t length,
                                  uint32_t timeout_ms);

uint32_t  R_USB_CDC_Available(r_usb_cdc_port_t port);
uint32_t  R_USB_CDC_Read(r_usb_cdc_port_t port, uint8_t * const p_buf, uint32_t max_len);
void      R_USB_CDC_FlushRx(r_usb_cdc_port_t port);
void      R_USB_CDC_FlushTx(r_usb_cdc_port_t port);
fsp_err_t R_USB_CDC_GetStats(r_usb_cdc_port_t port, r_usb_cdc_stats_t * const p_stats);
void      R_USB_CDC_ResetStats(r_usb_cdc_port_t port);

/*******************************************************************************************************************//**
 * @} (end defgroup R_USB_CDC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_USB_H_ */
