/*******************************************************************************************************************//**
 * @file r_usb.c
 * @brief Implementation of the R_USB_CDC non-blocking Dual USB PCDC (USBFS + USBHS) IP driver for RA6M5 FSP.
 *
 * @req RUSB-CR-004, RUSB-CR-005, RUSB-CR-006, RUSB-CR-007, RUSB-CR-008, RUSB-CR-009, RUSB-CR-010,
 *      RUSB-CR-011, RUSB-CR-012, RUSB-CR-013, RUSB-CR-014, RUSB-CR-015, RUSB-CR-016, RUSB-CR-017, RUSB-CR-018
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <string.h>
#include "r_usb.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_USB_CDC_CTRL_LINE_DTR_MASK    (0x0001U)
#define R_USB_CDC_CTRL_LINE_RTS_MASK    (0x0002U)
#define R_USB_HS_RHST_HIGH_SPEED        (3U)

/* CDC-ACM class requests must carry bmRequestType = class/interface with the documented direction. */
#define R_USB_CDC_BMREQ_DIR_IN          (0x0080U)
#define R_USB_CDC_BMREQ_TYPE_CLASS      (0x0020U)
#define R_USB_CDC_BMREQ_TYPE_MASK       (0x0060U)
#define R_USB_CDC_BMREQ_RECIP_INTERFACE (0x0001U)
#define R_USB_CDC_BMREQ_RECIP_MASK      (0x001FU)

#ifndef USB_PCDC_SET_SEND_BREAK
#define USB_PCDC_SET_SEND_BREAK         (0x2300U)
#endif

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Per-port runtime context for USBFS (Port 0) and USBHS (Port 1).
 * @req RUSB-CR-004, RUSB-CR-007, RUSB-CR-009
 */
typedef struct st_r_usb_cdc_ctx
{
    r_usb_cdc_port_t           port_id;
    bool                       enabled;
    bool                       opened;
    usb_ctrl_t               * p_ctrl;
    usb_cfg_t const          * p_cfg;
    uint8_t                    module_number;

    uint32_t                   mps;
    bool                       configured;
    bool                       suspended;
    bool                       dtr_active;
    bool                       rts_active;
    bool                       rx_armed;
    bool                       tx_busy;
    bool                       tx_wdg_armed;
    bool                       pending_set_line_coding;
    uint32_t                   tx_start_ms;
    uint32_t                   tx_in_flight;

    uint16_t                   rx_head;
    uint16_t                   rx_tail;
    uint16_t                   tx_head;
    uint16_t                   tx_tail;

    r_usb_cdc_line_coding_cb_t line_coding_cb;
    r_usb_cdc_line_state_cb_t  line_state_cb;
    r_usb_cdc_stats_t          stats;

    uint8_t                  * p_rx_ep_buf;
    uint8_t                  * p_tx_ep_buf;
    uint8_t                  * p_line_coding_buf;
    uint8_t                    rx_ring[R_USB_RX_RING_SIZE];
    uint8_t                    tx_ring[R_USB_TX_RING_SIZE];
} r_usb_cdc_ctx_t;

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

/* [RUSB-CR-004] 4-byte aligned endpoint & control buffers for RA6M5 USBHS 32-bit DMA/DTC. */
static uint8_t g_r_usb_rx_ep_buf[R_USB_CDC_PORT_COUNT][R_USB_EP_BUF_SIZE] BSP_ALIGN_VARIABLE(4);
static uint8_t g_r_usb_tx_ep_buf[R_USB_CDC_PORT_COUNT][R_USB_EP_BUF_SIZE] BSP_ALIGN_VARIABLE(4);
static uint8_t g_r_usb_line_coding_buf[R_USB_CDC_PORT_COUNT][8U] BSP_ALIGN_VARIABLE(4);

static r_usb_cdc_ctx_t g_r_usb_ports[R_USB_CDC_PORT_COUNT] =
{
    [R_USB_CDC_PORT_FS] =
    {
        .port_id           = R_USB_CDC_PORT_FS,
#if (1U == R_USB_PORT_FS_ENABLE)
        .enabled           = true,
        .p_ctrl            = &R_USB_FS_CTRL,
        .p_cfg             = &R_USB_FS_CFG,
        .module_number     = R_USB_FS_MODULE,
#else
        .enabled           = false,
        .p_ctrl            = NULL,
        .p_cfg             = NULL,
        .module_number     = 0xFFU,
#endif
        .opened            = false,
        .mps               = R_USB_FS_MPS,
        .p_rx_ep_buf       = g_r_usb_rx_ep_buf[R_USB_CDC_PORT_FS],
        .p_tx_ep_buf       = g_r_usb_tx_ep_buf[R_USB_CDC_PORT_FS],
        .p_line_coding_buf = g_r_usb_line_coding_buf[R_USB_CDC_PORT_FS]
    },
    [R_USB_CDC_PORT_HS] =
    {
        .port_id           = R_USB_CDC_PORT_HS,
#if (1U == R_USB_PORT_HS_ENABLE)
        .enabled           = true,
        .p_ctrl            = &R_USB_HS_CTRL,
        .p_cfg             = &R_USB_HS_CFG,
        .module_number     = R_USB_HS_MODULE,
#else
        .enabled           = false,
        .p_ctrl            = NULL,
        .p_cfg             = NULL,
        .module_number     = 0xFFU,
#endif
        .opened            = false,
        .mps               = R_USB_FS_MPS,
        .p_rx_ep_buf       = g_r_usb_rx_ep_buf[R_USB_CDC_PORT_HS],
        .p_tx_ep_buf       = g_r_usb_tx_ep_buf[R_USB_CDC_PORT_HS],
        .p_line_coding_buf = g_r_usb_line_coding_buf[R_USB_CDC_PORT_HS]
    }
};

