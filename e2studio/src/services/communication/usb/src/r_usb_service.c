/*******************************************************************************************************************//**
 * @file r_usb_service.c
 * @brief Implementation of the R_USB_SVC Dual-Port USB CDC line & stream service layer.
 *
 * @req RUSB-CR-019, RUSB-CR-020, RUSB-CR-021, RUSB-CR-022, RUSB-CR-023, RUSB-CR-024, RUSB-CR-025
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_usb_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
/** Raw-byte tap ring depth per port: captures every RX byte seen by line polling for R_USB_SVC_ReadRaw(). */
#define R_USB_SVC_RAW_TAP_SIZE    (256U)

typedef struct st_r_usb_svc_port_rt
{
    bool                   prev_ready;
    r_usb_svc_port_mode_t  mode; /**< CLI_LINE = SVC owns RX (line assembly); EXTERNAL_RAW = bridge owns RX ring. */
    uint32_t               pending_events;
    char     line_buf[R_USB_SVC_MAX_LINE_LEN];
    uint16_t line_len;
    bool     line_truncated;
    /* GENIE/binary raw tap (D1-PROTO-004): bytes are pushed in r_usb_svc_poll_line() before CR/LF
     * filtering so STX/ETX binary frames survive line assembly; drained by R_USB_SVC_ReadRaw().
     * When full, the oldest byte is overwritten so the newest frame tail (ETX) is preserved. */
    uint8_t  raw_buf[R_USB_SVC_RAW_TAP_SIZE];
    uint8_t  raw_head; /**< Next write index. */
    uint8_t  raw_tail; /**< Next read index. */
    uint16_t raw_len;  /**< Bytes currently stored. */
} r_usb_svc_port_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void r_usb_svc_line_coding_cb(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t const * const p_coding);
static void r_usb_svc_line_state_cb(r_usb_cdc_port_t port, bool dtr, bool rts);
static void r_usb_svc_reset_all(void);
static bool r_usb_svc_poll_line(r_usb_cdc_port_t port, r_usb_svc_port_event_t * const p_evt);
static void r_usb_svc_tap_push(r_usb_svc_port_rt_t * const p_rt, uint8_t byte);
static uint32_t r_usb_svc_tap_pop(r_usb_svc_port_rt_t * const p_rt, uint8_t * const p_buf, uint32_t max_len);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static bool                g_r_usb_svc_opened = false;
static uint32_t            g_r_usb_svc_now_ms = 0U;
static r_usb_svc_port_rt_t g_r_usb_svc_ports[R_USB_CDC_PORT_COUNT];

/*******************************************************************************************************************//**
 * @addtogroup R_USB_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_USB_SVC, opens R_USB_CDC, and installs dual-port line-coding & line-state callbacks.
 * @req RUSB-CR-021, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_Init(void)
{
    fsp_err_t err;
    uint32_t  index;

    if (g_r_usb_svc_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    r_usb_svc_reset_all();

    err = R_USB_CDC_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        err = R_USB_CDC_RegisterCallbacks((r_usb_cdc_port_t) index,
                                          r_usb_svc_line_coding_cb,
                                          r_usb_svc_line_state_cb);
        if (FSP_SUCCESS != err)
        {
            (void) R_USB_CDC_Close();
            return err;
        }
    }

    g_r_usb_svc_now_ms = 0U;
    g_r_usb_svc_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Unregisters service callbacks and closes R_USB_CDC.
 * @req RUSB-CR-021
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_Close(void)
{
    fsp_err_t err;
    uint32_t  index;

    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        (void) R_USB_CDC_RegisterCallbacks((r_usb_cdc_port_t) index, NULL, NULL);
    }

    err                = R_USB_CDC_Close();
    g_r_usb_svc_opened = false;
    g_r_usb_svc_now_ms = 0U;
    r_usb_svc_reset_all();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_USB_SVC is initialized.
 * @req RUSB-CR-021
 **********************************************************************************************************************/
