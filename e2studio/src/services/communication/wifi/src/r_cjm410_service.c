/*******************************************************************************************************************//**
 * @file r_cjm410_service.c
 * @brief Implementation of the R_CJM410_SVC RA6M5 FSP UART transport adapter & Wi-Fi service layer.
 *
 * @req RCJM410-CR-017, RCJM410-CR-018, RCJM410-CR-019, RCJM410-CR-020, RCJM410-CR-021, RCJM410-CR-022,
 *      RCJM410-CR-023, RCJM410-CR-024
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_sci_uart.h"
#if (1U == R_CJM410_SVC_USE_HW_RESET)
#include "r_ioport.h"
#endif
#include "r_cjm410_service.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_cjm410_svc_port
{
    volatile bool            opened;
    volatile bool            initializing; /**< True while R_CJM410_SVC_Init() is still inside cjm410_init(). */
    volatile uint8_t         rx_ring[R_CJM410_SVC_RX_RING_SIZE];
    volatile uint16_t        rx_head;
    volatile uint16_t        rx_tail;
    volatile uint8_t         rx_isr_byte;
    char                     line_buf[R_CJM410_SVC_LINE_BUF_SIZE];
    uint16_t                 line_len;
    bool                     line_truncated;
    r_cjm410_svc_idle_hook_t idle_hook;
    cjm410_t                 driver;
} r_cjm410_svc_port_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void            r_cjm410_svc_arm_read_unlocked(void);
static void            r_cjm410_svc_push_rx_byte_isr(uint8_t byte);
static int32_t         r_cjm410_svc_transport_write(void * p_context,
                                                    uint8_t const * p_data,
                                                    size_t length,
                                                    uint32_t timeout_ms);
static size_t          r_cjm410_svc_transport_read(void * p_context, uint8_t * p_data, size_t capacity);
static void            r_cjm410_svc_transport_delay_ms(void * p_context, uint32_t delay_ms);
#if (1U == R_CJM410_SVC_USE_HW_RESET)
static cjm410_status_t r_cjm410_svc_transport_reset(void * p_context, bool asserted);
#endif
static void            r_cjm410_svc_record_status(cjm410_status_t status);

/***********************************************************************************************************************
 * Global & private variables
 **********************************************************************************************************************/
static r_cjm410_svc_port_t g_r_cjm410_svc_port;
r_cjm410_svc_diag_t        g_r_cjm410_svc_diag;

