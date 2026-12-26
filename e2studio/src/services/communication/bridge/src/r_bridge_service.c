/*******************************************************************************************************************//**
 * @file r_bridge_service.c
 * @brief Implementation of the R_BRIDGE_SVC industrial USB CDC <-> RS485 converter service.
 *
 * @req RBRIDGE-CR-006, RBRIDGE-CR-007, RBRIDGE-CR-008, RBRIDGE-CR-009, RBRIDGE-CR-010, RBRIDGE-CR-011,
 *      RBRIDGE-CR-012, RBRIDGE-CR-013, RBRIDGE-CR-014, RBRIDGE-CR-015, RBRIDGE-CR-016, RBRIDGE-CR-017,
 *      RBRIDGE-CR-018, RBRIDGE-CR-019
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_bridge_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef void (*r_bridge_svc_break_cb_t)(r_usb_cdc_port_t port, uint16_t duration_ms);

typedef struct st_r_bridge_svc_rt
{
    bool                  opened;
    bool                  enabled;
    bool                  rs485_owned;
    bool                  usb_owned;
    r_bridge_svc_cfg_t    cfg;
    uint32_t              now_ms;
    bool                  pending_break;
    uint16_t              pending_break_ms;
    uint32_t              rs485_to_usb_bytes;
    uint32_t              usb_to_rs485_bytes;
    uint32_t              dropped_rs485_bytes;
    uint32_t              line_format_sync_count;
    uint32_t              line_format_reject_count;
    uint32_t              break_forward_count;
    uint32_t              rs485_tx_err_count;
} r_bridge_svc_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static bool      r_bridge_svc_dir_is_valid(r_bridge_svc_dir_t dir);
static bool      r_bridge_svc_convert_line_coding(r_usb_cdc_line_coding_t const * const p_usb,
                                                  r_rs485_line_format_t * const p_rs485);
static fsp_err_t R_USB_CDC_RegisterBreakCallback(r_usb_cdc_port_t port, r_bridge_svc_break_cb_t p_cb);
static fsp_err_t r_bridge_svc_claim_port(r_usb_cdc_port_t port);
static void      r_bridge_svc_release_port(r_usb_cdc_port_t port);
static void      r_bridge_svc_on_line_coding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t const * const p_coding);
static void      r_bridge_svc_on_line_state(r_usb_cdc_port_t port, bool dtr, bool rts);
static void      r_bridge_svc_on_break(r_usb_cdc_port_t port, uint16_t duration_ms);
static void      r_bridge_svc_pump_rs485_to_usb(void);
static void      r_bridge_svc_pump_usb_to_rs485(void);
static uint32_t  r_bridge_svc_sat_add(uint32_t value, uint32_t increment);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_bridge_svc_rt_t g_r_bridge_svc = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_BRIDGE_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_BRIDGE_SVC, opens/reuses R_RS485 & R_USB_CDC, and claims 1 USB port cleanly.
 * @req RBRIDGE-CR-008, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_Init(r_bridge_svc_cfg_t const * const p_cfg)
{
    fsp_err_t          err;
    r_bridge_svc_cfg_t eff_cfg;

    if (g_r_bridge_svc.opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.usb_port                  = R_BRIDGE_SVC_DEFAULT_USB_PORT;
        eff_cfg.direction                 = R_BRIDGE_SVC_DEFAULT_DIRECTION;
        eff_cfg.enabled_on_init           = R_BRIDGE_SVC_DEFAULT_ENABLED_ON_INIT;
        eff_cfg.sync_line_format          = R_BRIDGE_SVC_DEFAULT_SYNC_LINE_FORMAT;
        eff_cfg.forward_break             = R_BRIDGE_SVC_DEFAULT_FORWARD_BREAK;
        eff_cfg.drop_rx_when_disconnected = R_BRIDGE_SVC_DEFAULT_DROP_WHEN_DISCONN;
    }
    else
    {
        if ((p_cfg->usb_port >= R_USB_CDC_PORT_COUNT) || (!r_bridge_svc_dir_is_valid(p_cfg->direction)))
        {
            return FSP_ERR_INVALID_ARGUMENT;
        }
        eff_cfg = *p_cfg;
    }

    memset(&g_r_bridge_svc, 0, sizeof(g_r_bridge_svc));
    g_r_bridge_svc.cfg = eff_cfg;

    /* [RBRIDGE-CR-008] Open R_RS485 (supports pre-opened driver). */
    err = R_RS485_Init();
    if (FSP_SUCCESS == err)
    {
        g_r_bridge_svc.rs485_owned = true;
    }
    else if (FSP_ERR_ALREADY_OPEN != err)
    {
        return err;
    }

    /* [RBRIDGE-CR-008] Open R_USB_CDC (supports pre-opened driver when R_USB_SVC runs on other port). */
    err = R_USB_CDC_Init();
    if (FSP_SUCCESS == err)
    {
        g_r_bridge_svc.usb_owned = true;
    }
    else if (FSP_ERR_ALREADY_OPEN != err)
    {
        if (g_r_bridge_svc.rs485_owned)
        {
            (void) R_RS485_Close();
            g_r_bridge_svc.rs485_owned = false;
        }
        return err;
    }

    /* [RBRIDGE-CR-008] Claim selected USB port exclusively for bridge without disturbing the other port. */
    err = r_bridge_svc_claim_port(eff_cfg.usb_port);
    if (FSP_SUCCESS != err)
    {
        if (g_r_bridge_svc.usb_owned)
        {
            (void) R_USB_CDC_Close();
            g_r_bridge_svc.usb_owned = false;
        }
        if (g_r_bridge_svc.rs485_owned)
        {
            (void) R_RS485_Close();
            g_r_bridge_svc.rs485_owned = false;
        }
        return err;
    }

    g_r_bridge_svc.enabled = eff_cfg.enabled_on_init;
    g_r_bridge_svc.opened  = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Releases the claimed USB port (restoring CLI_LINE if R_USB_SVC is open) and closes owned drivers.
 * @req RBRIDGE-CR-008
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_Close(void)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    r_bridge_svc_release_port(g_r_bridge_svc.cfg.usb_port);

    if (g_r_bridge_svc.usb_owned)
    {
        (void) R_USB_CDC_Close();
        g_r_bridge_svc.usb_owned = false;
    }

    if (g_r_bridge_svc.rs485_owned)
    {
        (void) R_RS485_Close();
        g_r_bridge_svc.rs485_owned = false;
    }

    memset(&g_r_bridge_svc, 0, sizeof(g_r_bridge_svc));

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_BRIDGE_SVC is initialized.
 * @req RBRIDGE-CR-008
 **********************************************************************************************************************/
