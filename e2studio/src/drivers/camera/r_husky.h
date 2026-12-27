/*******************************************************************************************************************//**
 * @file r_husky.h
 * @brief Public interface for the R_HUSKY DFRobot HuskyLens K210 AI camera UART driver on Renesas RA6M5 FSP.
 *
 * @details
 * Implements the published DFRobot SEN0305 UART protocol framing (0x55 0xAA header, 0x11 address, payload length,
 * command byte, payload bytes, and 8-bit additive checksum) over a dedicated Renesas FSP UART instance.
 *
 * @req RHUSKY-CR-001, RHUSKY-CR-002
 **********************************************************************************************************************/

#ifndef R_HUSKY_H_
#define R_HUSKY_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bsp_api.h"
#include "r_uart_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_HUSKY R_HUSKY HuskyLens AI Camera UART Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RHUSKY-CR-001] SEN0305 protocol header, address, buffer sizes, and retry/timeout configuration. */
#define R_HUSKY_PROTOCOL_HEADER_0             (0x55U)
#define R_HUSKY_PROTOCOL_HEADER_1             (0xAAU)
#define R_HUSKY_PROTOCOL_ADDRESS              (0x11U)
#define R_HUSKY_MAX_PAYLOAD_SIZE              (128U)
#define R_HUSKY_MAX_RESULTS                   (32U)
#define R_HUSKY_UART_RX_RING_SIZE             (512U) /**< Sized for back-to-back max-size frames (frame <= 136 B). */
#define R_HUSKY_DEFAULT_TIMEOUT_MS            (1000U)
#define R_HUSKY_KNOCK_RETRY_COUNT             (5U)
#define R_HUSKY_CUSTOM_NAME_MAX_LENGTH        (20U)

/** [RHUSKY-CR-001] HuskyLens SEN0305 protocol command identifiers. */
#define R_HUSKY_CMD_REQUEST                   (0x20U)
#define R_HUSKY_CMD_REQUEST_BLOCKS            (0x21U)
#define R_HUSKY_CMD_REQUEST_ARROWS            (0x22U)
#define R_HUSKY_CMD_REQUEST_LEARNED           (0x23U)
#define R_HUSKY_CMD_REQUEST_BLOCKS_LEARNED    (0x24U)
#define R_HUSKY_CMD_REQUEST_ARROWS_LEARNED    (0x25U)
#define R_HUSKY_CMD_REQUEST_BY_ID             (0x26U)
#define R_HUSKY_CMD_REQUEST_BLOCKS_BY_ID      (0x27U)
#define R_HUSKY_CMD_REQUEST_ARROWS_BY_ID      (0x28U)
#define R_HUSKY_CMD_RETURN_INFO               (0x29U)
#define R_HUSKY_CMD_RETURN_BLOCK              (0x2AU)
#define R_HUSKY_CMD_RETURN_ARROW              (0x2BU)
#define R_HUSKY_CMD_REQUEST_KNOCK             (0x2CU)
#define R_HUSKY_CMD_REQUEST_ALGORITHM         (0x2DU)
#define R_HUSKY_CMD_RETURN_OK                 (0x2EU)
#define R_HUSKY_CMD_REQUEST_CUSTOM_NAME       (0x2FU)
#define R_HUSKY_CMD_REQUEST_PHOTO             (0x30U)
#define R_HUSKY_CMD_REQUEST_LEARN             (0x36U)
#define R_HUSKY_CMD_REQUEST_FORGET            (0x37U)
#define R_HUSKY_CMD_REQUEST_SAVE_SCREENSHOT   (0x39U)
/* Command codes verified against the official SEN0305/HUSKYLENS protocol (v0.5.1): SEND_KNOWLEDGES=0x32
 * (save model), RECEIVE_KNOWLEDGES=0x33 (load model), IS_PRO=0x3B (same code for request and return),
 * RETURN_BUSY=0x3D, RETURN_NEED_PRO=0x3E. */
#define R_HUSKY_CMD_REQUEST_SAVE_MODEL        (0x32U)
#define R_HUSKY_CMD_REQUEST_LOAD_MODEL        (0x33U)
#define R_HUSKY_CMD_REQUEST_IS_PRO            (0x3BU)
#define R_HUSKY_CMD_RETURN_BUSY               (0x3DU)
#define R_HUSKY_CMD_RETURN_NEED_PRO           (0x3EU)

/** [RHUSKY-CR-002] Static zero-initializer for r_husky_t instances before first R_HUSKY_Init() call. */
#define R_HUSKY_INSTANCE_INIT                 {0}

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Status codes returned by R_HUSKY protocol and command APIs.
 * @req RHUSKY-CR-002
 */