static bool     g_r_usb_initialized  = false;
static uint32_t g_r_usb_last_poll_ms = 0U;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void              r_usb_set_default_line_coding(uint8_t * const p_buf);
static void              r_usb_decode_line_coding(uint8_t const * const p_buf, r_usb_cdc_line_coding_t * const p_out);
static r_usb_cdc_ctx_t * r_usb_find_ctx_by_module(uint8_t module_number);
static bool              r_usb_port_is_open(r_usb_cdc_port_t port);
static bool              r_usb_ctx_is_ready(r_usb_cdc_ctx_t const * const p_ctx);
static uint32_t          r_usb_rx_used(r_usb_cdc_ctx_t const * const p_ctx);
static uint32_t          r_usb_rx_free(r_usb_cdc_ctx_t const * const p_ctx);
static uint32_t          r_usb_tx_used(r_usb_cdc_ctx_t const * const p_ctx);
static void              r_usb_ring_rx_push(r_usb_cdc_ctx_t * const p_ctx, uint8_t const * const p_data, uint32_t len);
static void              r_usb_arm_read(r_usb_cdc_ctx_t * const p_ctx);
static void              r_usb_abort_tx(r_usb_cdc_ctx_t * const p_ctx);
static void              r_usb_update_negotiated_mps(r_usb_cdc_ctx_t * const p_ctx);
static void              r_usb_try_start_tx(r_usb_cdc_ctx_t * const p_ctx);
static void              r_usb_handle_event(usb_event_info_t const * const p_info, usb_status_t event);
static void              r_usb_drain_events(void);

/*******************************************************************************************************************//**
 * @addtogroup R_USB_CDC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Opens all enabled USB PCDC ports (USBFS / USBHS) with atomic rollback if a later port fails.
 *
 * @req RUSB-CR-004, RUSB-CR-005
 *
 * @retval FSP_SUCCESS          All enabled ports opened cleanly.
 * @retval FSP_ERR_ALREADY_OPEN Driver is already initialized.
 * @return Any FSP error code returned by R_USB_Open().
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_Init(void)
{
    fsp_err_t err;
    uint32_t  index;
    uint32_t  rollback;

    /* [RUSB-CR-004] Prevent double initialization. */
    if (g_r_usb_initialized)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    g_r_usb_last_poll_ms = 0U;

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        r_usb_cdc_ctx_t * const p_ctx = &g_r_usb_ports[index];

        if ((!p_ctx->enabled) || (NULL == p_ctx->p_ctrl) || (NULL == p_ctx->p_cfg))
        {
            continue;
        }

        p_ctx->opened                  = false;
        p_ctx->mps                     = R_USB_FS_MPS;
        p_ctx->configured              = false;
        p_ctx->suspended               = false;
        p_ctx->dtr_active              = false;
        p_ctx->rts_active              = false;
        p_ctx->rx_armed                = false;
        p_ctx->tx_busy                 = false;
        p_ctx->tx_wdg_armed            = false;
        p_ctx->pending_set_line_coding = false;
        p_ctx->tx_start_ms             = 0U;
        p_ctx->tx_in_flight            = 0U;
        p_ctx->rx_head                 = 0U;
        p_ctx->rx_tail                 = 0U;
        p_ctx->tx_head                 = 0U;
        p_ctx->tx_tail                 = 0U;
        r_usb_set_default_line_coding(p_ctx->p_line_coding_buf);
        memset(&p_ctx->stats, 0, sizeof(p_ctx->stats));

        err = R_USB_Open(p_ctx->p_ctrl, p_ctx->p_cfg);

        if (FSP_SUCCESS != err)
        {
            /* [RUSB-CR-005] Atomic rollback of previously opened USB ports. */
            for (rollback = 0U; rollback < index; rollback++)
            {
                if (g_r_usb_ports[rollback].opened)
                {
                    (void) R_USB_Close(g_r_usb_ports[rollback].p_ctrl);
                    g_r_usb_ports[rollback].opened = false;
                }
            }

            return err;
        }

        p_ctx->opened = true;
    }

    g_r_usb_initialized = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes all opened USB PCDC ports and clears per-port runtime states.
 * @req RUSB-CR-006
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_Close(void)
{
    fsp_err_t first_err = FSP_SUCCESS;
    uint32_t  index;
    bool      all_closed = true;

    if (!g_r_usb_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        r_usb_cdc_ctx_t * const p_ctx = &g_r_usb_ports[index];

        if (p_ctx->opened)
        {
            fsp_err_t const err = R_USB_Close(p_ctx->p_ctrl);
            if (FSP_SUCCESS != err)
            {
                /* Keep this port's state so a later R_USB_CDC_Close() retry can finish the job. */
                if (FSP_SUCCESS == first_err)
                {
                    first_err = err;
                }
                all_closed = false;
                continue;
            }

            p_ctx->opened                  = false;
            p_ctx->configured              = false;
            p_ctx->suspended               = false;
            p_ctx->dtr_active              = false;
            p_ctx->rts_active              = false;
            p_ctx->rx_armed                = false;
            p_ctx->tx_busy                 = false;
            p_ctx->tx_wdg_armed            = false;
            p_ctx->pending_set_line_coding = false;
            p_ctx->tx_in_flight            = 0U;
            p_ctx->rx_head                 = 0U;
            p_ctx->rx_tail                 = 0U;
            p_ctx->tx_head                 = 0U;
            p_ctx->tx_tail                 = 0U;
        }
    }

    if (all_closed)
    {
        g_r_usb_initialized = false;
    }

    return first_err;
}