bool R_USB_SVC_IsReady(void)
{
    return g_r_usb_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Returns true if the given USB CDC port is open and ready for transfer.
 * @req RUSB-CR-021
 **********************************************************************************************************************/
bool R_USB_SVC_IsPortReady(r_usb_cdc_port_t port)
{
    return g_r_usb_svc_opened && R_USB_CDC_IsReady(port);
}

/*******************************************************************************************************************//**
 * @brief Sets the per-port ownership mode (CLI line assembly vs external raw owner, e.g. R_BRIDGE_SVC).
 * @req RBRIDGE-CR-005, OPEN-002
 *
 * @details In EXTERNAL_RAW mode R_USB_SVC_Process() leaves the port RX ring completely untouched (no line
 *          assembly, no raw tap) so the claiming service reads R_USB_CDC_Read() itself. Switching mode drops
 *          any partial line/tap state so the new owner starts from a clean stream. The mode survives
 *          disconnect/reconnect and is reset to CLI_LINE only by R_USB_SVC_Close()/Init.
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_SetPortMode(r_usb_cdc_port_t port, r_usb_svc_port_mode_t mode)
{
    r_usb_svc_port_rt_t * p_rt;

    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((port >= R_USB_CDC_PORT_COUNT) || (mode > R_USB_SVC_PORT_MODE_EXTERNAL_RAW))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    p_rt = &g_r_usb_svc_ports[port];
    if (mode != p_rt->mode)
    {
        p_rt->mode             = mode;
        p_rt->line_len         = 0U;
        p_rt->line_truncated   = false;
        p_rt->raw_head         = 0U;
        p_rt->raw_tail         = 0U;
        p_rt->raw_len          = 0U;
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Gets the current per-port ownership mode.
 * @req RBRIDGE-CR-005, OPEN-002
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_GetPortMode(r_usb_cdc_port_t port, r_usb_svc_port_mode_t * const p_mode)
{
    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((port >= R_USB_CDC_PORT_COUNT) || (NULL == p_mode))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_mode = g_r_usb_svc_ports[port].mode;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Pumps R_USB_CDC_Poll(), detects per-port connection/line-coding edges, and assembles CR/LF lines.
 * @req RUSB-CR-022, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_Process(uint32_t elapsed_ms,
                            r_usb_svc_port_event_t p_port_events[R_USB_CDC_PORT_COUNT])
{
    uint32_t index;

    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_port_events))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RUSB-CR-022] Advance monotonic ms clock and dispatch unified dual-port USB event queue. */
    g_r_usb_svc_now_ms += elapsed_ms;
    R_USB_CDC_Poll(g_r_usb_svc_now_ms);

    for (index = 0U; index < (uint32_t) R_USB_CDC_PORT_COUNT; index++)
    {
        r_usb_cdc_port_t const         port = (r_usb_cdc_port_t) index;
        r_usb_svc_port_rt_t * const    p_rt = &g_r_usb_svc_ports[index];
        r_usb_svc_port_event_t * const p_ev = &p_port_events[index];
        bool const                     now_ready = R_USB_CDC_IsReady(port);

        memset(p_ev, 0, sizeof(*p_ev));

        p_ev->ready  = now_ready;
        p_ev->dtr    = R_USB_CDC_IsDtrActive(port);
        p_ev->rts    = R_USB_CDC_IsRtsActive(port);
        p_ev->events = p_rt->pending_events;
        p_rt->pending_events = (uint32_t) R_USB_SVC_EVT_NONE;

        if (now_ready && (!p_rt->prev_ready))
        {
            p_ev->events |= (uint32_t) R_USB_SVC_EVT_CONNECTED;
        }
        else if ((!now_ready) && p_rt->prev_ready)
        {
            p_ev->events |= (uint32_t) R_USB_SVC_EVT_DISCONNECTED;
            p_rt->line_len       = 0U;
            p_rt->line_truncated = false;
            p_rt->raw_head       = 0U;
            p_rt->raw_tail       = 0U;
            p_rt->raw_len        = 0U;
        }

        p_rt->prev_ready = now_ready;
        (void) R_USB_CDC_GetLineCoding(port, &p_ev->line_coding);

        /* EXTERNAL_RAW ports belong to the claiming service (bridge): leave their RX ring untouched. */
        if (now_ready && (R_USB_SVC_PORT_MODE_CLI_LINE == p_rt->mode))
        {
            (void) r_usb_svc_poll_line(port, p_ev);
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Sends raw bytes non-blockingly on the specified USB CDC port.
 * @req RUSB-CR-023, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_SendRaw(r_usb_cdc_port_t port,
                            uint8_t const * const p_data,
                            uint32_t length,
                            uint32_t * const p_written)
{
    uint32_t written;

    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((port >= R_USB_CDC_PORT_COUNT) || (NULL == p_data) || (0U == length))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (!R_USB_CDC_IsReady(port))
    {
        if (NULL != p_written)
        {
            *p_written = 0U;
        }
        return FSP_ERR_NOT_OPEN;
    }

    written = R_USB_CDC_WriteAsync(port, p_data, length);
    if (NULL != p_written)
    {
        *p_written = written;
    }

    return (written == length) ? FSP_SUCCESS : FSP_ERR_OVERFLOW;
}

/*******************************************************************************************************************//**
 * @brief Sends a null-terminated ASCII string followed by "\r\n" atomically if TX space allows.
 * @req RUSB-CR-023, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_SendLine(r_usb_cdc_port_t port, char const * const p_line)
{
    static const uint8_t k_crlf[2] = { (uint8_t) '\r', (uint8_t) '\n' };
    size_t               len;

    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((port >= R_USB_CDC_PORT_COUNT) || (NULL == p_line))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (!R_USB_CDC_IsReady(port))
    {
        return FSP_ERR_NOT_OPEN;
    }

    len = strlen(p_line);
    if ((len + 2U) > R_USB_CDC_TxFreeSpace(port))
    {
        return FSP_ERR_OVERFLOW;
    }

    if (len > 0U)
    {
        (void) R_USB_CDC_WriteAsync(port, (uint8_t const *) p_line, (uint32_t) len);
    }

    (void) R_USB_CDC_WriteAsync(port, k_crlf, 2U);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Reads raw bytes captured by the per-port tap ring during R_USB_SVC_Process() line polling.
 * @req RUSB-CR-023, RUSB-CR-025
 *
 * @details Callers must run R_USB_SVC_Process() first (the GENIE dispatcher does exactly that): poll_line()
 *          drains the CDC RX ring into both the CR/LF line assembly and this raw tap, so binary STX/ETX
 *          frames reach here intact. Reading without polling returns 0 bytes. (D1-PROTO-004)
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_ReadRaw(r_usb_cdc_port_t port,
                            uint8_t * const p_buf,
                            uint32_t max_len,
                            uint32_t * const p_read)
{
    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((port >= R_USB_CDC_PORT_COUNT) || (NULL == p_buf) || (0U == max_len) || (NULL == p_read))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_read = r_usb_svc_tap_pop(&g_r_usb_svc_ports[port], p_buf, max_len);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Retrieves current CDC line coding for port through the service boundary.
 * @req RUSB-CR-024, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_GetLineCoding(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t * const p_coding)
{
    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_USB_CDC_GetLineCoding(port, p_coding);
}

/*******************************************************************************************************************//**
 * @brief Retrieves per-port USB statistics through the service boundary.
 * @req RUSB-CR-024, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_GetStats(r_usb_cdc_port_t port, r_usb_cdc_stats_t * const p_stats)
{
    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_USB_CDC_GetStats(port, p_stats);
}

/*******************************************************************************************************************//**
 * @brief Flushes TX/RX buffers and clears partial line buffer for port.
 * @req RUSB-CR-024, RUSB-CR-025
 **********************************************************************************************************************/
fsp_err_t R_USB_SVC_Flush(r_usb_cdc_port_t port)
{
    if (!g_r_usb_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (port >= R_USB_CDC_PORT_COUNT)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    R_USB_CDC_FlushTx(port);
    R_USB_CDC_FlushRx(port);
    g_r_usb_svc_ports[port].line_len       = 0U;
    g_r_usb_svc_ports[port].line_truncated = false;
    g_r_usb_svc_ports[port].raw_head       = 0U;
    g_r_usb_svc_ports[port].raw_tail       = 0U;
    g_r_usb_svc_ports[port].raw_len        = 0U;

    return FSP_SUCCESS;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_usb_svc_line_coding_cb(r_usb_cdc_port_t port, r_usb_cdc_line_coding_t const * const p_coding)
{
    (void) p_coding;

    if (port < R_USB_CDC_PORT_COUNT)
    {
        g_r_usb_svc_ports[port].pending_events |= (uint32_t) R_USB_SVC_EVT_LINE_CODING_CHANGED;
    }
}

static void r_usb_svc_line_state_cb(r_usb_cdc_port_t port, bool dtr, bool rts)
{
    (void) dtr;
    (void) rts;

    if (port < R_USB_CDC_PORT_COUNT)
    {
        g_r_usb_svc_ports[port].pending_events |= (uint32_t) R_USB_SVC_EVT_LINE_STATE_CHANGED;
    }
}

static void r_usb_svc_reset_all(void)
{
    memset(g_r_usb_svc_ports, 0, sizeof(g_r_usb_svc_ports));
}

static bool r_usb_svc_poll_line(r_usb_cdc_port_t port, r_usb_svc_port_event_t * const p_evt)
{
    r_usb_svc_port_rt_t * const p_rt = &g_r_usb_svc_ports[port];
    uint8_t                     ch   = 0U;

    while (1U == R_USB_CDC_Read(port, &ch, 1U))
    {
        r_usb_svc_tap_push(p_rt, ch);

        if (('\r' == (char) ch) || ('\n' == (char) ch))
        {
            if (p_rt->line_len > 0U)
            {
                memcpy(p_evt->line, p_rt->line_buf, p_rt->line_len);
                p_evt->line[p_rt->line_len] = '\0';
                p_evt->line_len             = p_rt->line_len;
                p_evt->line_truncated       = p_rt->line_truncated;
                p_evt->line_ready           = true;

                p_rt->line_len              = 0U;
                p_rt->line_truncated        = false;
                return true;
            }
        }
        else
        {
            if (p_rt->line_len < (R_USB_SVC_MAX_LINE_LEN - 1U))
            {
                p_rt->line_buf[p_rt->line_len] = (char) ch;
                p_rt->line_len++;
            }
            else
            {
                p_rt->line_truncated = true;
            }
        }
    }

    return false;
}

static void r_usb_svc_tap_push(r_usb_svc_port_rt_t * const p_rt, uint8_t byte)
{
    p_rt->raw_buf[p_rt->raw_head] = byte;
    p_rt->raw_head                = (uint8_t) (((uint32_t) p_rt->raw_head + 1U) % R_USB_SVC_RAW_TAP_SIZE);

    if (p_rt->raw_len < R_USB_SVC_RAW_TAP_SIZE)
    {
        p_rt->raw_len++;
    }
    else
    {
        /* Ring full: drop the oldest byte so the newest bytes (frame tail) survive. */
        p_rt->raw_tail = (uint8_t) (((uint32_t) p_rt->raw_tail + 1U) % R_USB_SVC_RAW_TAP_SIZE);
    }
}

static uint32_t r_usb_svc_tap_pop(r_usb_svc_port_rt_t * const p_rt, uint8_t * const p_buf, uint32_t max_len)
{
    uint32_t count = 0U;

    while ((count < max_len) && (p_rt->raw_len > 0U))
    {
        p_buf[count]   = p_rt->raw_buf[p_rt->raw_tail];
        p_rt->raw_tail = (uint8_t) (((uint32_t) p_rt->raw_tail + 1U) % R_USB_SVC_RAW_TAP_SIZE);
        p_rt->raw_len--;
        count++;
    }

    return count;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_USB_SVC)
 **********************************************************************************************************************/
