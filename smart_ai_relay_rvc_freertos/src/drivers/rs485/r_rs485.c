/*******************************************************************************************************************//**
 * @file r_rs485.c
 * @brief Implementation of the R_RS485 non-blocking half-duplex RS485 IP driver over FSP r_sci_uart & r_ioport.
 *
 * @req RRS485-CR-004, RRS485-CR-005, RRS485-CR-006, RRS485-CR-007, RRS485-CR-008, RRS485-CR-009, RRS485-CR-010,
 *      RRS485-CR-011, RRS485-CR-012, RRS485-CR-013, RRS485-CR-014, RRS485-CR-015, RRS485-CR-016, RRS485-CR-017
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <string.h>
#include "r_ioport.h"
#include "r_sci_uart.h"
#include "r_rs485.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
/** [RRS485-CR-007] Worst-case UART frame bits (1 start + 8 data + 1 parity + 2 stop). */
#define R_RS485_BITS_PER_BYTE_MAX       (12U)

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void      r_rs485_set_direction_tx(void);
static void      r_rs485_set_direction_rx(void);
static uint32_t  r_rs485_rx_used(void);
static uint32_t  r_rs485_tx_used_unlocked(void);
static uint32_t  r_rs485_calc_tx_timeout_ms(uint16_t chunk_len, uint32_t baud_rate);
static fsp_err_t r_rs485_kick_next_tx_unlocked(void);
static void      r_rs485_try_apply_pending_baud(void);

void rs485_uart_callback(uart_callback_args_t * p_args);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static volatile uint8_t  g_r_rs485_rx_buf[R_RS485_RX_BUFFER_SIZE];
static volatile uint16_t g_r_rs485_rx_head = 0U;
static volatile uint16_t g_r_rs485_rx_tail = 0U;

static uint8_t           g_r_rs485_tx_buf[R_RS485_TX_BUFFER_SIZE];
static volatile uint16_t g_r_rs485_tx_head      = 0U;
static volatile uint16_t g_r_rs485_tx_tail      = 0U;
static volatile uint16_t g_r_rs485_tx_in_flight = 0U;

static volatile bool     g_r_rs485_tx_busy       = false;
/* Monotonic count of TX failures/aborts so a blocking waiter detects only errors that occur during its own
 * wait instead of racing on a shared boolean cleared by other callers. */
static volatile uint32_t g_r_rs485_tx_error_count = 0U;
static volatile bool     g_r_rs485_tx_wdg_armed  = false;
static volatile uint32_t g_r_rs485_tx_start_ms   = 0U;
static volatile uint32_t g_r_rs485_tx_timeout_ms = R_RS485_TX_WATCHDOG_MARGIN_MS;

static bool              g_r_rs485_baud_pending     = false;
static baud_setting_t    g_r_rs485_pending_baud_cfg;
static uint32_t          g_r_rs485_pending_baud_val = 0U;

static r_rs485_stats_t   g_r_rs485_stats;
static r_rs485_line_format_t g_r_rs485_line_format;
static bool              g_r_rs485_initialized = false;

/* Persistent UART configuration passed to FSP: r_sci_uart keeps the p_cfg pointer (p_ctrl->p_cfg),
 * so the configuration must outlive R_SCI_UART_Open() and every later FSP call. */
static uart_cfg_t        g_r_rs485_runtime_cfg;

/*******************************************************************************************************************//**
 * @addtogroup R_RS485
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the RS485 half-duplex driver, sets DE/RE to RX idle, and opens FSP SCI UART.
 *
 * @req RRS485-CR-004, RRS485-CR-005
 *
 * @retval FSP_SUCCESS          RS485 driver opened cleanly.
 * @retval FSP_ERR_ALREADY_OPEN Driver is already initialized.
 * @return Any FSP error code returned by R_SCI_UART_Open().
 **********************************************************************************************************************/