/*******************************************************************************************************************//**
 * @brief Registers optional line-coding and DTR/RTS state-change callbacks for one USB CDC port.
 * @req RUSB-CR-007
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_RegisterCallbacks(r_usb_cdc_port_t port,
                                      r_usb_cdc_line_coding_cb_t line_coding_cb,
                                      r_usb_cdc_line_state_cb_t line_state_cb)
{
    if (port >= R_USB_CDC_PORT_COUNT)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_usb_ports[port].line_coding_cb = line_coding_cb;
    g_r_usb_ports[port].line_state_cb  = line_state_cb;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Unified bare-metal event dispatcher, Bulk OUT backpressure recovery, and idle-safe TX watchdog.
 * @req RUSB-CR-008, RUSB-CR-009, RUSB-CR-010, RUSB-CR-011
 **********************************************************************************************************************/
void R_USB_CDC_Poll(uint32_t now_ms)
{
    bool     any_tx_aborted = false;
    uint32_t index;

    if (!g_r_usb_initialized)
    {
        return;
    }

    g_r_usb_last_poll_ms = now_ms;

    /* [RUSB-CR-008] Drain unified R_USB_EventGet() queue for both USB_IP0 and USB_IP1. */
    r_usb_drain_events();

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        r_usb_cdc_ctx_t * const p_ctx = &g_r_usb_ports[index];

        if (!p_ctx->opened)
        {
            continue;
        }

        /* [RUSB-CR-009] Re-arm Bulk OUT once backpressure clears (>= mps free in RX ring). */
        if (p_ctx->configured && (!p_ctx->suspended) && (!p_ctx->rx_armed) && (r_usb_rx_free(p_ctx) >= p_ctx->mps))
        {
            r_usb_arm_read(p_ctx);
        }

        /* [RUSB-CR-010] Idle-gap-safe TX watchdog: latch start time on first poll observing tx_busy. */
        if (p_ctx->tx_busy)
        {
            if (!p_ctx->tx_wdg_armed)
            {
                p_ctx->tx_start_ms  = now_ms;
                p_ctx->tx_wdg_armed = true;
            }
            else if ((uint32_t) (now_ms - p_ctx->tx_start_ms) >= R_USB_TX_TIMEOUT_MS)
            {
                p_ctx->stats.tx_timeout_count++;
                r_usb_abort_tx(p_ctx);
                p_ctx->tx_tail = p_ctx->tx_head;
                any_tx_aborted = true;
            }
        }
        else
        {
            r_usb_try_start_tx(p_ctx);
        }
    }

    /* Drain any completion/abort events synchronously enqueued by R_USB_Stop(). */
    if (any_tx_aborted)
    {
        r_usb_drain_events();
    }
}

/*******************************************************************************************************************//**
 * @brief Returns true if port is open, configured by USB host, and not suspended.
 * @req RUSB-CR-012
 **********************************************************************************************************************/
bool R_USB_CDC_IsConfigured(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return false;
    }

    return g_r_usb_ports[port].configured && (!g_r_usb_ports[port].suspended);
}

/*******************************************************************************************************************//**
 * @brief Returns true if port is ready for Bulk IN transmission (configured, awake, and DTR active if required).
 * @req RUSB-CR-012
 **********************************************************************************************************************/
bool R_USB_CDC_IsReady(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return false;
    }

    return r_usb_ctx_is_ready(&g_r_usb_ports[port]);
}

/*******************************************************************************************************************//**
 * @brief Returns current host DTR state for port.
 * @req RUSB-CR-012
 **********************************************************************************************************************/
bool R_USB_CDC_IsDtrActive(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return false;
    }

    return g_r_usb_ports[port].dtr_active;
}

/*******************************************************************************************************************//**
 * @brief Returns current host RTS state for port.
 * @req RUSB-CR-012
 **********************************************************************************************************************/
bool R_USB_CDC_IsRtsActive(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return false;
    }

    return g_r_usb_ports[port].rts_active;
}

/*******************************************************************************************************************//**
 * @brief Returns true if Bulk IN transfer is active or queued bytes remain in TX ring.
 * @req RUSB-CR-012
 **********************************************************************************************************************/
bool R_USB_CDC_IsTxBusy(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return false;
    }

    return g_r_usb_ports[port].tx_busy || (0U != r_usb_tx_used(&g_r_usb_ports[port]));
}

/*******************************************************************************************************************//**
 * @brief Returns free byte capacity remaining in TX ring buffer for port.
 * @req RUSB-CR-013
 **********************************************************************************************************************/
