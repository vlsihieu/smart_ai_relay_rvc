/*******************************************************************************************************************//**
 * @file r_rs485.h
 * @brief Public interface for the R_RS485 non-blocking half-duplex RS485 driver over Renesas FSP SCI UART.
 *
 * @details
 * Implements ring-buffered TX/RX over Renesas RA6M5 FSP r_sci_uart and r_ioport with:
 * - Automatic DE/RE de-assertion inside UART_EVENT_TX_COMPLETE (TEI after final stop bit).
 * - Atomic TX rollback when R_SCI_UART_Write() fails (no orphaned bytes left in TX ring).
 * - Baudrate-aware dynamic TX watchdog latched on first R_RS485_Poll() observing an active chunk.
 * - Glitch-free runtime baudrate reconfiguration (deferred safely until TX idle).
 * - Optional self-echo suppression during transmission and optional blocking write with idle hook.
 *
 * @req RRS485-CR-001, RRS485-CR-002, RRS485-CR-003
 **********************************************************************************************************************/

#ifndef R_RS485_H_
#define R_RS485_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_data.h"
#include "bsp_pin_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_RS485 R_RS485 Half-Duplex RS485 Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Configuration Macro definitions (Smart Relay v2 isolated RS485 channel)
 **********************************************************************************************************************/

/** [RRS485-CR-001] FSP SCI UART control block and configuration instance for RS485. */
#ifndef R_RS485_UART_CTRL
#define R_RS485_UART_CTRL               g_uart_rs485_ctrl
#endif

#ifndef R_RS485_UART_CFG
#define R_RS485_UART_CFG                g_uart_rs485_cfg
#endif

/** [RRS485-CR-001] Default baudrate matching FSP Configurator (used for stats & TX watchdog). */
#ifndef R_RS485_DEFAULT_BAUDRATE
#define R_RS485_DEFAULT_BAUDRATE        (115200U)
#endif

/**
 * [RRS485-CR-001] Direction control mode:
 * - 1U: Manual DE/RE GPIO control via FSP IOPORT.
 * - 0U: Hardware auto-direction transceiver or FSP SCI RS-485 DE mode.
 */
#ifndef R_RS485_USE_MANUAL_DE_PIN
#define R_RS485_USE_MANUAL_DE_PIN       (1U)
#endif

#if (1U == R_RS485_USE_MANUAL_DE_PIN)
#ifndef R_RS485_DE_PIN
#define R_RS485_DE_PIN                  (RS485_DE_Pin)        /**< FSP pin symbol in bsp_pin_cfg.h. */
#endif
#define R_RS485_DE_TX_LEVEL             (BSP_IO_LEVEL_HIGH)   /**< DE/RE = HIGH -> Transmit. */
#define R_RS485_DE_RX_LEVEL             (BSP_IO_LEVEL_LOW)    /**< DE/RE = LOW  -> Receive. */
#define R_RS485_DE_PRE_TX_US            (5U)                  /**< Settling time after DE=TX before UART write (us). */
#define R_RS485_DE_POST_TX_US           (0U)                  /**< Optional hold time after TEI before DE=RX (us). */
#endif

/** [RRS485-CR-008] TXD pin and peripheral mux used by R_RS485_SendBreak() to drive a break condition. Override
 *  these macros if the RS485 TXD pin or its SCI channel differs from the default SCI3 TXD3 mapping. */
#ifndef R_RS485_TXD_PIN
#define R_RS485_TXD_PIN                 (RS485_1_TXD3)
#endif
#ifndef R_RS485_TXD_PIN_MUX
#define R_RS485_TXD_PIN_MUX             (IOPORT_PERIPHERAL_SCI1_3_5_7_9)
#endif

/** [RRS485-CR-001] 1U: Ignore RX bytes while TX active (self-echo guard when /RE is tied LOW). */
#ifndef R_RS485_IGNORE_RX_WHILE_TX
#define R_RS485_IGNORE_RX_WHILE_TX      (1U)
#endif

/** [RRS485-CR-001] TX and RX ring buffer capacities in bytes (usable = SIZE - 1U; must be >= 2U). */
#define R_RS485_RX_BUFFER_SIZE          (512U)
#define R_RS485_TX_BUFFER_SIZE          (512U)

/** [RRS485-CR-002] Fixed safety margin (ms) added to 2x worst-case wire time for TX watchdog. */
#define R_RS485_TX_WATCHDOG_MARGIN_MS   (200U)