/*******************************************************************************************************************//**
 * @addtogroup R_CJM410_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes RA6M5 FSP SCI UART, arms RX reception, and initializes portable cjm410_t (with Close rollback).
 * @req RCJM410-CR-019, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_Init(r_cjm410_svc_idle_hook_t idle_hook)
{
    cjm410_transport_t transport;
    cjm410_status_t    status;
    fsp_err_t          err;

    if (g_r_cjm410_svc_port.opened || g_r_cjm410_svc_port.initializing)
    {
        return CJM410_STATUS_BUSY;
    }

    memset(&g_r_cjm410_svc_port, 0, sizeof(g_r_cjm410_svc_port));
    memset(&g_r_cjm410_svc_diag, 0, sizeof(g_r_cjm410_svc_diag));

    g_r_cjm410_svc_port.initializing   = true;
    g_r_cjm410_svc_port.idle_hook      = idle_hook;
    g_r_cjm410_svc_diag.uart_tx_done   = true;
    g_r_cjm410_svc_diag.uart_open_err  = FSP_SUCCESS;
    g_r_cjm410_svc_diag.uart_read_err  = FSP_SUCCESS;
    g_r_cjm410_svc_diag.uart_write_err = FSP_SUCCESS;

    err = R_SCI_UART_Open(&R_CJM410_SVC_UART_CTRL, &R_CJM410_SVC_UART_CFG);
    g_r_cjm410_svc_diag.uart_open_err = err;
    if (FSP_SUCCESS != err)
    {
        g_r_cjm410_svc_port.initializing = false;
        r_cjm410_svc_record_status(CJM410_STATUS_IO_ERROR);
        return CJM410_STATUS_IO_ERROR;
    }

    g_r_cjm410_svc_port.opened = true;
    r_cjm410_svc_arm_read_unlocked();
    if (!g_r_cjm410_svc_diag.uart_rx_started)
    {
        (void) R_SCI_UART_Close(&R_CJM410_SVC_UART_CTRL);
        g_r_cjm410_svc_port.opened       = false;
        g_r_cjm410_svc_port.initializing = false;
        r_cjm410_svc_record_status(CJM410_STATUS_IO_ERROR);
        return CJM410_STATUS_IO_ERROR;
    }

    memset(&transport, 0, sizeof(transport));
    transport.p_context = NULL;
    transport.write     = r_cjm410_svc_transport_write;
    transport.read      = r_cjm410_svc_transport_read;
    transport.delay_ms  = r_cjm410_svc_transport_delay_ms;
#if (1U == R_CJM410_SVC_USE_HW_RESET)
    transport.reset     = r_cjm410_svc_transport_reset;
#endif

    status = cjm410_init(&g_r_cjm410_svc_port.driver, &transport, NULL);
    g_r_cjm410_svc_port.initializing = false;
    if (CJM410_STATUS_OK != status)
    {
        (void) R_SCI_UART_Close(&R_CJM410_SVC_UART_CTRL);
        g_r_cjm410_svc_port.opened = false;
    }

    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief De-initializes cjm410_t, closes FSP SCI UART, and clears ring/line buffers.
 * @req RCJM410-CR-019
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_Close(void)
{
    cjm410_status_t status;

    if (g_r_cjm410_svc_port.initializing)
    {
        return CJM410_STATUS_BUSY;
    }

    if (!g_r_cjm410_svc_port.opened)
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_deinit(&g_r_cjm410_svc_port.driver);
    if (CJM410_STATUS_BUSY == status)
    {
        /* Foreground AT command still active: keep driver/UART intact so the caller can retry later. */
        return status;
    }

    (void) R_SCI_UART_Close(&R_CJM410_SVC_UART_CTRL);
    memset(&g_r_cjm410_svc_port, 0, sizeof(g_r_cjm410_svc_port));
    g_r_cjm410_svc_diag.uart_rx_started = false;
    g_r_cjm410_svc_diag.uart_tx_done    = true;

    return (CJM410_STATUS_OK == status) ? CJM410_STATUS_OK : status;
}

/*******************************************************************************************************************//**
 * @brief Returns true when the CJM410 service is initialized and the driver is ready.
 **********************************************************************************************************************/

bool R_CJM410_SVC_IsReady(void)
{
    return (!g_r_cjm410_svc_port.initializing) &&
           g_r_cjm410_svc_port.opened &&
           g_r_cjm410_svc_port.driver.initialized;
}

/*******************************************************************************************************************//**
 * @brief Returns true while the module is in transparent data mode.
 **********************************************************************************************************************/

bool R_CJM410_SVC_IsTransparent(void)
{
    return R_CJM410_SVC_IsReady() && g_r_cjm410_svc_port.driver.transparent_mode;
}

/*******************************************************************************************************************//**
 * @brief Returns the CJM410 driver handle owned by the service.
 **********************************************************************************************************************/

cjm410_t * R_CJM410_SVC_GetDriver(void)
{
    return ((!g_r_cjm410_svc_port.initializing) && g_r_cjm410_svc_port.opened)
               ? &g_r_cjm410_svc_port.driver : NULL;
}