uint32_t R_USB_CDC_TxFreeSpace(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return 0U;
    }

    return (R_USB_TX_RING_SIZE - 1U) - r_usb_tx_used(&g_r_usb_ports[port]);
}

/*******************************************************************************************************************//**
 * @brief Returns free byte capacity remaining in RX ring buffer for port.
 * @req RUSB-CR-013
 **********************************************************************************************************************/
uint32_t R_USB_CDC_RxFreeSpace(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return 0U;
    }

    return r_usb_rx_free(&g_r_usb_ports[port]);
}

/*******************************************************************************************************************//**
 * @brief Returns negotiated Bulk Maximum Packet Size (64 B FS or 512 B HS) for port.
 * @req RUSB-CR-013
 **********************************************************************************************************************/
uint32_t R_USB_CDC_GetNegotiatedMps(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return 0U;
    }

    return g_r_usb_ports[port].mps;
}

/*******************************************************************************************************************//**
 * @brief Decodes the current CDC-ACM line coding parameters for port.
 * @req RUSB-CR-013
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_GetLineCoding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t * const p_out)
{
    if (!r_usb_port_is_open(port))
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_out)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    r_usb_decode_line_coding(g_r_usb_ports[port].p_line_coding_buf, p_out);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Enqueues up to length bytes non-blockingly into TX ring and kicks Bulk IN transfer if idle.
 * @req RUSB-CR-014
 **********************************************************************************************************************/
uint32_t R_USB_CDC_WriteAsync(r_usb_cdc_port_t port, uint8_t const * const p_data, uint32_t length)
{
    r_usb_cdc_ctx_t * p_ctx;
    uint32_t          free_space;
    uint32_t          to_copy;
    uint32_t          first_part;
    uint32_t          second_part;

    if ((!r_usb_port_is_open(port)) || (NULL == p_data) || (0U == length))
    {
        return 0U;
    }

    p_ctx = &g_r_usb_ports[port];
    if (!r_usb_ctx_is_ready(p_ctx))
    {
        return 0U;
    }

    free_space = (R_USB_TX_RING_SIZE - 1U) - r_usb_tx_used(p_ctx);
    to_copy    = (length > free_space) ? free_space : length;

    if (0U == to_copy)
    {
        return 0U;
    }

    first_part = R_USB_TX_RING_SIZE - p_ctx->tx_head;
    if (first_part > to_copy)
    {
        first_part = to_copy;
    }

    memcpy(&p_ctx->tx_ring[p_ctx->tx_head], p_data, first_part);
    second_part = to_copy - first_part;

    if (second_part > 0U)
    {
        memcpy(&p_ctx->tx_ring[0], &p_data[first_part], second_part);
        p_ctx->tx_head = (uint16_t) second_part;
    }
    else
    {
        p_ctx->tx_head = (uint16_t) ((p_ctx->tx_head + first_part) % R_USB_TX_RING_SIZE);
    }

    r_usb_try_start_tx(p_ctx);

    return to_copy;
}