/** [RRS485-CR-002] Permitted runtime baudrate bounds and maximum baud error (5.0% = 5000). */
#define R_RS485_MIN_BAUDRATE            (1200U)
#define R_RS485_MAX_BAUDRATE            (2000000U)
#define R_RS485_BAUD_ERROR_X1000        (5000U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Optional idle callback invoked inside R_RS485_WriteBlocking() wait loops (e.g., USB CDC poll).
 * @req RRS485-CR-003
 */
typedef void (*r_rs485_idle_hook_t)(void);

/**
 * @brief UART line framing configuration used by R_RS485 and CDC line-coding sync.
 */
typedef enum e_r_rs485_data_bits
{
    R_RS485_DATA_BITS_7 = 7U,
    R_RS485_DATA_BITS_8 = 8U
} r_rs485_data_bits_t;

typedef enum e_r_rs485_parity
{
    R_RS485_PARITY_NONE = 0U,
    R_RS485_PARITY_ODD  = 1U,
    R_RS485_PARITY_EVEN = 2U
} r_rs485_parity_t;

typedef enum e_r_rs485_stop_bits
{
    R_RS485_STOP_BITS_1 = 1U,
    R_RS485_STOP_BITS_2 = 2U
} r_rs485_stop_bits_t;

typedef struct st_r_rs485_line_format
{
    uint32_t            baudrate;  /**< Baudrate in bps (e.g., 9600, 115200). */
    r_rs485_data_bits_t data_bits; /**< Data bits per frame (7 or 8). */
    r_rs485_parity_t    parity;    /**< Parity mode (None, Odd, Even). */
    r_rs485_stop_bits_t stop_bits; /**< Stop bits (1 or 2). */
} r_rs485_line_format_t;

/**
 * @brief Diagnostic counters and current baudrate snapshot for R_RS485.
 * @req RRS485-CR-003
 */
typedef struct st_r_rs485_stats
{
    uint32_t tx_bytes;          /**< Total bytes confirmed transmitted on UART_EVENT_TX_COMPLETE. */
    uint32_t rx_bytes;          /**< Total bytes stored in RX ring buffer. */
    uint32_t rx_overflow_count; /**< RX bytes dropped because RX ring buffer was full. */
    uint32_t uart_error_count;  /**< Parity, framing, overrun, break, or UART write/baud errors. */
    uint32_t tx_timeout_count;  /**< TX watchdog or blocking-write timeouts recovered via AbortTx. */
    uint32_t current_baudrate;  /**< Currently active UART baudrate (bps). */
} r_rs485_stats_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_RS485_Init(void);
fsp_err_t R_RS485_Close(void);
void      R_RS485_Poll(uint32_t now_ms);
fsp_err_t R_RS485_SetBaudRate(uint32_t baud_rate);
fsp_err_t R_RS485_SetLineFormat(r_rs485_line_format_t const * const p_format);
fsp_err_t R_RS485_GetLineFormat(r_rs485_line_format_t * const p_format);
fsp_err_t R_RS485_SendBreak(uint16_t duration_ms);

fsp_err_t R_RS485_WriteAsync(uint8_t const * const p_data, uint32_t length);
/**
 * Enqueues data and waits up to timeout_ms for TX completion while invoking idle_hook.
 * timeout_ms == 0U enqueues the data without waiting (same contract as R_RS485_WriteAsync()).
 * The timeout counts only the wait loop's own 10 us delay steps; time spent inside idle_hook is not
 * measured because this driver has no tick source. Returns FSP_ERR_TIMEOUT after aborting and flushing TX
 * on timeout, or FSP_ERR_ABORTED if a queued chunk failed/aborted while waiting.
 */
fsp_err_t R_RS485_WriteBlocking(uint8_t const * const p_data,
                                uint32_t length,
                                uint32_t timeout_ms,
                                r_rs485_idle_hook_t idle_hook);

bool      R_RS485_IsTxBusy(void);
uint32_t  R_RS485_TxFreeSpace(void);
fsp_err_t R_RS485_AbortTx(void);

uint32_t  R_RS485_Available(void);
uint32_t  R_RS485_RxFreeSpace(void);
uint32_t  R_RS485_Read(uint8_t * const p_buf, uint32_t max_len);
void      R_RS485_FlushRx(void);
void      R_RS485_FlushTx(void);
fsp_err_t R_RS485_GetStats(r_rs485_stats_t * const p_stats);
void      R_RS485_ResetStats(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_RS485)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_RS485_H_ */