fsp_err_t R_RS485_Init(void)
{
    fsp_err_t err;

    /* [RRS485-CR-004] Guard against double initialization. */
    if (g_r_rs485_initialized)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RRS485-CR-005] Place bus transceiver into safe RX state before opening UART. */
    r_rs485_set_direction_rx();

    g_r_rs485_rx_head          = 0U;
    g_r_rs485_rx_tail          = 0U;
    g_r_rs485_tx_head          = 0U;
    g_r_rs485_tx_tail          = 0U;
    g_r_rs485_tx_in_flight     = 0U;
    g_r_rs485_tx_busy          = false;
    g_r_rs485_tx_error_count   = 0U;
    g_r_rs485_tx_wdg_armed     = false;
    g_r_rs485_tx_start_ms      = 0U;
    g_r_rs485_tx_timeout_ms    = R_RS485_TX_WATCHDOG_MARGIN_MS;
    g_r_rs485_baud_pending     = false;
    g_r_rs485_pending_baud_val = 0U;
    memset(&g_r_rs485_stats, 0, sizeof(g_r_rs485_stats));
    g_r_rs485_stats.current_baudrate = R_RS485_DEFAULT_BAUDRATE;
    g_r_rs485_line_format.baudrate   = R_RS485_DEFAULT_BAUDRATE;
    g_r_rs485_line_format.data_bits  = R_RS485_DATA_BITS_8;
    g_r_rs485_line_format.parity     = R_RS485_PARITY_NONE;
    g_r_rs485_line_format.stop_bits  = R_RS485_STOP_BITS_1;

    g_r_rs485_runtime_cfg = R_RS485_UART_CFG;
    err = R_SCI_UART_Open(&R_RS485_UART_CTRL, &g_r_rs485_runtime_cfg);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_rs485_initialized = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Aborts active TX, returns transceiver to RX idle, and closes FSP SCI UART.
 * @req RRS485-CR-006
 **********************************************************************************************************************/
fsp_err_t R_RS485_Close(void)
{
    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    (void) R_RS485_AbortTx();
    r_rs485_set_direction_rx();
    g_r_rs485_baud_pending = false;
    g_r_rs485_initialized  = false;

    return R_SCI_UART_Close(&R_RS485_UART_CTRL);
}

/*******************************************************************************************************************//**
 * @brief Periodic non-blocking maintenance: dynamic TX watchdog recovery & deferred baudrate application.
 * @req RRS485-CR-007, RRS485-CR-008
 **********************************************************************************************************************/