typedef enum e_r_husky_status
{
    R_HUSKY_STATUS_OK = 0,          /**< Operation completed successfully. */
    R_HUSKY_STATUS_INVALID_ARGUMENT,/**< Input pointer or parameter is invalid. */
    R_HUSKY_STATUS_NOT_INITIALIZED, /**< Driver instance has not been initialized. */
    R_HUSKY_STATUS_TIMEOUT,         /**< UART TX or RX timed out before completion. */
    R_HUSKY_STATUS_FSP_ERROR,       /**< Lower-layer FSP UART call or ISR reported an error. */
    R_HUSKY_STATUS_PROTOCOL_ERROR,  /**< Malformed address, unexpected command, or invalid payload size. */
    R_HUSKY_STATUS_CHECKSUM_ERROR,  /**< Received frame checksum did not match computed checksum. */
    R_HUSKY_STATUS_OVERFLOW,        /**< RX ring overflow, payload > 128B, or results > R_HUSKY_MAX_RESULTS. */
    R_HUSKY_STATUS_BUSY,            /**< HuskyLens returned COMMAND_RETURN_BUSY (0x3D). */
    R_HUSKY_STATUS_NEED_PRO         /**< HuskyLens returned COMMAND_RETURN_NEED_PRO (0x3E). */
} r_husky_status_t;

/**
 * @brief Supported HuskyLens built-in AI recognition algorithms.
 * @req RHUSKY-CR-002, RHUSKY-CR-007
 */
typedef enum e_r_husky_algorithm
{
    R_HUSKY_ALGO_FACE_RECOGNITION = 0,     /**< Face recognition mode. */
    R_HUSKY_ALGO_OBJECT_TRACKING,          /**< Object tracking mode. */
    R_HUSKY_ALGO_OBJECT_RECOGNITION,       /**< Object recognition mode. */
    R_HUSKY_ALGO_LINE_TRACKING,            /**< Line tracking mode. */
    R_HUSKY_ALGO_COLOR_RECOGNITION,        /**< Color recognition mode. */
    R_HUSKY_ALGO_TAG_RECOGNITION,          /**< AprilTag recognition mode. */
    R_HUSKY_ALGO_OBJECT_CLASSIFICATION     /**< Object classification mode. */
} r_husky_algorithm_t;

/**
 * @brief Discriminator for decoded detection result items.
 * @req RHUSKY-CR-002, RHUSKY-CR-022
 */
typedef enum e_r_husky_result_type
{
    R_HUSKY_RESULT_BLOCK = 0,       /**< Bounding-box block result (COMMAND_RETURN_BLOCK). */
    R_HUSKY_RESULT_ARROW            /**< Directional arrow vector result (COMMAND_RETURN_ARROW). */
} r_husky_result_type_t;

/**
 * @brief Decoded bounding-box block geometry and object ID.
 * @req RHUSKY-CR-002, RHUSKY-CR-022
 */
typedef struct st_r_husky_block
{
    int16_t x_center;               /**< Bounding-box center X coordinate. */
    int16_t y_center;               /**< Bounding-box center Y coordinate. */
    int16_t width;                  /**< Bounding-box width in pixels. */
    int16_t height;                 /**< Bounding-box height in pixels. */
    int16_t id;                     /**< Learned object ID (0 = unlearned). */
} r_husky_block_t;

/**
 * @brief Decoded directional arrow endpoints and object ID.
 * @req RHUSKY-CR-002, RHUSKY-CR-022
 */
typedef struct st_r_husky_arrow
{
    int16_t x_origin;               /**< Arrow origin X coordinate. */
    int16_t y_origin;               /**< Arrow origin Y coordinate. */
    int16_t x_target;               /**< Arrow target X coordinate. */
    int16_t y_target;               /**< Arrow target Y coordinate. */
    int16_t id;                     /**< Learned arrow ID (0 = unlearned). */
} r_husky_arrow_t;

/**
 * @brief Tagged union holding one decoded block or arrow detection result.
 * @req RHUSKY-CR-002, RHUSKY-CR-022
 */
typedef struct st_r_husky_result
{
    r_husky_result_type_t type;     /**< Active union member discriminator. */
    union
    {
        r_husky_block_t block;      /**< Valid when type == R_HUSKY_RESULT_BLOCK. */
        r_husky_arrow_t arrow;      /**< Valid when type == R_HUSKY_RESULT_ARROW. */
    } data;
} r_husky_result_t;

/**
 * @brief Metadata returned by COMMAND_RETURN_INFO preceding block/arrow frames.
 * @req RHUSKY-CR-002, RHUSKY-CR-022
 */
typedef struct st_r_husky_info
{
    int16_t result_count;           /**< Number of subsequent BLOCK/ARROW frames reported by camera. */
    int16_t learned_id_count;       /**< Total learned IDs in current algorithm. */
    int16_t frame_number;           /**< Frame sequence counter reported by camera. */
} r_husky_info_t;