/*******************************************************************************************************************//**
 * @brief Transmits all length bytes blocking up to timeout_ms, recovering cleanly via R_USB_Stop() on timeout.
 * @req RUSB-CR-015
 *
 * @note timeout_ms is counted from the wait loop's own 50 us delay steps; time spent inside r_usb_drain_events()
 *       and r_usb_try_start_tx() is not measured because this driver has no tick source, so the effective wall
 *       time may exceed timeout_ms. On timeout the stalled Bulk IN transfer is aborted and all queued TX bytes
 *       are discarded to return the port to a known state; timeout_ms == 0U performs one non-blocking attempt.
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_WriteBlocking(r_usb_cdc_port_t port,
                                  uint8_t const * const p_data,
                                  uint32_t length,
                                  uint32_t timeout_ms)
{
    uint32_t offset     = 0U;
    uint32_t elapsed_ms = 0U;
    uint32_t sub_us     = 0U;

    if ((port >= R_USB_CDC_PORT_COUNT) || (NULL == p_data) || (0U == length))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (!R_USB_CDC_IsReady(port))
    {
        return FSP_ERR_NOT_OPEN;
    }

    offset += R_USB_CDC_WriteAsync(port, p_data, length);

    /* Non-blocking single attempt when timeout_ms == 0U. */
    if (0U == timeout_ms)
    {
        return (offset >= length) ? FSP_SUCCESS : FSP_ERR_TIMEOUT;
    }

    while ((offset < length) || R_USB_CDC_IsTxBusy(port))
    {
        r_usb_drain_events();

        if (!R_USB_CDC_IsReady(port))
        {
            return FSP_ERR_ABORTED;
        }

        if (offset < length)
        {
            offset += R_USB_CDC_WriteAsync(port, &p_data[offset], length - offset);
        }
        else
        {
            r_usb_try_start_tx(&g_r_usb_ports[port]);
        }

        if ((offset >= length) && (!R_USB_CDC_IsTxBusy(port)))
        {
            return FSP_SUCCESS;
        }

        if (elapsed_ms >= timeout_ms)
        {
            /* [RUSB-CR-015] Recover stalled Bulk IN transfer cleanly on blocking timeout. */
            g_r_usb_ports[port].stats.tx_timeout_count++;
            r_usb_abort_tx(&g_r_usb_ports[port]);
            g_r_usb_ports[port].tx_tail = g_r_usb_ports[port].tx_head;
            r_usb_drain_events();
            return FSP_ERR_TIMEOUT;
        }

        R_BSP_SoftwareDelay(50U, BSP_DELAY_UNITS_MICROSECONDS);
        sub_us += 50U;
        if (sub_us >= 1000U)
        {
            sub_us -= 1000U;
            elapsed_ms++;
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns number of unread RX bytes buffered for port.
 * @req RUSB-CR-016
 **********************************************************************************************************************/
uint32_t R_USB_CDC_Available(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return 0U;
    }

    return r_usb_rx_used(&g_r_usb_ports[port]);
}

/*******************************************************************************************************************//**
 * @brief Reads up to max_len received bytes non-blockingly and resumes Bulk OUT if backpressure cleared.
 * @req RUSB-CR-009, RUSB-CR-016
 **********************************************************************************************************************/
uint32_t R_USB_CDC_Read(r_usb_cdc_port_t port, uint8_t * const p_buf, uint32_t max_len)
{
    uint32_t          count = 0U;
    r_usb_cdc_ctx_t * p_ctx;

    if ((!r_usb_port_is_open(port)) || (NULL == p_buf) || (0U == max_len))
    {
        return 0U;
    }

    p_ctx = &g_r_usb_ports[port];

    while ((count < max_len) && (p_ctx->rx_tail != p_ctx->rx_head))
    {
        p_buf[count]   = p_ctx->rx_ring[p_ctx->rx_tail];
        p_ctx->rx_tail = (uint16_t) ((p_ctx->rx_tail + 1U) % R_USB_RX_RING_SIZE);
        count++;
    }

    /* [RUSB-CR-009] Resume Bulk OUT immediately once >= mps free space is restored. */
    if ((count > 0U) && (!p_ctx->rx_armed) && (r_usb_rx_free(p_ctx) >= p_ctx->mps))
    {
        r_usb_arm_read(p_ctx);
    }

    return count;
}

/*******************************************************************************************************************//**
 * @brief Flushes RX ring buffer for port and re-arms Bulk OUT reception if configured and awake.
 * @req RUSB-CR-017
 **********************************************************************************************************************/
void R_USB_CDC_FlushRx(r_usb_cdc_port_t port)
{
    r_usb_cdc_ctx_t * p_ctx;

    if (!r_usb_port_is_open(port))
    {
        return;
    }

    p_ctx          = &g_r_usb_ports[port];
    p_ctx->rx_tail = p_ctx->rx_head;

    if ((!p_ctx->rx_armed) && p_ctx->configured && (!p_ctx->suspended))
    {
        r_usb_arm_read(p_ctx);
    }
}

/*******************************************************************************************************************//**
 * @brief Drains pending events, aborts active Bulk IN transfer, and clears TX ring buffer for port.
 * @req RUSB-CR-017
 **********************************************************************************************************************/
void R_USB_CDC_FlushTx(r_usb_cdc_port_t port)
{
    r_usb_cdc_ctx_t * p_ctx;

    if (!r_usb_port_is_open(port))
    {
        return;
    }

    p_ctx = &g_r_usb_ports[port];

    r_usb_drain_events();
    r_usb_abort_tx(p_ctx);
    p_ctx->tx_tail = p_ctx->tx_head;
    r_usb_drain_events();
}

/*******************************************************************************************************************//**
 * @brief Copies per-port diagnostic statistics snapshot into *p_stats.
 * @req RUSB-CR-018
 **********************************************************************************************************************/
fsp_err_t R_USB_CDC_GetStats(r_usb_cdc_port_t port, r_usb_cdc_stats_t * const p_stats)
{
    if (!r_usb_port_is_open(port))
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_stats)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    *p_stats = g_r_usb_ports[port].stats;
    FSP_CRITICAL_SECTION_EXIT;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Resets all diagnostic counters for one USB CDC port.
 * @req RUSB-CR-018
 **********************************************************************************************************************/
void R_USB_CDC_ResetStats(r_usb_cdc_port_t port)
{
    if (!r_usb_port_is_open(port))
    {
        return;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    memset(&g_r_usb_ports[port].stats, 0, sizeof(g_r_usb_ports[port].stats));
    FSP_CRITICAL_SECTION_EXIT;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_usb_set_default_line_coding(uint8_t * const p_buf)
{
    /* 115200 bps (0x0001C200 LE), 1 stop bit (0), Parity None (0), 8 data bits (8). */
    p_buf[0] = 0x00U;
    p_buf[1] = 0xC2U;
    p_buf[2] = 0x01U;
    p_buf[3] = 0x00U;
    p_buf[4] = 0x00U;
    p_buf[5] = 0x00U;
    p_buf[6] = 0x08U;
    p_buf[7] = 0x00U;
}

static void r_usb_decode_line_coding(uint8_t const * const p_buf, r_usb_cdc_line_coding_t * const p_out)
{
    p_out->baud_rate = ((uint32_t) p_buf[0]) |
                       ((uint32_t) p_buf[1] << 8U) |
                       ((uint32_t) p_buf[2] << 16U) |
                       ((uint32_t) p_buf[3] << 24U);
    p_out->stop_bits = p_buf[4];
    p_out->parity    = p_buf[5];
    p_out->data_bits = p_buf[6];
}

static r_usb_cdc_ctx_t * r_usb_find_ctx_by_module(uint8_t module_number)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        if (g_r_usb_ports[index].enabled &&
            g_r_usb_ports[index].opened &&
            (g_r_usb_ports[index].module_number == module_number))
        {
            return &g_r_usb_ports[index];
        }
    }

    return NULL;
}

static bool r_usb_port_is_open(r_usb_cdc_port_t port)
{
    return (g_r_usb_initialized &&
            (port < R_USB_CDC_PORT_COUNT) &&
            g_r_usb_ports[port].enabled &&
            g_r_usb_ports[port].opened);
}

static bool r_usb_ctx_is_ready(r_usb_cdc_ctx_t const * const p_ctx)
{
    if ((!p_ctx->enabled) || (!p_ctx->opened) || (!p_ctx->configured) || p_ctx->suspended)
    {
        return false;
    }

#if (1U == R_USB_REQUIRE_DTR)
    if (!p_ctx->dtr_active)
    {
        return false;
    }
#endif

    return true;
}

static uint32_t r_usb_rx_used(r_usb_cdc_ctx_t const * const p_ctx)
{
    if (p_ctx->rx_head >= p_ctx->rx_tail)
    {
        return (uint32_t) (p_ctx->rx_head - p_ctx->rx_tail);
    }

    return (uint32_t) ((R_USB_RX_RING_SIZE - p_ctx->rx_tail) + p_ctx->rx_head);
}

static uint32_t r_usb_rx_free(r_usb_cdc_ctx_t const * const p_ctx)
{
    return (R_USB_RX_RING_SIZE - 1U) - r_usb_rx_used(p_ctx);
}

static uint32_t r_usb_tx_used(r_usb_cdc_ctx_t const * const p_ctx)
{
    if (p_ctx->tx_head >= p_ctx->tx_tail)
    {
        return (uint32_t) (p_ctx->tx_head - p_ctx->tx_tail);
    }

    return (uint32_t) ((R_USB_TX_RING_SIZE - p_ctx->tx_tail) + p_ctx->tx_head);
}

static void r_usb_ring_rx_push(r_usb_cdc_ctx_t * const p_ctx, uint8_t const * const p_data, uint32_t len)
{
    uint32_t index;

    for (index = 0U; index < len; index++)
    {
        uint16_t const next_head = (uint16_t) ((p_ctx->rx_head + 1U) % R_USB_RX_RING_SIZE);

        if (next_head == p_ctx->rx_tail)
        {
            p_ctx->stats.rx_overflow_count++;
            break;
        }

        p_ctx->rx_ring[p_ctx->rx_head] = p_data[index];
        p_ctx->rx_head                 = next_head;
        p_ctx->stats.rx_bytes++;
    }
}

static void r_usb_arm_read(r_usb_cdc_ctx_t * const p_ctx)
{
    if ((!p_ctx->configured) || p_ctx->suspended || p_ctx->rx_armed)
    {
        return;
    }

    /* [RUSB-CR-009] Bulk OUT backpressure: hardware NAKs host until a full MPS packet fits. */
    if (r_usb_rx_free(p_ctx) < p_ctx->mps)
    {
        p_ctx->stats.rx_backpressure_count++;
        return;
    }

    if (FSP_SUCCESS == R_USB_Read(p_ctx->p_ctrl, p_ctx->p_rx_ep_buf, p_ctx->mps, USB_CLASS_PCDC))
    {
        p_ctx->rx_armed = true;
    }
}

static void r_usb_abort_tx(r_usb_cdc_ctx_t * const p_ctx)
{
    if (p_ctx->tx_busy)
    {
        (void) R_USB_Stop(p_ctx->p_ctrl, USB_TRANSFER_WRITE, USB_CLASS_PCDC);
        p_ctx->tx_busy      = false;
        p_ctx->tx_wdg_armed = false;
        p_ctx->tx_in_flight = 0U;
    }
}

static void r_usb_update_negotiated_mps(r_usb_cdc_ctx_t * const p_ctx)
{
    p_ctx->mps = R_USB_FS_MPS;

#if defined(R_USB_HS0)
    /* [RUSB-CR-008] On RA6M5, USB_IP1 is USBHS: DVSTCTR0.RHST == 3 indicates High-Speed (512 B Bulk MPS). */
    if (USB_IP1 == p_ctx->module_number)
    {
        if (R_USB_HS_RHST_HIGH_SPEED == R_USB_HS0->DVSTCTR0_b.RHST)
        {
            p_ctx->mps = R_USB_HS_MPS;
        }
    }
#endif

    if (p_ctx->mps > R_USB_EP_BUF_SIZE)
    {
        p_ctx->mps = R_USB_EP_BUF_SIZE;
    }
}

static void r_usb_try_start_tx(r_usb_cdc_ctx_t * const p_ctx)
{
    uint32_t  available;
    uint32_t  chunk;
    uint32_t  first_part;
    uint32_t  second_part;
    fsp_err_t err;

    if (p_ctx->tx_busy || (!r_usb_ctx_is_ready(p_ctx)))
    {
        return;
    }

    available = r_usb_tx_used(p_ctx);
    if (0U == available)
    {
        return;
    }

    chunk = (available > p_ctx->mps) ? p_ctx->mps : available;

#if (1U == R_USB_AVOID_EXACT_MPS_ZLP)
    /* [RUSB-CR-014] Split an exact-MPS final chunk into (MPS - 1) + 1 bytes to prevent ZLP wait. */
    if ((chunk == p_ctx->mps) && (available == chunk) && (chunk > 1U))
    {
        chunk -= 1U;
    }
#endif

    first_part = R_USB_TX_RING_SIZE - p_ctx->tx_tail;
    if (first_part > chunk)
    {
        first_part = chunk;
    }

    memcpy(p_ctx->p_tx_ep_buf, &p_ctx->tx_ring[p_ctx->tx_tail], first_part);
    second_part = chunk - first_part;
    if (second_part > 0U)
    {
        memcpy(&p_ctx->p_tx_ep_buf[first_part], &p_ctx->tx_ring[0], second_part);
    }

    p_ctx->tx_in_flight = chunk;
    p_ctx->tx_busy      = true;
    p_ctx->tx_wdg_armed = false;

    err = R_USB_Write(p_ctx->p_ctrl, p_ctx->p_tx_ep_buf, chunk, USB_CLASS_PCDC);
    if (FSP_SUCCESS != err)
    {
        p_ctx->tx_busy      = false;
        p_ctx->tx_wdg_armed = false;
        p_ctx->tx_in_flight = 0U;
        p_ctx->stats.tx_error_count++;
    }
}

static void r_usb_handle_event(usb_event_info_t const * const p_info, usb_status_t event)
{
    r_usb_cdc_ctx_t * const p_ctx = r_usb_find_ctx_by_module(p_info->module_number);

    if (NULL == p_ctx)
    {
        return;
    }

    switch (event)
    {
        case USB_STATUS_CONFIGURED:
        {
            p_ctx->configured              = true;
            p_ctx->suspended               = false;
            p_ctx->rx_armed                = false;
            p_ctx->rx_tail                 = p_ctx->rx_head; /* drop bytes queued by any previous session */
            p_ctx->tx_busy                 = false;
            p_ctx->tx_wdg_armed            = false;
            p_ctx->tx_in_flight            = 0U;
            p_ctx->pending_set_line_coding = false;

            r_usb_update_negotiated_mps(p_ctx);
            r_usb_arm_read(p_ctx);
            r_usb_try_start_tx(p_ctx);
            break;
        }

        case USB_STATUS_READ_COMPLETE:
        {
            uint32_t rx_len = p_info->data_size;

            p_ctx->rx_armed = false;

            if (FSP_SUCCESS != p_info->status)
            {
                /* Failed/short/over-size transfer: do not deliver its buffer contents as received data. */
                p_ctx->stats.rx_error_count++;
                r_usb_arm_read(p_ctx);
                break;
            }

            /* Clamp reported transfer size to endpoint buffer capacity for safety. */
            if (rx_len > R_USB_EP_BUF_SIZE)
            {
                rx_len = R_USB_EP_BUF_SIZE;
            }

            if (rx_len > 0U)
            {
                r_usb_ring_rx_push(p_ctx, p_ctx->p_rx_ep_buf, rx_len);
            }

            r_usb_arm_read(p_ctx);
            break;
        }

        case USB_STATUS_WRITE_COMPLETE:
        {
            if (FSP_SUCCESS != p_info->status)
            {
                /* Transfer failed: drop this chunk (advance tail) so the queue makes progress instead of
                 * retrying the same doomed packet forever on every Poll(), count the error, and never
                 * claim the bytes in tx_bytes. Remaining queued chunks are started normally. */
                p_ctx->stats.tx_error_count++;
                if (p_ctx->tx_busy)
                {
                    p_ctx->tx_tail = (uint16_t) ((p_ctx->tx_tail + p_ctx->tx_in_flight) % R_USB_TX_RING_SIZE);
                }
                p_ctx->tx_busy      = false;
                p_ctx->tx_wdg_armed = false;
                p_ctx->tx_in_flight = 0U;
                r_usb_try_start_tx(p_ctx);
                break;
            }

            if (p_ctx->tx_busy)
            {
                p_ctx->tx_tail = (uint16_t) ((p_ctx->tx_tail + p_ctx->tx_in_flight) % R_USB_TX_RING_SIZE);
                p_ctx->stats.tx_bytes += p_ctx->tx_in_flight;
            }

            p_ctx->tx_busy      = false;
            p_ctx->tx_wdg_armed = false;
            p_ctx->tx_in_flight = 0U;

            r_usb_try_start_tx(p_ctx);
            break;
        }

        case USB_STATUS_REQUEST:
        {
            /* [RUSB-CR-011] Handle CDC-ACM class control requests. */
            uint16_t const req            = (uint16_t) (p_info->setup.request_type & USB_BREQUEST);
            bool const     is_class_iface = (R_USB_CDC_BMREQ_TYPE_CLASS ==
                                             (p_info->setup.request_type & R_USB_CDC_BMREQ_TYPE_MASK)) &&
                                            (R_USB_CDC_BMREQ_RECIP_INTERFACE ==
                                             (p_info->setup.request_type & R_USB_CDC_BMREQ_RECIP_MASK));
            bool const     is_out = is_class_iface &&
                                    (0U == (p_info->setup.request_type & R_USB_CDC_BMREQ_DIR_IN));
            bool const     is_in  = is_class_iface &&
                                    (0U != (p_info->setup.request_type & R_USB_CDC_BMREQ_DIR_IN));

            if ((USB_PCDC_SET_LINE_CODING == req) && is_out)
            {
                if (R_USB_LINE_CODING_LEN == p_info->setup.request_length)
                {
                    fsp_err_t const err = R_USB_PeriControlDataGet(p_ctx->p_ctrl,
                                                                   p_ctx->p_line_coding_buf,
                                                                   R_USB_LINE_CODING_LEN);

                    if (FSP_SUCCESS == err)
                    {
                        p_ctx->pending_set_line_coding = true;
                    }
                    else
                    {
                        p_ctx->pending_set_line_coding = false;
                        (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_STALL);
                    }
                }
                else
                {
                    (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_STALL);
                }
            }
            else if ((USB_PCDC_GET_LINE_CODING == req) && is_in)
            {
                if (R_USB_LINE_CODING_LEN == p_info->setup.request_length)
                {
                    (void) R_USB_PeriControlDataSet(p_ctx->p_ctrl,
                                                    p_ctx->p_line_coding_buf,
                                                    R_USB_LINE_CODING_LEN);
                }
                else
                {
                    (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_STALL);
                }
            }
            else if ((USB_PCDC_SET_CONTROL_LINE_STATE == req) && is_out)
            {
                bool const prev_dtr = p_ctx->dtr_active;
                bool const prev_rts = p_ctx->rts_active;

                p_ctx->dtr_active = (0U != (p_info->setup.request_value & R_USB_CDC_CTRL_LINE_DTR_MASK));
                p_ctx->rts_active = (0U != (p_info->setup.request_value & R_USB_CDC_CTRL_LINE_RTS_MASK));

                (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_ACK);

                if (prev_dtr && (!p_ctx->dtr_active))
                {
                    r_usb_abort_tx(p_ctx);
                }
                else if (p_ctx->dtr_active)
                {
                    r_usb_try_start_tx(p_ctx);
                }

                if ((NULL != p_ctx->line_state_cb) &&
                    ((prev_dtr != p_ctx->dtr_active) || (prev_rts != p_ctx->rts_active)))
                {
                    p_ctx->line_state_cb(p_ctx->port_id, p_ctx->dtr_active, p_ctx->rts_active);
                }
            }
            else if ((USB_PCDC_SET_SEND_BREAK == req) && is_out)
            {
                (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_ACK);
            }
            else
            {
                (void) R_USB_PeriControlStatusSet(p_ctx->p_ctrl, USB_SETUP_STATUS_STALL);
            }
            break;
        }

        case USB_STATUS_REQUEST_COMPLETE:
        {
            if (p_ctx->pending_set_line_coding)
            {
                p_ctx->pending_set_line_coding = false;

                if (NULL != p_ctx->line_coding_cb)
                {
                    r_usb_cdc_line_coding_t coding;
                    r_usb_decode_line_coding(p_ctx->p_line_coding_buf, &coding);
                    p_ctx->line_coding_cb(p_ctx->port_id, &coding);
                }
            }
            break;
        }

        case USB_STATUS_SUSPEND:
        {
            p_ctx->suspended               = true;
            p_ctx->rx_armed                = false;
            p_ctx->tx_busy                 = false;
            p_ctx->tx_wdg_armed            = false;
            p_ctx->tx_in_flight            = 0U;
            p_ctx->pending_set_line_coding = false;
            break;
        }

        case USB_STATUS_RESUME:
        {
            p_ctx->suspended = false;
            if (p_ctx->configured)
            {
                r_usb_arm_read(p_ctx);
                r_usb_try_start_tx(p_ctx);
            }
            break;
        }

        case USB_STATUS_DETACH:
        case USB_STATUS_DEFAULT:
        {
            bool const was_dtr = p_ctx->dtr_active;
            bool const was_rts = p_ctx->rts_active;

            p_ctx->configured              = false;
            p_ctx->suspended               = false;
            p_ctx->dtr_active              = false;
            p_ctx->rts_active              = false;
            p_ctx->rx_armed                = false;
            p_ctx->rx_tail                 = p_ctx->rx_head; /* previous session's RX must not leak over */
            p_ctx->tx_busy                 = false;
            p_ctx->tx_wdg_armed            = false;
            p_ctx->tx_in_flight            = 0U;
            p_ctx->pending_set_line_coding = false;
            p_ctx->tx_tail                 = p_ctx->tx_head;

            if ((NULL != p_ctx->line_state_cb) && (was_dtr || was_rts))
            {
                p_ctx->line_state_cb(p_ctx->port_id, false, false);
            }
            break;
        }

        default:
        {
            break;
        }
    }
}

static void r_usb_drain_events(void)
{
    usb_event_info_t event_info;
    usb_status_t     event = USB_STATUS_NONE;

    memset(&event_info, 0, sizeof(event_info));

    while (FSP_SUCCESS == R_USB_EventGet(&event_info, &event))
    {
        if (USB_STATUS_NONE == event)
        {
            break;
        }

        r_usb_handle_event(&event_info, event);
        memset(&event_info, 0, sizeof(event_info));
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_USB_CDC)
 **********************************************************************************************************************/