void R_RS485_Poll(uint32_t now_ms)
{
    bool timed_out = false;

    if (!g_r_rs485_initialized)
    {
        return;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    if (g_r_rs485_tx_busy)
    {
        if (!g_r_rs485_tx_wdg_armed)
        {
            /* [RRS485-CR-007] Latch timestamp on first poll observing this chunk (prevents idle-gap false trips). */
            g_r_rs485_tx_start_ms  = now_ms;
            g_r_rs485_tx_wdg_armed = true;
        }
        else if ((uint32_t) (now_ms - g_r_rs485_tx_start_ms) >= g_r_rs485_tx_timeout_ms)
        {
            timed_out = true;
        }
    }

    FSP_CRITICAL_SECTION_EXIT;

    if (timed_out)
    {
        FSP_CRITICAL_SECTION_ENTER;
        g_r_rs485_stats.tx_timeout_count++;
        FSP_CRITICAL_SECTION_EXIT;

        (void) R_RS485_AbortTx();
    }

    /* [RRS485-CR-008] Apply any deferred runtime baudrate change once TX is idle. */
    r_rs485_try_apply_pending_baud();
}

/*******************************************************************************************************************//**
 * @brief Reconfigures UART baudrate at runtime (applies immediately if TX idle, otherwise defers safely).
 * @req RRS485-CR-008
 **********************************************************************************************************************/
fsp_err_t R_RS485_SetBaudRate(uint32_t baud_rate)
{
    baud_setting_t calc_setting;
    fsp_err_t      err;

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((baud_rate < R_RS485_MIN_BAUDRATE) || (baud_rate > R_RS485_MAX_BAUDRATE))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_SCI_UART_BaudCalculate(baud_rate, false, R_RS485_BAUD_ERROR_X1000, &calc_setting);
    if (FSP_SUCCESS != err)
    {
        /* Retry with bitrate modulation enabled for fractional divider ratios. */
        err = R_SCI_UART_BaudCalculate(baud_rate, true, R_RS485_BAUD_ERROR_X1000, &calc_setting);
        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    if (!g_r_rs485_tx_busy)
    {
        err = R_SCI_UART_BaudSet(&R_RS485_UART_CTRL, &calc_setting);
        if (FSP_SUCCESS == err)
        {
            g_r_rs485_stats.current_baudrate = baud_rate;
            g_r_rs485_baud_pending           = false;
        }
        else
        {
            g_r_rs485_stats.uart_error_count++;
        }
    }
    else
    {
        g_r_rs485_pending_baud_cfg = calc_setting;
        g_r_rs485_pending_baud_val = baud_rate;
        g_r_rs485_baud_pending     = true;
        err                        = FSP_SUCCESS;
    }

    FSP_CRITICAL_SECTION_EXIT;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Applies a full UART line format (baud + data bits + parity + stop bits).
 * @req RRS485-CR-008
 *
 * @details Frame-format changes (data bits/parity/stop) cannot be applied by the FSP SCI driver at runtime,
 * so they are applied by closing and reopening the UART with a persistent runtime copy of the generated
 * configuration (FSP stores the p_cfg pointer, so it must outlive the call; TX must be idle, otherwise
 * FSP_ERR_IN_USE). The active runtime baudrate is re-applied after reopening, then any requested baudrate
 * change is applied via R_RS485_SetBaudRate(). If reopening fails, the previous configuration and baudrate
 * are restored best-effort.
 **********************************************************************************************************************/
fsp_err_t R_RS485_SetLineFormat(r_rs485_line_format_t const * const p_format)
{
    uart_cfg_t prev_cfg;
    uart_cfg_t next_cfg;
    bool       fmt_changed;
    fsp_err_t  err;

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_format)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if ((p_format->baudrate < R_RS485_MIN_BAUDRATE) || (p_format->baudrate > R_RS485_MAX_BAUDRATE) ||
        ((R_RS485_DATA_BITS_7 != p_format->data_bits) && (R_RS485_DATA_BITS_8 != p_format->data_bits)) ||
        ((R_RS485_PARITY_NONE != p_format->parity) && (R_RS485_PARITY_ODD != p_format->parity) &&
         (R_RS485_PARITY_EVEN != p_format->parity)) ||
        ((R_RS485_STOP_BITS_1 != p_format->stop_bits) && (R_RS485_STOP_BITS_2 != p_format->stop_bits)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    fmt_changed = (g_r_rs485_line_format.data_bits != p_format->data_bits) ||
                  (g_r_rs485_line_format.parity != p_format->parity) ||
                  (g_r_rs485_line_format.stop_bits != p_format->stop_bits);

    if (fmt_changed)
    {
        if (g_r_rs485_tx_busy)
        {
            return FSP_ERR_IN_USE;
        }

        prev_cfg              = g_r_rs485_runtime_cfg;
        next_cfg              = prev_cfg;
        next_cfg.data_bits    = (R_RS485_DATA_BITS_7 == p_format->data_bits) ? UART_DATA_BITS_7 : UART_DATA_BITS_8;
        next_cfg.stop_bits    = (R_RS485_STOP_BITS_2 == p_format->stop_bits) ? UART_STOP_BITS_2 : UART_STOP_BITS_1;
        next_cfg.parity       = (R_RS485_PARITY_ODD == p_format->parity) ? UART_PARITY_ODD :
                                (R_RS485_PARITY_EVEN == p_format->parity) ? UART_PARITY_EVEN : UART_PARITY_OFF;

        err = R_SCI_UART_Close(&R_RS485_UART_CTRL);
        if (FSP_SUCCESS != err)
        {
            return err;
        }

        g_r_rs485_runtime_cfg = next_cfg;
        err = R_SCI_UART_Open(&R_RS485_UART_CTRL, &g_r_rs485_runtime_cfg);
        if (FSP_SUCCESS != err)
        {
            /* Restore the previous frame format and baudrate on the persistent configuration. */
            g_r_rs485_runtime_cfg = prev_cfg;
            (void) R_SCI_UART_Open(&R_RS485_UART_CTRL, &g_r_rs485_runtime_cfg);
            (void) R_RS485_SetBaudRate(g_r_rs485_stats.current_baudrate);
            return err;
        }

        /* Re-opening loaded the generated default baud setting; re-apply the active runtime baudrate. */
        err = R_RS485_SetBaudRate(g_r_rs485_stats.current_baudrate);
        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    if (p_format->baudrate != g_r_rs485_stats.current_baudrate)
    {
        err = R_RS485_SetBaudRate(p_format->baudrate);
        if (FSP_SUCCESS != err)
        {
            return err;
        }
    }

    g_r_rs485_line_format = *p_format;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns the line format most recently applied by R_RS485_SetLineFormat() (or the Init defaults).
 * @req RRS485-CR-008
 **********************************************************************************************************************/
fsp_err_t R_RS485_GetLineFormat(r_rs485_line_format_t * const p_format)
{
    if (NULL == p_format)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    *p_format = g_r_rs485_line_format;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Drives an RS485 break condition (TXD held LOW) for duration_ms, then restores UART pin muxing.
 * @req RRS485-CR-008
 *
 * @details FSP SCI UART exposes no break API, so the TXD pin is temporarily re-muxed to a GPIO output LOW
 * (with DE asserted) and restored to its peripheral function afterwards. Thread context only: this blocks
 * for the break duration. Returns FSP_ERR_IN_USE while a transmission is active so callers can defer it.
 **********************************************************************************************************************/
fsp_err_t R_RS485_SendBreak(uint16_t duration_ms)
{
    fsp_err_t err;

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == duration_ms)
    {
        return FSP_SUCCESS;
    }

    if (g_r_rs485_tx_busy)
    {
        return FSP_ERR_IN_USE;
    }

    r_rs485_set_direction_tx();

    err = R_IOPORT_PinCfg(&g_ioport_ctrl,
                          R_RS485_TXD_PIN,
                          (uint32_t) IOPORT_CFG_PORT_DIRECTION_OUTPUT | (uint32_t) IOPORT_CFG_PORT_OUTPUT_LOW);
    if (FSP_SUCCESS != err)
    {
        r_rs485_set_direction_rx();
        return err;
    }

    R_BSP_SoftwareDelay(duration_ms, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_IOPORT_PinCfg(&g_ioport_ctrl,
                          R_RS485_TXD_PIN,
                          (uint32_t) IOPORT_CFG_DRIVE_HIGH | (uint32_t) IOPORT_CFG_PERIPHERAL_PIN |
                          (uint32_t) R_RS485_TXD_PIN_MUX);
    r_rs485_set_direction_rx();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Atomically enqueues bytes into TX ring buffer and kicks UART transmission if idle.
 * @req RRS485-CR-009, RRS485-CR-010
 **********************************************************************************************************************/
fsp_err_t R_RS485_WriteAsync(uint8_t const * const p_data, uint32_t length)
{
    fsp_err_t err = FSP_SUCCESS;
    uint32_t  free_space;
    uint32_t  first_part;
    uint32_t  second_part;
    uint16_t  prev_head;

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_data) || (0U == length))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (length >= R_RS485_TX_BUFFER_SIZE)
    {
        return FSP_ERR_OVERFLOW;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    free_space = (R_RS485_TX_BUFFER_SIZE - 1U) - r_rs485_tx_used_unlocked();

    if (length > free_space)
    {
        FSP_CRITICAL_SECTION_EXIT;
        return FSP_ERR_OVERFLOW;
    }

    prev_head  = g_r_rs485_tx_head;
    first_part = R_RS485_TX_BUFFER_SIZE - prev_head;
    if (first_part > length)
    {
        first_part = length;
    }

    memcpy(&g_r_rs485_tx_buf[prev_head], p_data, first_part);
    second_part = length - first_part;

    if (second_part > 0U)
    {
        memcpy(&g_r_rs485_tx_buf[0], &p_data[first_part], second_part);
        g_r_rs485_tx_head = (uint16_t) second_part;
    }
    else
    {
        g_r_rs485_tx_head = (uint16_t) ((prev_head + first_part) % R_RS485_TX_BUFFER_SIZE);
    }

    if (!g_r_rs485_tx_busy)
    {
        err = r_rs485_kick_next_tx_unlocked();
        if (FSP_SUCCESS != err)
        {
            /* [RRS485-CR-010] Atomic TX rollback prevents orphaned bytes in ring buffer. */
            g_r_rs485_tx_head = prev_head;
        }
    }

    FSP_CRITICAL_SECTION_EXIT;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Enqueues data and optionally waits up to timeout_ms for TX completion while invoking idle_hook.
 * @req RRS485-CR-011
 **********************************************************************************************************************/
fsp_err_t R_RS485_WriteBlocking(uint8_t const * const p_data,
                                uint32_t length,
                                uint32_t timeout_ms,
                                r_rs485_idle_hook_t idle_hook)
{
    fsp_err_t err;
    uint32_t  elapsed_ms = 0U;
    uint32_t  sub_us     = 0U;
    uint32_t  error_count_before = g_r_rs485_tx_error_count;

    err = R_RS485_WriteAsync(p_data, length);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* timeout_ms == 0U: non-blocking enqueue only; caller owns completion polling via R_RS485_IsTxBusy(). */
    if (0U == timeout_ms)
    {
        return FSP_SUCCESS;
    }

    while (g_r_rs485_tx_busy)
    {
        if (NULL != idle_hook)
        {
            idle_hook();
        }

        if (!g_r_rs485_tx_busy)
        {
            break;
        }

        if (elapsed_ms >= timeout_ms)
        {
            FSP_CRITICAL_SECTION_DEFINE;
            FSP_CRITICAL_SECTION_ENTER;
            g_r_rs485_stats.tx_timeout_count++;
            FSP_CRITICAL_SECTION_EXIT;

            (void) R_RS485_AbortTx();
            return FSP_ERR_TIMEOUT;
        }

        R_BSP_SoftwareDelay(10U, BSP_DELAY_UNITS_MICROSECONDS);
        sub_us += 10U;
        if (sub_us >= 1000U)
        {
            sub_us -= 1000U;
            elapsed_ms++;
        }
    }

    /* A chunk aborted mid-transfer (watchdog/kick failure) must not be reported as success. */
    if (g_r_rs485_tx_error_count != error_count_before)
    {
        return FSP_ERR_ABORTED;
    }

    /* Apply any pending baudrate immediately once blocking TX completes. */
    r_rs485_try_apply_pending_baud();

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true if a TX transfer is currently active on the RS485 bus.
 * @req RRS485-CR-012
 **********************************************************************************************************************/
bool R_RS485_IsTxBusy(void)
{
    return g_r_rs485_initialized && g_r_rs485_tx_busy;
}

/*******************************************************************************************************************//**
 * @brief Returns available free byte capacity in the TX ring buffer.
 * @req RRS485-CR-012
 **********************************************************************************************************************/
uint32_t R_RS485_TxFreeSpace(void)
{
    uint32_t free_space;

    if (!g_r_rs485_initialized)
    {
        return 0U;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    free_space = (R_RS485_TX_BUFFER_SIZE - 1U) - r_rs485_tx_used_unlocked();
    FSP_CRITICAL_SECTION_EXIT;

    return free_space;
}

/*******************************************************************************************************************//**
 * @brief Aborts any active UART TX, flushes the entire TX ring buffer, and restores transceiver DE/RE to RX.
 * @req RRS485-CR-012
 *
 * @note This is a hard recovery (also used by the TX watchdog, R_RS485_WriteBlocking timeout, and
 *       R_RS485_FlushTx): queued-but-unsent bytes are discarded, not just the frame currently on the wire.
 **********************************************************************************************************************/
fsp_err_t R_RS485_AbortTx(void)
{
    fsp_err_t err = FSP_SUCCESS;

    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    if (g_r_rs485_tx_busy)
    {
        g_r_rs485_tx_error_count++;
        err = R_SCI_UART_Abort(&R_RS485_UART_CTRL, UART_DIR_TX);
    }

    g_r_rs485_tx_head      = 0U;
    g_r_rs485_tx_tail      = 0U;
    g_r_rs485_tx_in_flight = 0U;
    g_r_rs485_tx_busy      = false;
    g_r_rs485_tx_wdg_armed = false;
    r_rs485_set_direction_rx();

    FSP_CRITICAL_SECTION_EXIT;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns number of unread bytes waiting in the RX ring buffer.
 * @req RRS485-CR-013
 **********************************************************************************************************************/
uint32_t R_RS485_Available(void)
{
    if (!g_r_rs485_initialized)
    {
        return 0U;
    }

    return r_rs485_rx_used();
}

/*******************************************************************************************************************//**
 * @brief Returns free byte space remaining in the RX ring buffer.
 * @req RRS485-CR-013
 **********************************************************************************************************************/
uint32_t R_RS485_RxFreeSpace(void)
{
    if (!g_r_rs485_initialized)
    {
        return 0U;
    }

    return (R_RS485_RX_BUFFER_SIZE - 1U) - r_rs485_rx_used();
}

/*******************************************************************************************************************//**
 * @brief Reads up to max_len received bytes non-blockingly from the RX ring buffer.
 * @req RRS485-CR-013
 **********************************************************************************************************************/
uint32_t R_RS485_Read(uint8_t * const p_buf, uint32_t max_len)
{
    uint32_t count = 0U;

    if ((!g_r_rs485_initialized) || (NULL == p_buf) || (0U == max_len))
    {
        return 0U;
    }

    while ((count < max_len) && (g_r_rs485_rx_tail != g_r_rs485_rx_head))
    {
        p_buf[count]      = g_r_rs485_rx_buf[g_r_rs485_rx_tail];
        g_r_rs485_rx_tail = (uint16_t) ((g_r_rs485_rx_tail + 1U) % R_RS485_RX_BUFFER_SIZE);
        count++;
    }

    return count;
}

/*******************************************************************************************************************//**
 * @brief Discards all unread bytes in the RX ring buffer.
 * @req RRS485-CR-014
 **********************************************************************************************************************/
void R_RS485_FlushRx(void)
{
    if (!g_r_rs485_initialized)
    {
        return;
    }

    g_r_rs485_rx_tail = g_r_rs485_rx_head;
}

/*******************************************************************************************************************//**
 * @brief Aborts active transmission and clears the TX ring buffer.
 * @req RRS485-CR-014
 **********************************************************************************************************************/
void R_RS485_FlushTx(void)
{
    (void) R_RS485_AbortTx();
}

/*******************************************************************************************************************//**
 * @brief Copies a thread-safe snapshot of driver statistics into *p_stats.
 * @req RRS485-CR-015
 **********************************************************************************************************************/
fsp_err_t R_RS485_GetStats(r_rs485_stats_t * const p_stats)
{
    if (!g_r_rs485_initialized)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_stats)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    *p_stats = g_r_rs485_stats;
    FSP_CRITICAL_SECTION_EXIT;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Resets all diagnostic error and byte counters while preserving current_baudrate.
 * @req RRS485-CR-015
 **********************************************************************************************************************/
void R_RS485_ResetStats(void)
{
    uint32_t baud;

    if (!g_r_rs485_initialized)
    {
        return;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;
    baud = g_r_rs485_stats.current_baudrate;
    memset(&g_r_rs485_stats, 0, sizeof(g_r_rs485_stats));
    g_r_rs485_stats.current_baudrate = baud;
    FSP_CRITICAL_SECTION_EXIT;
}

/*******************************************************************************************************************//**
 * @brief FSP SCI UART callback (configured in FSP Configurator as: rs485_uart_callback).
 *
 * @details
 * - UART_EVENT_TX_COMPLETE (TEI): advances TX tail, kicks next contiguous chunk, or immediately drops DE/RE to RX.
 * - UART_EVENT_RX_CHAR: optionally suppresses self-echo while TX busy; pushes received byte into RX ring buffer.
 * - Error events: increments uart_error_count.
 *
 * @req RRS485-CR-016, RRS485-CR-017
 **********************************************************************************************************************/
void rs485_uart_callback(uart_callback_args_t * p_args)
{
    if ((NULL == p_args) || (!g_r_rs485_initialized))
    {
        return;
    }

    switch (p_args->event)
    {
        case UART_EVENT_TX_COMPLETE:
        {
            /* [RRS485-CR-016] Guard against spurious or post-abort TEI interrupts. */
            if (!g_r_rs485_tx_busy)
            {
                break;
            }

            uint16_t const sent = g_r_rs485_tx_in_flight;

            g_r_rs485_tx_tail      = (uint16_t) ((g_r_rs485_tx_tail + sent) % R_RS485_TX_BUFFER_SIZE);
            g_r_rs485_tx_in_flight = 0U;
            g_r_rs485_stats.tx_bytes += sent;

            /* Continue with next queued chunk or release DE immediately if queue is empty. */
            if (FSP_SUCCESS != r_rs485_kick_next_tx_unlocked())
            {
                g_r_rs485_tx_error_count++;
                g_r_rs485_tx_tail  = g_r_rs485_tx_head;
            }
            break;
        }

        case UART_EVENT_RX_CHAR:
        {
#if (1U == R_RS485_IGNORE_RX_WHILE_TX)
            /* [RRS485-CR-017] Suppress self-echo while driving bus. */
            if (g_r_rs485_tx_busy)
            {
                break;
            }
#endif
            uint16_t const next_head = (uint16_t) ((g_r_rs485_rx_head + 1U) % R_RS485_RX_BUFFER_SIZE);

            if (next_head != g_r_rs485_rx_tail)
            {
                g_r_rs485_rx_buf[g_r_rs485_rx_head] = (uint8_t) p_args->data;
                g_r_rs485_rx_head                   = next_head;
                g_r_rs485_stats.rx_bytes++;
            }
            else
            {
                g_r_rs485_stats.rx_overflow_count++;
            }
            break;
        }

        case UART_EVENT_ERR_PARITY:
        case UART_EVENT_ERR_FRAMING:
        case UART_EVENT_ERR_OVERFLOW:
        case UART_EVENT_BREAK_DETECT:
        {
            g_r_rs485_stats.uart_error_count++;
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

static void r_rs485_set_direction_tx(void)
{
#if (1U == R_RS485_USE_MANUAL_DE_PIN)
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_RS485_DE_PIN, R_RS485_DE_TX_LEVEL);
#if (R_RS485_DE_PRE_TX_US > 0U)
    R_BSP_SoftwareDelay(R_RS485_DE_PRE_TX_US, BSP_DELAY_UNITS_MICROSECONDS);
#endif
#endif
}

static void r_rs485_set_direction_rx(void)
{
#if (1U == R_RS485_USE_MANUAL_DE_PIN)
#if (R_RS485_DE_POST_TX_US > 0U)
    R_BSP_SoftwareDelay(R_RS485_DE_POST_TX_US, BSP_DELAY_UNITS_MICROSECONDS);
#endif
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_RS485_DE_PIN, R_RS485_DE_RX_LEVEL);
#endif
}

static uint32_t r_rs485_rx_used(void)
{
    uint16_t const head = g_r_rs485_rx_head;
    uint16_t const tail = g_r_rs485_rx_tail;

    if (head >= tail)
    {
        return (uint32_t) (head - tail);
    }

    return (uint32_t) ((R_RS485_RX_BUFFER_SIZE - tail) + head);
}

static uint32_t r_rs485_tx_used_unlocked(void)
{
    uint16_t const head = g_r_rs485_tx_head;
    uint16_t const tail = g_r_rs485_tx_tail;

    if (head >= tail)
    {
        return (uint32_t) (head - tail);
    }

    return (uint32_t) ((R_RS485_TX_BUFFER_SIZE - tail) + head);
}

static uint32_t r_rs485_calc_tx_timeout_ms(uint16_t chunk_len, uint32_t baud_rate)
{
    uint32_t const eff_baud = (baud_rate >= R_RS485_MIN_BAUDRATE) ? baud_rate : R_RS485_MIN_BAUDRATE;
    uint32_t const bits_ms  = (uint32_t) chunk_len * R_RS485_BITS_PER_BYTE_MAX * 1000U;
    uint32_t const wire_ms  = (bits_ms + (eff_baud - 1U)) / eff_baud;

    return (wire_ms * 2U) + R_RS485_TX_WATCHDOG_MARGIN_MS;
}

static fsp_err_t r_rs485_kick_next_tx_unlocked(void)
{
    uint16_t const head = g_r_rs485_tx_head;
    uint16_t const tail = g_r_rs485_tx_tail;
    uint16_t       chunk_len;
    fsp_err_t      err;

    if (head == tail)
    {
        g_r_rs485_tx_in_flight = 0U;
        g_r_rs485_tx_busy      = false;
        g_r_rs485_tx_wdg_armed = false;
        r_rs485_set_direction_rx();
        return FSP_SUCCESS;
    }

    chunk_len = (head > tail) ? (uint16_t) (head - tail) : (uint16_t) (R_RS485_TX_BUFFER_SIZE - tail);

    if (!g_r_rs485_tx_busy)
    {
        r_rs485_set_direction_tx();
    }

    g_r_rs485_tx_in_flight  = chunk_len;
    g_r_rs485_tx_busy       = true;
    g_r_rs485_tx_timeout_ms = r_rs485_calc_tx_timeout_ms(chunk_len, g_r_rs485_stats.current_baudrate);
    g_r_rs485_tx_wdg_armed  = false;

    err = R_SCI_UART_Write(&R_RS485_UART_CTRL, &g_r_rs485_tx_buf[tail], chunk_len);
    if (FSP_SUCCESS != err)
    {
        g_r_rs485_tx_error_count++;
        g_r_rs485_tx_in_flight = 0U;
        g_r_rs485_tx_busy      = false;
        g_r_rs485_tx_wdg_armed = false;
        r_rs485_set_direction_rx();
        g_r_rs485_stats.uart_error_count++;
    }

    return err;
}

static void r_rs485_try_apply_pending_baud(void)
{
    if (!g_r_rs485_baud_pending)
    {
        return;
    }

    FSP_CRITICAL_SECTION_DEFINE;
    FSP_CRITICAL_SECTION_ENTER;

    if (!g_r_rs485_tx_busy)
    {
        if (FSP_SUCCESS == R_SCI_UART_BaudSet(&R_RS485_UART_CTRL, &g_r_rs485_pending_baud_cfg))
        {
            g_r_rs485_stats.current_baudrate = g_r_rs485_pending_baud_val;
        }
        else
        {
            g_r_rs485_stats.uart_error_count++;
        }

        g_r_rs485_baud_pending = false;
    }

    FSP_CRITICAL_SECTION_EXIT;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_RS485)
 **********************************************************************************************************************/