/**
 * @brief Decoded raw protocol frame (command + payload).
 * @req RHUSKY-CR-002, RHUSKY-CR-019
 */
typedef struct st_r_husky_frame
{
    uint8_t command;                                /**< SEN0305 command byte. */
    uint8_t payload_length;                         /**< Payload byte count [0, R_HUSKY_MAX_PAYLOAD_SIZE]. */
    uint8_t payload[R_HUSKY_MAX_PAYLOAD_SIZE];      /**< Payload byte buffer. */
} r_husky_frame_t;

/**
 * @brief Persistent driver control block for one HuskyLens UART connection.
 * @note  Zero-initialize using R_HUSKY_INSTANCE_INIT prior to calling R_HUSKY_Init().
 * @req RHUSKY-CR-002, RHUSKY-CR-003, RHUSKY-CR-004, RHUSKY-CR-016
 */
typedef struct st_r_husky
{
    uart_instance_t const * p_uart;                             /**< Dedicated FSP UART instance. */
    uart_callback_args_t    uart_callback_memory;               /**< FSP runtime callback argument storage. */
    uint32_t                timeout_ms;                         /**< Blocking command/byte timeout in ms. */
    fsp_err_t               last_fsp_error;                     /**< Most recent raw FSP error code. */

    volatile bool           uart_tx_complete;                   /**< Set by ISR on UART_EVENT_TX_COMPLETE. */
    volatile bool           uart_error;                         /**< Set by ISR on UART error or RX overflow. */
    volatile bool           uart_rx_overflow;                   /**< Set by ISR when RX ring buffer is full. */
    volatile uint16_t       uart_rx_head;                       /**< ISR write index into uart_rx_ring[]. */
    volatile uint16_t       uart_rx_tail;                       /**< Thread read index into uart_rx_ring[]. */
    uint8_t                 uart_rx_ring[R_HUSKY_UART_RX_RING_SIZE]; /**< Circular RX byte buffer. */

    bool                    initialized;                        /**< True when driver is open and ready. */
    bool                    transport_opened_by_driver;         /**< True if R_HUSKY_Init() opened the UART. */
    r_husky_info_t          info;                               /**< Last decoded COMMAND_RETURN_INFO. */
    r_husky_result_t        results[R_HUSKY_MAX_RESULTS];       /**< Stored results from last query. */
    size_t                  result_count;                       /**< Valid entries stored in results[]. */
} r_husky_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

/**
 * @brief Optional cooperative-service hook polled while the driver is blocked waiting for UART TX/RX.
 *
 * @details The driver ships a weak no-op default. An application may provide a strong definition (for example to
 * service the hardware watchdogs during the up-to-timeout_ms UART wait) without changing the blocking API.
 */
void                     R_HUSKY_WaitHook(void);

fsp_err_t                R_HUSKY_Init(r_husky_t * const p_driver,
                                      uart_instance_t const * const p_uart,
                                      uint32_t timeout_ms);
fsp_err_t                R_HUSKY_Close(r_husky_t * const p_driver);

r_husky_status_t         R_HUSKY_Ping(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_SetAlgorithm(r_husky_t * const p_driver,
                                              r_husky_algorithm_t algorithm);

r_husky_status_t         R_HUSKY_RequestAll(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestBlocks(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestArrows(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestLearned(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestBlocksLearned(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestArrowsLearned(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_RequestById(r_husky_t * const p_driver, uint16_t id);
r_husky_status_t         R_HUSKY_RequestBlocksById(r_husky_t * const p_driver, uint16_t id);
r_husky_status_t         R_HUSKY_RequestArrowsById(r_husky_t * const p_driver, uint16_t id);

r_husky_status_t         R_HUSKY_Learn(r_husky_t * const p_driver, uint16_t id);
r_husky_status_t         R_HUSKY_Forget(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_SetCustomName(r_husky_t * const p_driver,
                                               uint8_t id,
                                               char const * const p_name);

r_husky_status_t         R_HUSKY_SavePhoto(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_SaveScreenshot(r_husky_t * const p_driver);
r_husky_status_t         R_HUSKY_SaveModel(r_husky_t * const p_driver, uint16_t file_number);
r_husky_status_t         R_HUSKY_LoadModel(r_husky_t * const p_driver, uint16_t file_number);
r_husky_status_t         R_HUSKY_IsPro(r_husky_t * const p_driver, bool * const p_is_pro);

r_husky_info_t const *   R_HUSKY_GetInfo(r_husky_t const * const p_driver);
size_t                   R_HUSKY_GetResultCount(r_husky_t const * const p_driver);
r_husky_result_t const * R_HUSKY_GetResult(r_husky_t const * const p_driver, size_t index);
fsp_err_t                R_HUSKY_GetLastFspError(r_husky_t const * const p_driver);

/*******************************************************************************************************************//**
 * @} (end defgroup R_HUSKY)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_HUSKY_H_ */