/*******************************************************************************************************************//**
 * @brief Probes CJM410 at 115200 bps (handling +++ escape) and optionally extracts clean firmware version text.
 * @req RCJM410-CR-020, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_Probe(char * const p_version, size_t version_cap)
{
    char            raw_resp[128];
    cjm410_status_t status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    if ((NULL == p_version) && (0U != version_cap))
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    status = cjm410_auto_probe(&g_r_cjm410_svc_port.driver, raw_resp, sizeof(raw_resp));
    if ((CJM410_STATUS_OK == status) && (NULL != p_version) && (version_cap > 0U))
    {
        status = cjm410_response_payload_get(raw_resp, p_version, version_cap);
    }

    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Provisions CJM410 as WPA2 SoftAP + TCP Server (default CJN-WiFi / port 5000) and optionally enters ATO=.
 * @req RCJM410-CR-020, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_StartSoftApTcpServer(char const * const p_ssid,
                                                  char const * const p_passphrase,
                                                  uint16_t tcp_port,
                                                  bool enter_transparent)
{
    char const * const eff_ssid = ((NULL == p_ssid) || ('\0' == p_ssid[0]))
                                      ? R_CJM410_SVC_DEFAULT_AP_SSID : p_ssid;
    char const * const eff_pass = ((NULL == p_passphrase) || ('\0' == p_passphrase[0]))
                                      ? R_CJM410_SVC_DEFAULT_AP_PASS : p_passphrase;
    uint16_t const     eff_port = (0U == tcp_port) ? R_CJM410_SVC_DEFAULT_TCP_PORT : tcp_port;
    cjm410_status_t    status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_auto_probe(&g_r_cjm410_svc_port.driver, NULL, 0U);
    if (CJM410_STATUS_OK == status)
    {
        status = cjm410_configure_soft_ap(&g_r_cjm410_svc_port.driver,
                                          eff_ssid,
                                          R_CJM410_SVC_DEFAULT_AP_CHANNEL,
                                          false,
                                          CJM410_SECURITY_WPA2,
                                          CJM410_CIPHER_CCMP,
                                          eff_pass,
                                          R_CJM410_SVC_DEFAULT_AP_MAX_STA);
    }
    if (CJM410_STATUS_OK == status)
    {
        status = cjm410_set_socket_protocol(&g_r_cjm410_svc_port.driver, CJM410_SOCKET_TCP);
    }
    if (CJM410_STATUS_OK == status)
    {
        status = cjm410_set_tcp_server(&g_r_cjm410_svc_port.driver, eff_port);
    }
    if (CJM410_STATUS_OK == status)
    {
        status = cjm410_apply(&g_r_cjm410_svc_port.driver);
    }
    if ((CJM410_STATUS_OK == status) && enter_transparent)
    {
        status = cjm410_enter_transparent_mode(&g_r_cjm410_svc_port.driver);
    }

    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Connects CJM410 in Station mode to an upstream Wi-Fi AP (NONE / WPA / WPA2).
 * @req RCJM410-CR-020, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_ConnectStation(char const * const p_ssid,
                                            cjm410_security_t security,
                                            cjm410_cipher_t cipher,
                                            char const * const p_passphrase,
                                            char * const p_link_resp,
                                            size_t resp_cap)
{
    cjm410_status_t status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_auto_probe(&g_r_cjm410_svc_port.driver, NULL, 0U);
    if (CJM410_STATUS_OK == status)
    {
        status = cjm410_connect_station(&g_r_cjm410_svc_port.driver,
                                        p_ssid,
                                        security,
                                        cipher,
                                        p_passphrase,
                                        p_link_resp,
                                        resp_cap);
    }

    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Puts the module into AT command mode through the service.
 **********************************************************************************************************************/