bool R_BRIDGE_SVC_IsReady(void)
{
    return g_r_bridge_svc.opened;
}

/*******************************************************************************************************************//**
 * @brief Periodic non-blocking bridge pump: polls transports, forwards breaks, and transfers data with backpressure.
 * @req RBRIDGE-CR-009, RBRIDGE-CR-010, RBRIDGE-CR-011, RBRIDGE-CR-015, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_Process(uint32_t elapsed_ms)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RBRIDGE-CR-009] Advance monotonic clock and service both underlying drivers. */
    g_r_bridge_svc.now_ms += elapsed_ms;
    R_USB_CDC_Poll(g_r_bridge_svc.now_ms);
    R_RS485_Poll(g_r_bridge_svc.now_ms);

    if (!g_r_bridge_svc.enabled)
    {
        return FSP_SUCCESS;
    }

    /* [RBRIDGE-CR-015] Execute deferred host break once RS485 TX is idle. */
    if (g_r_bridge_svc.pending_break && (!R_RS485_IsTxBusy()))
    {
        uint16_t const brk_ms = g_r_bridge_svc.pending_break_ms;
        g_r_bridge_svc.pending_break = false;

        if (FSP_SUCCESS == R_RS485_SendBreak(brk_ms))
        {
            g_r_bridge_svc.break_forward_count = r_bridge_svc_sat_add(g_r_bridge_svc.break_forward_count, 1U);
        }
    }

    /* [RBRIDGE-CR-009] Forward RS485 -> USB when direction allows. */
    if ((R_BRIDGE_SVC_DIR_RS485_TO_USB_ONLY == g_r_bridge_svc.cfg.direction) ||
        (R_BRIDGE_SVC_DIR_BIDIRECTIONAL == g_r_bridge_svc.cfg.direction))
    {
        r_bridge_svc_pump_rs485_to_usb();
    }

    /* [RBRIDGE-CR-010] Forward USB -> RS485 when direction allows. */
    if ((R_BRIDGE_SVC_DIR_USB_TO_RS485_ONLY == g_r_bridge_svc.cfg.direction) ||
        (R_BRIDGE_SVC_DIR_BIDIRECTIONAL == g_r_bridge_svc.cfg.direction))
    {
        r_bridge_svc_pump_usb_to_rs485();
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Enables or pauses bridge data forwarding at runtime without closing underlying drivers.
 * @req RBRIDGE-CR-012
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SetEnabled(bool enabled)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (enabled && (!g_r_bridge_svc.enabled))
    {
        /* Flush stale buffered data before resuming pass-through. */
        R_RS485_FlushRx();
        R_USB_CDC_FlushRx(g_r_bridge_svc.cfg.usb_port);
    }

    g_r_bridge_svc.enabled = enabled;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true if bridge data forwarding is actively enabled.
 * @req RBRIDGE-CR-012
 **********************************************************************************************************************/
bool R_BRIDGE_SVC_IsEnabled(void)
{
    return g_r_bridge_svc.opened && g_r_bridge_svc.enabled;
}

/*******************************************************************************************************************//**
 * @brief Hot-swaps the bridge between USBFS (COM0) and USBHS (COM1), releasing the previous port cleanly.
 * @req RBRIDGE-CR-012, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SetPort(r_usb_cdc_port_t new_port)
{
    fsp_err_t        err;
    r_usb_cdc_port_t old_port;

    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (new_port >= R_USB_CDC_PORT_COUNT)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (new_port == g_r_bridge_svc.cfg.usb_port)
    {
        return FSP_SUCCESS;
    }

    old_port = g_r_bridge_svc.cfg.usb_port;
    r_bridge_svc_release_port(old_port);

    err = r_bridge_svc_claim_port(new_port);
    if (FSP_SUCCESS != err)
    {
        (void) r_bridge_svc_claim_port(old_port);
        return err;
    }

    g_r_bridge_svc.cfg.usb_port = new_port;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns the currently bound USB CDC port.
 * @req RBRIDGE-CR-012
 **********************************************************************************************************************/
r_usb_cdc_port_t R_BRIDGE_SVC_GetPort(void)
{
    return g_r_bridge_svc.cfg.usb_port;
}

/*******************************************************************************************************************//**
 * @brief Changes forwarding direction (1-way sniffer, 1-way injector, or 2-way converter) at runtime.
 * @req RBRIDGE-CR-013, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SetDirection(r_bridge_svc_dir_t direction)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (!r_bridge_svc_dir_is_valid(direction))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_bridge_svc.cfg.direction = direction;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Enables or disables automatic USB SET_LINE_CODING -> RS485 line-format synchronization.
 * @req RBRIDGE-CR-014
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SetLineFormatSync(bool enable)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    g_r_bridge_svc.cfg.sync_line_format = enable;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Configures whether incoming RS485 bytes are discarded when USB host is not ready.
 * @req RBRIDGE-CR-011
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SetDropWhenDisconnected(bool enable)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    g_r_bridge_svc.cfg.drop_rx_when_disconnected = enable;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Manually applies a specific RS485 baud/data/parity/stop format through the bridge service.
 * @req RBRIDGE-CR-014, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_ApplyLineFormat(r_rs485_line_format_t const * const p_format)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_RS485_SetLineFormat(p_format);
}

/*******************************************************************************************************************//**
 * @brief Issues an RS485 line-break pulse (or defers it cleanly if TX is currently busy).
 * @req RBRIDGE-CR-015
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_SendBreak(uint16_t duration_ms)
{
    fsp_err_t err;

    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == duration_ms)
    {
        return FSP_SUCCESS;
    }

    err = R_RS485_SendBreak(duration_ms);
    if (FSP_SUCCESS == err)
    {
        g_r_bridge_svc.break_forward_count = r_bridge_svc_sat_add(g_r_bridge_svc.break_forward_count, 1U);
    }
    else if (FSP_ERR_IN_USE == err)
    {
        g_r_bridge_svc.pending_break    = true;
        g_r_bridge_svc.pending_break_ms = duration_ms;
        err                             = FSP_SUCCESS;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Flushes TX and RX buffers on both the bound USB port and RS485 driver.
 * @req RBRIDGE-CR-016
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_Flush(void)
{
    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    R_RS485_FlushTx();
    R_RS485_FlushRx();
    R_USB_CDC_FlushTx(g_r_bridge_svc.cfg.usb_port);
    R_USB_CDC_FlushRx(g_r_bridge_svc.cfg.usb_port);
    g_r_bridge_svc.pending_break = false;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Captures a complete combined diagnostic & health snapshot across Bridge, RS485, and bound USB port.
 * @req RBRIDGE-CR-017, RBRIDGE-CR-019
 **********************************************************************************************************************/
fsp_err_t R_BRIDGE_SVC_GetStatus(r_bridge_svc_status_t * const p_status)
{
    r_usb_cdc_port_t port;

    if (!g_r_bridge_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_status)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    port = g_r_bridge_svc.cfg.usb_port;
    memset(p_status, 0, sizeof(*p_status));

    p_status->initialized              = g_r_bridge_svc.opened;
    p_status->enabled                  = g_r_bridge_svc.enabled;
    p_status->usb_port                 = port;
    p_status->direction                = g_r_bridge_svc.cfg.direction;
    p_status->usb_configured           = R_USB_CDC_IsConfigured(port);
    p_status->usb_ready                = R_USB_CDC_IsReady(port);
    p_status->dtr                      = R_USB_CDC_IsDtrActive(port);
    p_status->rts                      = R_USB_CDC_IsRtsActive(port);
    p_status->rs485_to_usb_bytes       = g_r_bridge_svc.rs485_to_usb_bytes;
    p_status->usb_to_rs485_bytes       = g_r_bridge_svc.usb_to_rs485_bytes;
    p_status->dropped_rs485_bytes      = g_r_bridge_svc.dropped_rs485_bytes;
    p_status->line_format_sync_count   = g_r_bridge_svc.line_format_sync_count;
    p_status->line_format_reject_count = g_r_bridge_svc.line_format_reject_count;
    p_status->break_forward_count      = g_r_bridge_svc.break_forward_count;
    p_status->rs485_tx_err_count       = g_r_bridge_svc.rs485_tx_err_count;

    (void) R_RS485_GetLineFormat(&p_status->active_format);
    (void) R_RS485_GetStats(&p_status->rs485_stats);
    (void) R_USB_CDC_GetStats(port, &p_status->usb_stats);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Resets bridge, RS485, and bound USB port diagnostic counters cleanly.
 * @req RBRIDGE-CR-018
 **********************************************************************************************************************/
void R_BRIDGE_SVC_ResetStats(void)
{
    if (!g_r_bridge_svc.opened)
    {
        return;
    }

    g_r_bridge_svc.rs485_to_usb_bytes       = 0U;
    g_r_bridge_svc.usb_to_rs485_bytes       = 0U;
    g_r_bridge_svc.dropped_rs485_bytes      = 0U;
    g_r_bridge_svc.line_format_sync_count   = 0U;
    g_r_bridge_svc.line_format_reject_count = 0U;
    g_r_bridge_svc.break_forward_count      = 0U;
    g_r_bridge_svc.rs485_tx_err_count       = 0U;

    R_RS485_ResetStats();
    R_USB_CDC_ResetStats(g_r_bridge_svc.cfg.usb_port);
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static bool r_bridge_svc_dir_is_valid(r_bridge_svc_dir_t dir)
{
    return ((R_BRIDGE_SVC_DIR_RS485_TO_USB_ONLY == dir) ||
            (R_BRIDGE_SVC_DIR_USB_TO_RS485_ONLY == dir) ||
            (R_BRIDGE_SVC_DIR_BIDIRECTIONAL == dir));
}

/**
 * @brief Translates USB CDC-ACM line coding into RA6M5 SCI UART line format (rejects unsupported 5/6-bit, 1.5-stop, Mark/Space).
 * @req RBRIDGE-CR-014
 */
static bool r_bridge_svc_convert_line_coding(r_usb_cdc_line_coding_t const * const p_usb,
                                             r_rs485_line_format_t * const p_rs485)
{
    if ((NULL == p_usb) || (NULL == p_rs485))
    {
        return false;
    }

    if ((p_usb->baud_rate < R_RS485_MIN_BAUDRATE) || (p_usb->baud_rate > R_RS485_MAX_BAUDRATE))
    {
        return false;
    }

    p_rs485->baudrate = p_usb->baud_rate;

    switch (p_usb->data_bits)
    {
        case 7U: p_rs485->data_bits = R_RS485_DATA_BITS_7; break;
        case 8U: p_rs485->data_bits = R_RS485_DATA_BITS_8; break;
        default: return false;
    }

    switch (p_usb->parity)
    {
        case 0U: p_rs485->parity = R_RS485_PARITY_NONE; break;
        case 1U: p_rs485->parity = R_RS485_PARITY_ODD;  break;
        case 2U: p_rs485->parity = R_RS485_PARITY_EVEN; break;
        default: return false; /* Mark/Space parity unsupported by RA6M5 SCI hardware. */
    }

    switch (p_usb->stop_bits)
    {
        case 0U: p_rs485->stop_bits = R_RS485_STOP_BITS_1; break;
        case 2U: p_rs485->stop_bits = R_RS485_STOP_BITS_2; break;
        default: return false; /* 1.5 stop bits unsupported by RA6M5 SCI hardware. */
    }

    return true;
}

static fsp_err_t R_USB_CDC_RegisterBreakCallback(r_usb_cdc_port_t port, r_bridge_svc_break_cb_t p_cb)
{
    (void) port;
    (void) p_cb;

    /* OPEN-002 fix (2026-12-24): the RA6M5 USBFS/USBHS CDC driver has no break-condition source, so accept
     * the registration and never fire it. Returning FSP_ERR_UNSUPPORTED here made every bridge port claim
     * fail and roll back; RS485 break forwarding is silently absent instead (documented limitation). */
    return FSP_SUCCESS;
}

static fsp_err_t r_bridge_svc_claim_port(r_usb_cdc_port_t port)
{
    fsp_err_t err;

    /* Coordinate with R_USB_SVC if active so it leaves this port's RX ring untouched. */
    if (R_USB_SVC_IsReady())
    {
        err = R_USB_SVC_SetPortMode(port, R_USB_SVC_PORT_MODE_EXTERNAL_RAW);
        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    err = R_USB_CDC_RegisterCallbacks(port, r_bridge_svc_on_line_coding, r_bridge_svc_on_line_state);
    if (FSP_SUCCESS != err)
    {
        if (R_USB_SVC_IsReady())
        {
            (void) R_USB_SVC_SetPortMode(port, R_USB_SVC_PORT_MODE_CLI_LINE);
        }
        return err;
    }

    err = R_USB_CDC_RegisterBreakCallback(port, r_bridge_svc_on_break);
    if (FSP_SUCCESS != err)
    {
        (void) R_USB_CDC_RegisterCallbacks(port, NULL, NULL);
        if (R_USB_SVC_IsReady())
        {
            (void) R_USB_SVC_SetPortMode(port, R_USB_SVC_PORT_MODE_CLI_LINE);
        }
        return err;
    }

    return FSP_SUCCESS;
}

static void r_bridge_svc_release_port(r_usb_cdc_port_t port)
{
    (void) R_USB_CDC_RegisterBreakCallback(port, NULL);
    (void) R_USB_CDC_RegisterCallbacks(port, NULL, NULL);

    if (R_USB_SVC_IsReady())
    {
        (void) R_USB_SVC_SetPortMode(port, R_USB_SVC_PORT_MODE_CLI_LINE);
    }
}

static void r_bridge_svc_on_line_coding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t const * const p_coding)
{
    r_rs485_line_format_t rs_fmt;

    if ((!g_r_bridge_svc.opened) ||
        (port != g_r_bridge_svc.cfg.usb_port) ||
        (!g_r_bridge_svc.cfg.sync_line_format))
    {
        return;
    }

    if (!r_bridge_svc_convert_line_coding(p_coding, &rs_fmt))
    {
        g_r_bridge_svc.line_format_reject_count =
            r_bridge_svc_sat_add(g_r_bridge_svc.line_format_reject_count, 1U);
        return;
    }

    if (FSP_SUCCESS == R_RS485_SetLineFormat(&rs_fmt))
    {
        g_r_bridge_svc.line_format_sync_count =
            r_bridge_svc_sat_add(g_r_bridge_svc.line_format_sync_count, 1U);
    }
    else
    {
        g_r_bridge_svc.line_format_reject_count =
            r_bridge_svc_sat_add(g_r_bridge_svc.line_format_reject_count, 1U);
    }
}

static void r_bridge_svc_on_line_state(r_usb_cdc_port_t port, bool dtr, bool rts)
{
    (void) rts;

    if ((!g_r_bridge_svc.opened) || (port != g_r_bridge_svc.cfg.usb_port))
    {
        return;
    }

    if (!dtr)
    {
        R_RS485_FlushRx();
        R_USB_CDC_FlushRx(port);
    }
}

static void r_bridge_svc_on_break(r_usb_cdc_port_t port, uint16_t duration_ms)
{
    if ((!g_r_bridge_svc.opened) ||
        (port != g_r_bridge_svc.cfg.usb_port) ||
        (!g_r_bridge_svc.cfg.forward_break) ||
        (0U == duration_ms))
    {
        return;
    }

    g_r_bridge_svc.pending_break    = true;
    g_r_bridge_svc.pending_break_ms = duration_ms;
}

static void r_bridge_svc_pump_rs485_to_usb(void)
{
    uint8_t          buf[R_BRIDGE_SVC_CHUNK_SIZE];
    r_usb_cdc_port_t port = g_r_bridge_svc.cfg.usb_port;
    uint32_t         rs485_avail;
    uint32_t         usb_free;
    uint32_t         to_read;
    uint32_t         got;
    uint32_t         sent;

    /* [RBRIDGE-CR-011] Disconnect policy: optionally discard RS485 RX to prevent false ring overflow. */
    if (!R_USB_CDC_IsReady(port))
    {
        if (g_r_bridge_svc.cfg.drop_rx_when_disconnected)
        {
            while (0U != (got = R_RS485_Read(buf, (uint32_t) sizeof(buf))))
            {
                g_r_bridge_svc.dropped_rs485_bytes =
                    r_bridge_svc_sat_add(g_r_bridge_svc.dropped_rs485_bytes, got);
            }
        }
        return;
    }

    while (true)
    {
        rs485_avail = R_RS485_Available();
        usb_free    = R_USB_CDC_TxFreeSpace(port);

        if ((0U == rs485_avail) || (0U == usb_free))
        {
            break;
        }

        to_read = rs485_avail;
        if (to_read > usb_free)
        {
            to_read = usb_free;
        }
        if (to_read > (uint32_t) sizeof(buf))
        {
            to_read = (uint32_t) sizeof(buf);
        }

        got = R_RS485_Read(buf, to_read);
        if (0U == got)
        {
            break;
        }

        sent = R_USB_CDC_WriteAsync(port, buf, got);
        g_r_bridge_svc.rs485_to_usb_bytes = r_bridge_svc_sat_add(g_r_bridge_svc.rs485_to_usb_bytes, sent);
    }
}

static void r_bridge_svc_pump_usb_to_rs485(void)
{
    uint8_t          buf[R_BRIDGE_SVC_CHUNK_SIZE];
    r_usb_cdc_port_t port = g_r_bridge_svc.cfg.usb_port;
    uint32_t         usb_avail;
    uint32_t         rs485_free;
    uint32_t         to_read;
    uint32_t         got;

    while (true)
    {
        usb_avail  = R_USB_CDC_Available(port);
        rs485_free = R_RS485_TxFreeSpace();

        if ((0U == usb_avail) || (0U == rs485_free))
        {
            break;
        }

        to_read = usb_avail;
        if (to_read > rs485_free)
        {
            to_read = rs485_free;
        }
        if (to_read > (uint32_t) sizeof(buf))
        {
            to_read = (uint32_t) sizeof(buf);
        }

        got = R_USB_CDC_Read(port, buf, to_read);
        if (0U == got)
        {
            break;
        }

        if (FSP_SUCCESS == R_RS485_WriteAsync(buf, got))
        {
            g_r_bridge_svc.usb_to_rs485_bytes = r_bridge_svc_sat_add(g_r_bridge_svc.usb_to_rs485_bytes, got);
        }
        else
        {
            g_r_bridge_svc.rs485_tx_err_count = r_bridge_svc_sat_add(g_r_bridge_svc.rs485_tx_err_count, 1U);
            break;
        }
    }
}

static uint32_t r_bridge_svc_sat_add(uint32_t value, uint32_t increment)
{
    return (increment > (UINT32_MAX - value)) ? UINT32_MAX : (value + increment);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_BRIDGE_SVC)
 **********************************************************************************************************************/