cjm410_status_t R_CJM410_SVC_EnterCommandMode(void)
{
    cjm410_status_t status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_enter_command_mode(&g_r_cjm410_svc_port.driver);
    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Puts the module into transparent data mode through the service.
 **********************************************************************************************************************/

cjm410_status_t R_CJM410_SVC_EnterTransparentMode(void)
{
    cjm410_status_t status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_enter_transparent_mode(&g_r_cjm410_svc_port.driver);
    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Transmits raw payload bytes over the active transparent socket.
 * @req RCJM410-CR-021, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_SendTransparent(uint8_t const * const p_data,
                                             size_t length,
                                             uint32_t timeout_ms)
{
    uint32_t const  eff_to = (0U == timeout_ms) ? R_CJM410_SVC_TX_TIMEOUT_MS : timeout_ms;
    cjm410_status_t status;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    status = cjm410_transparent_write(&g_r_cjm410_svc_port.driver, p_data, length, eff_to);
    r_cjm410_svc_record_status(status);
    return status;
}

/*******************************************************************************************************************//**
 * @brief Transmits a null-terminated ASCII line followed by "\r\n" over the transparent socket.
 * @req RCJM410-CR-021, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_SendTransparentLine(char const * const p_line, uint32_t timeout_ms)
{
    static const uint8_t k_crlf[2] = { (uint8_t) '\r', (uint8_t) '\n' };
    cjm410_status_t      status    = CJM410_STATUS_OK;
    size_t               len;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    if (NULL == p_line)
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    len = strlen(p_line);
    if (len > 0U)
    {
        status = R_CJM410_SVC_SendTransparent((uint8_t const *) p_line, len, timeout_ms);
    }

    if (CJM410_STATUS_OK == status)
    {
        status = R_CJM410_SVC_SendTransparent(k_crlf, sizeof(k_crlf), timeout_ms);
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Non-blockingly drains UART RX ring into a CR/LF-delimited line in transparent mode.
 * @req RCJM410-CR-021, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_PollLine(bool * const p_line_ready, r_cjm410_svc_line_t * const p_line)
{
    uint8_t ch = 0U;

    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    if ((NULL == p_line_ready) || (NULL == p_line))
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    *p_line_ready = false;

    if (!g_r_cjm410_svc_port.driver.transparent_mode)
    {
        return CJM410_STATUS_NOT_READY;
    }

    while (1U == r_cjm410_svc_transport_read(NULL, &ch, 1U))
    {
        if ('\r' == (char) ch)
        {
            continue;
        }

        if ('\n' == (char) ch)
        {
            if ((g_r_cjm410_svc_port.line_len > 0U) || g_r_cjm410_svc_port.line_truncated)
            {
                memcpy(p_line->text, g_r_cjm410_svc_port.line_buf, g_r_cjm410_svc_port.line_len);
                p_line->text[g_r_cjm410_svc_port.line_len] = '\0';
                p_line->length                             = g_r_cjm410_svc_port.line_len;
                p_line->truncated                          = g_r_cjm410_svc_port.line_truncated;
                *p_line_ready                              = true;

                g_r_cjm410_svc_port.line_len               = 0U;
                g_r_cjm410_svc_port.line_truncated         = false;
                return CJM410_STATUS_OK;
            }
        }
        else if (g_r_cjm410_svc_port.line_len < (R_CJM410_SVC_LINE_BUF_SIZE - 1U))
        {
            g_r_cjm410_svc_port.line_buf[g_r_cjm410_svc_port.line_len] = (char) ch;
            g_r_cjm410_svc_port.line_len++;
        }
        else
        {
            g_r_cjm410_svc_port.line_truncated = true;
        }
    }

    return CJM410_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Reads raw binary bytes non-blockingly from the CJM410 RX ring buffer.
 * @req RCJM410-CR-021, RCJM410-CR-024
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_ReadRaw(uint8_t * const p_buf, size_t max_len, size_t * const p_read)
{
    if (!R_CJM410_SVC_IsReady())
    {
        return CJM410_STATUS_NOT_READY;
    }

    if ((NULL == p_buf) || (0U == max_len) || (NULL == p_read))
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    *p_read = r_cjm410_svc_transport_read(NULL, p_buf, max_len);
    return CJM410_STATUS_OK;
}

void R_CJM410_SVC_FlushRx(void)
{
    if (!g_r_cjm410_svc_port.opened)
    {
        return;
    }

    g_r_cjm410_svc_port.rx_tail        = g_r_cjm410_svc_port.rx_head;
    g_r_cjm410_svc_port.line_len       = 0U;
    g_r_cjm410_svc_port.line_truncated = false;
}

/*******************************************************************************************************************//**
 * @brief Copies a thread-safe snapshot of UART & driver diagnostics into *p_diag.
 * @req RCJM410-CR-023
 **********************************************************************************************************************/
cjm410_status_t R_CJM410_SVC_GetDiag(r_cjm410_svc_diag_t * const p_diag)
{
    if (!g_r_cjm410_svc_port.opened)
    {
        return CJM410_STATUS_NOT_READY;
    }

    if (NULL == p_diag)
    {
        return CJM410_STATUS_INVALID_ARG;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    *p_diag = g_r_cjm410_svc_diag;
    FSP_CRITICAL_SECTION_EXIT;

    return CJM410_STATUS_OK;
}

void R_CJM410_SVC_ResetDiag(void)
{
    if (!g_r_cjm410_svc_port.opened)
    {
        return;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    g_r_cjm410_svc_diag.rx_byte_count     = 0U;
    g_r_cjm410_svc_diag.rx_overflow_count = 0U;
    g_r_cjm410_svc_diag.uart_error_count  = 0U;
    FSP_CRITICAL_SECTION_EXIT;
}

/*******************************************************************************************************************//**
 * @brief FSP SCI UART interrupt callback (configured in FSP Configurator as: wifi_cjm410_uart_callback).
 *
 * @details
 * Handles TX completion, 1-byte RX_COMPLETE (re-arming immediately), RX_CHAR fallback when reception is unarmed,
 * and UART error counting while guarding against uninitialized interrupts.
 *
 * @req RCJM410-CR-022
 **********************************************************************************************************************/
void wifi_cjm410_uart_callback(uart_callback_args_t * p_args)
{
    if ((NULL == p_args) || (!g_r_cjm410_svc_port.opened))
    {
        return;
    }

    g_r_cjm410_svc_diag.uart_last_event = (uint32_t) p_args->event;

    switch (p_args->event)
    {
        case UART_EVENT_TX_COMPLETE:
        {
            g_r_cjm410_svc_diag.uart_tx_done = true;
            break;
        }

        case UART_EVENT_RX_COMPLETE:
        {
            g_r_cjm410_svc_diag.uart_rx_started = false;
            r_cjm410_svc_push_rx_byte_isr(g_r_cjm410_svc_port.rx_isr_byte);
            r_cjm410_svc_arm_read_unlocked();
            break;
        }

        case UART_EVENT_RX_CHAR:
        {
            /* [RCJM410-CR-022] Capture fallback byte if RX_COMPLETE transfer was not armed. */
            r_cjm410_svc_push_rx_byte_isr((uint8_t) p_args->data);
            break;
        }

        case UART_EVENT_ERR_PARITY:
        case UART_EVENT_ERR_FRAMING:
        case UART_EVENT_ERR_OVERFLOW:
        case UART_EVENT_BREAK_DETECT:
        {
            g_r_cjm410_svc_diag.uart_error_count++;
            break;
        }

        default:
        {
            break;
        }
    }
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static void r_cjm410_svc_arm_read_unlocked(void)
{
    /* rx_isr_byte is volatile (ISR-written); the FSP API takes a plain buffer pointer for this 1-byte arm. */
    fsp_err_t const err = R_SCI_UART_Read(&R_CJM410_SVC_UART_CTRL, (uint8_t *) &g_r_cjm410_svc_port.rx_isr_byte, 1U);

    g_r_cjm410_svc_diag.uart_read_err   = err;
    g_r_cjm410_svc_diag.uart_rx_started = (FSP_SUCCESS == err);
}

static void r_cjm410_svc_push_rx_byte_isr(uint8_t byte)
{
    uint16_t const next_head = (uint16_t) ((g_r_cjm410_svc_port.rx_head + 1U) % R_CJM410_SVC_RX_RING_SIZE);

    if (next_head != g_r_cjm410_svc_port.rx_tail)
    {
        g_r_cjm410_svc_port.rx_ring[g_r_cjm410_svc_port.rx_head] = byte;
        g_r_cjm410_svc_port.rx_head                              = next_head;
        g_r_cjm410_svc_diag.rx_byte_count++;
    }
    else
    {
        g_r_cjm410_svc_diag.rx_overflow_count++;
    }
}

/*
 * Transport write callback: queues bytes with FSP SCI UART and waits for the TX-COMPLETE ISR flag.
 * Returns 0 on success, -1 on any failure (invalid argument, FSP write error, or timeout after aborting TX);
 * the portable CJM410 driver only distinguishes zero from non-zero.
 *
 * timeout_ms is counted in 10 x 100 us polling steps. Time spent inside idle_hook() or the FSP write call is
 * not measured because this adapter has no tick source, so the effective wall time can exceed timeout_ms.
 * timeout_ms == 0 performs a single non-blocking completion check before aborting.
 */
static int32_t r_cjm410_svc_transport_write(void * p_context,
                                            uint8_t const * p_data,
                                            size_t length,
                                            uint32_t timeout_ms)
{
    fsp_err_t err;
    uint32_t  budget;

    (void) p_context;

    if ((NULL == p_data) || (0U == length))
    {
        return -1;
    }

    budget = (timeout_ms > (UINT32_MAX / 10U)) ? UINT32_MAX : (timeout_ms * 10U);

    g_r_cjm410_svc_diag.uart_tx_done = false;
    err = R_SCI_UART_Write(&R_CJM410_SVC_UART_CTRL, p_data, (uint32_t) length);
    g_r_cjm410_svc_diag.uart_write_err = err;
    if (FSP_SUCCESS != err)
    {
        g_r_cjm410_svc_diag.uart_tx_done = true;
        return -1;
    }

    while (!g_r_cjm410_svc_diag.uart_tx_done)
    {
        if ((!g_r_cjm410_svc_port.initializing) && (NULL != g_r_cjm410_svc_port.idle_hook))
        {
            g_r_cjm410_svc_port.idle_hook();
        }

        if (g_r_cjm410_svc_diag.uart_tx_done)
        {
            break;
        }

        if (0U == budget)
        {
            (void) R_SCI_UART_Abort(&R_CJM410_SVC_UART_CTRL, UART_DIR_TX);
            g_r_cjm410_svc_diag.uart_tx_done = true;
            return -1;
        }

        R_BSP_SoftwareDelay(100U, BSP_DELAY_UNITS_MICROSECONDS);
        budget--;
    }

    return 0;
}

static size_t r_cjm410_svc_transport_read(void * p_context, uint8_t * p_data, size_t capacity)
{
    size_t count = 0U;

    (void) p_context;

    if ((NULL == p_data) || (0U == capacity))
    {
        return 0U;
    }

    /* Re-arm RX if a previous transient error left reception stopped. */
    if (!g_r_cjm410_svc_diag.uart_rx_started)
    {
        FSP_CRITICAL_SECTION_DEFINE;
        FSP_CRITICAL_SECTION_ENTER;
        if (!g_r_cjm410_svc_diag.uart_rx_started)
        {
            r_cjm410_svc_arm_read_unlocked();
        }
        FSP_CRITICAL_SECTION_EXIT;
    }

    while ((count < capacity) && (g_r_cjm410_svc_port.rx_tail != g_r_cjm410_svc_port.rx_head))
    {
        p_data[count]               = g_r_cjm410_svc_port.rx_ring[g_r_cjm410_svc_port.rx_tail];
        g_r_cjm410_svc_port.rx_tail = (uint16_t) ((g_r_cjm410_svc_port.rx_tail + 1U) % R_CJM410_SVC_RX_RING_SIZE);
        count++;
    }

    return count;
}

/* Blocking delay callback: keeps the application idle hook serviced once per millisecond while the driver
 * waits out module boot/guard intervals. The MCU has no other work it can safely interleave here without
 * re-entering the CJM410 command engine, so a busy-wait with hook callbacks is intentional. */
static void r_cjm410_svc_transport_delay_ms(void * p_context, uint32_t delay_ms)
{
    uint32_t ms;

    (void) p_context;

    for (ms = 0U; ms < delay_ms; ms++)
    {
        if ((!g_r_cjm410_svc_port.initializing) && (NULL != g_r_cjm410_svc_port.idle_hook))
        {
            g_r_cjm410_svc_port.idle_hook();
        }
        R_BSP_SoftwareDelay(1U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

#if (1U == R_CJM410_SVC_USE_HW_RESET)
static cjm410_status_t r_cjm410_svc_transport_reset(void * p_context, bool asserted)
{
    bsp_io_level_t const lvl = asserted ? R_CJM410_SVC_RESET_ASSERT_LVL : R_CJM410_SVC_RESET_RELEASE_LVL;

    (void) p_context;

    return (FSP_SUCCESS == R_IOPORT_PinWrite(&g_ioport_ctrl, R_CJM410_SVC_RESET_PIN, lvl))
               ? CJM410_STATUS_OK : CJM410_STATUS_IO_ERROR;
}
#endif

static void r_cjm410_svc_record_status(cjm410_status_t status)
{
    g_r_cjm410_svc_diag.last_driver_status = status;
    g_r_cjm410_svc_diag.last_at_error      = cjm410_last_at_error_get(&g_r_cjm410_svc_port.driver);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_CJM410_SVC)
 **********************************************************************************************************************/
