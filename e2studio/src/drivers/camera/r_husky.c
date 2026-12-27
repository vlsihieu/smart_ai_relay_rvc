/*******************************************************************************************************************//**
 * @file r_husky.c
 * @brief Implementation of the R_HUSKY DFRobot HuskyLens K210 AI camera protocol over Renesas RA6M5 FSP UART.
 *
 * @details
 * Implements SEN0305 UART frame encoding/decoding, interrupt-driven circular RX buffering, header overlap
 * synchronization (0x55 0xAA), checksum validation, command acknowledgement handling, and multi-frame
 * INFO/BLOCK/ARROW decoding.
 *
 * @req RHUSKY-CR-003, RHUSKY-CR-004, RHUSKY-CR-005, RHUSKY-CR-006, RHUSKY-CR-007, RHUSKY-CR-008,
 *      RHUSKY-CR-009, RHUSKY-CR-010, RHUSKY-CR-011, RHUSKY-CR-012, RHUSKY-CR-013, RHUSKY-CR-014,
 *      RHUSKY-CR-015, RHUSKY-CR-016, RHUSKY-CR-017, RHUSKY-CR-018, RHUSKY-CR-019, RHUSKY-CR-020,
 *      RHUSKY-CR-021, RHUSKY-CR-022
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <string.h>
#include "r_husky.h"

/***********************************************************************************************************************
 * Weak hook default
 **********************************************************************************************************************/

#if defined(__GNUC__)
__attribute__((weak))
#endif
void R_HUSKY_WaitHook(void)
{
    /* Default no-op; the application may override this hook. */
}

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RHUSKY-CR-015] Protocol framing sizes and payload lengths. */
#define R_HUSKY_FRAME_FIXED_SIZE            (6U)
#define R_HUSKY_FRAME_DATA_START_INDEX      (5U)
#define R_HUSKY_FRAME_MAX_SIZE              (R_HUSKY_MAX_PAYLOAD_SIZE + R_HUSKY_FRAME_FIXED_SIZE)
#define R_HUSKY_RESULT_PAYLOAD_SIZE         (10U)
#define R_HUSKY_INFO_PAYLOAD_SIZE           (10U)
#define R_HUSKY_IS_PRO_PAYLOAD_SIZE         (2U)

/** [RHUSKY-CR-006] Inter-retry delay during bring-up ping sequence (milliseconds). */
#define R_HUSKY_KNOCK_RETRY_DELAY_MS        (10U)

/** [RHUSKY-CR-019] Maximum non-header bytes discarded while synchronizing to 0x55 0xAA. */
#define R_HUSKY_SYNC_MAX_DISCARD_BYTES      (R_HUSKY_UART_RX_RING_SIZE)

/** [RHUSKY-CR-020] Maximum unexpected frames skipped while awaiting an expected response command. */
#define R_HUSKY_WAIT_CMD_MAX_ATTEMPTS       (8U)

/** [RHUSKY-CR-017] RX completion polling step and conversion from millisecond timeout budget. */
#define R_HUSKY_POLL_STEP_US                (100U)
#define R_HUSKY_POLL_STEPS_PER_MS           (10U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/** [RHUSKY-CR-019] Header synchronization state machine states for r_husky_receive_frame(). */
typedef enum e_r_husky_sync_state
{
    R_HUSKY_SYNC_WAIT_HEADER_0 = 0U,
    R_HUSKY_SYNC_WAIT_HEADER_1 = 1U
} r_husky_sync_state_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void             r_husky_reset_runtime(r_husky_t * const p_driver);
static void             r_husky_flush_transport_rx(r_husky_t * const p_driver);
static uint8_t          r_husky_checksum(uint8_t const * const p_data, size_t length);
static size_t           r_husky_build_frame(uint8_t command,
                                            uint8_t const * const p_payload,
                                            uint8_t payload_length,
                                            uint8_t * const p_frame,
                                            size_t frame_capacity);
static int16_t          r_husky_read_le_i16(uint8_t const * const p_data);
static void             r_husky_write_le_u16(uint8_t * const p_data, uint16_t value);
static r_husky_status_t r_husky_transport_write(r_husky_t * const p_driver,
                                                uint8_t const * const p_data,
                                                size_t length);
static uint32_t         r_husky_timeout_to_budget(uint32_t timeout_ms);
static r_husky_status_t r_husky_transport_get_byte(r_husky_t * const p_driver,
                                                   uint8_t * const p_byte,
                                                   uint32_t * const p_budget_100us);
static r_husky_status_t r_husky_uart_write(r_husky_t * const p_driver,
                                           uint8_t const * const p_data,
                                           size_t length);
static bool             r_husky_uart_ring_pop(r_husky_t * const p_driver, uint8_t * const p_byte);
static r_husky_status_t r_husky_receive_frame_budget(r_husky_t * const p_driver,
                                                     r_husky_frame_t * const p_frame,
                                                     uint32_t * const p_budget_100us);
static r_husky_status_t r_husky_receive_frame(r_husky_t * const p_driver,
                                              r_husky_frame_t * const p_frame,
                                              uint32_t timeout_ms);
static r_husky_status_t r_husky_wait_for_command(r_husky_t * const p_driver,
                                                 uint8_t expected_command,
                                                 r_husky_frame_t * const p_frame);
static r_husky_status_t r_husky_wait_for_command_budget(r_husky_t * const p_driver,
                                                        uint8_t expected_command,
                                                        r_husky_frame_t * const p_frame,
                                                        uint32_t * const p_budget_100us);
static r_husky_status_t r_husky_send_command(r_husky_t * const p_driver,
                                             uint8_t command,
                                             uint8_t const * const p_payload,
                                             uint8_t payload_length);
static r_husky_status_t r_husky_command_wait_ok(r_husky_t * const p_driver,
                                                uint8_t command,
                                                uint8_t const * const p_payload,
                                                uint8_t payload_length);
static r_husky_status_t r_husky_command_wait_ok_budget(r_husky_t * const p_driver,
                                                       uint8_t command,
                                                       uint8_t const * const p_payload,
                                                       uint8_t payload_length,
                                                       uint32_t * const p_budget_100us);
static r_husky_status_t r_husky_request_results(r_husky_t * const p_driver,
                                                uint8_t command,
                                                uint8_t const * const p_payload,
                                                uint8_t payload_length);
static r_husky_status_t r_husky_decode_info(r_husky_t * const p_driver,
                                            r_husky_frame_t const * const p_frame);
static r_husky_status_t r_husky_decode_result(r_husky_frame_t const * const p_frame,
                                              r_husky_result_t * const p_result);
static void             r_husky_uart_callback(uart_callback_args_t * p_args);

/*******************************************************************************************************************//**
 * @addtogroup R_HUSKY
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes the R_HUSKY driver on a dedicated Renesas FSP UART instance.
 *
 * @details
 * Validates driver and UART descriptors (including required API pointers), opens the UART transport if not already
 * open, registers r_husky_uart_callback() with p_driver as callback context, and resets runtime parser state.
 * If callbackSet() fails after this function opened the UART, the UART is closed before returning the error.
 *
 * @req RHUSKY-CR-003, RHUSKY-CR-004
 *
 * @pre  p_driver must be zero-initialized with R_HUSKY_INSTANCE_INIT before first invocation.
 * @pre  p_uart must be a dedicated FSP UART instance configured to match HuskyLens baud rate (e.g., 9600 8N1).
 * @post On FSP_SUCCESS: p_driver->initialized == true, callback installed, runtime buffers cleared.
 * @post On failure: p_driver->initialized == false, p_driver->last_fsp_error captures HAL error.
 *
 * @param[in,out] p_driver   Persistent R_HUSKY driver control block.
 * @param[in]     p_uart     Dedicated FSP UART instance descriptor.
 * @param[in]     timeout_ms Command/byte timeout in milliseconds (0U selects R_HUSKY_DEFAULT_TIMEOUT_MS).
 *
 * @retval FSP_SUCCESS              Driver initialized successfully.
 * @retval FSP_ERR_INVALID_ARGUMENT Required pointer or UART API function pointer is NULL.
 * @retval FSP_ERR_ALREADY_OPEN     Driver instance is already initialized.
 * @return Any other FSP error code returned by open() or callbackSet().
 **********************************************************************************************************************/
fsp_err_t R_HUSKY_Init(r_husky_t * const p_driver,
                       uart_instance_t const * const p_uart,
                       uint32_t timeout_ms)
{
    fsp_err_t err;

    /* [RHUSKY-CR-003] Validate driver and FSP UART descriptor/API pointers. */
    if ((NULL == p_driver) ||
        (NULL == p_uart) ||
        (NULL == p_uart->p_api) ||
        (NULL == p_uart->p_ctrl) ||
        (NULL == p_uart->p_cfg) ||
        (NULL == p_uart->p_api->open) ||
        (NULL == p_uart->p_api->close) ||
        (NULL == p_uart->p_api->write) ||
        (NULL == p_uart->p_api->communicationAbort) ||
        (NULL == p_uart->p_api->callbackSet))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-003] Prevent re-initializing an already open driver instance. */
    if (p_driver->initialized)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    /* [RHUSKY-CR-003] Zero-initialize instance and apply configured or default timeout. */
    memset(p_driver, 0, sizeof(*p_driver));
    p_driver->timeout_ms     = (0U == timeout_ms) ? R_HUSKY_DEFAULT_TIMEOUT_MS : timeout_ms;
    p_driver->p_uart         = p_uart;
    p_driver->last_fsp_error = FSP_SUCCESS;

    /* [RHUSKY-CR-004] Open dedicated UART transport; record ownership for R_HUSKY_Close(). */
    err = p_uart->p_api->open(p_uart->p_ctrl, p_uart->p_cfg);

    if (FSP_SUCCESS == err)
    {
        p_driver->transport_opened_by_driver = true;
    }
    else
    {
        /* Do not take over a UART instance already owned by another driver (ALREADY_OPEN): replacing its
         * callback would corrupt the other owner's traffic. */
        p_driver->last_fsp_error             = err;
        p_driver->transport_opened_by_driver = false;
        p_driver->p_uart                     = NULL;
        return err;
    }

    /* [RHUSKY-CR-004] Install interrupt-driven UART callback with p_driver context. */
    err = p_uart->p_api->callbackSet(p_uart->p_ctrl,
                                     r_husky_uart_callback,
                                     p_driver,
                                     &p_driver->uart_callback_memory);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;

        /* [RHUSKY-CR-004] Roll back UART open only if this driver opened it. */
        if (p_driver->transport_opened_by_driver)
        {
            (void) p_uart->p_api->close(p_uart->p_ctrl);
        }

        p_driver->transport_opened_by_driver = false;
        p_driver->p_uart                     = NULL;
        return err;
    }

    /* [RHUSKY-CR-004] Commit initialized state and clear runtime parser/ring state. */
    p_driver->initialized = true;
    r_husky_reset_runtime(p_driver);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the R_HUSKY driver and closes the UART transport if opened by R_HUSKY_Init().
 *
 * @req RHUSKY-CR-005
 *
 * @pre  p_driver != NULL.
 * @post p_driver->initialized == false, transport ownership cleared, runtime buffers reset, last_fsp_error updated.
 *
 * @param[in,out] p_driver Driver control block.
 *
 * @retval FSP_SUCCESS              Driver closed successfully (idempotent when already closed).
 * @retval FSP_ERR_INVALID_ARGUMENT p_driver is NULL or UART descriptor is corrupted.
 * @return Any FSP close error returned by the UART transport.
 **********************************************************************************************************************/
fsp_err_t R_HUSKY_Close(r_husky_t * const p_driver)
{
    fsp_err_t err = FSP_SUCCESS;

    /* [RHUSKY-CR-005] Reject NULL driver handle. */
    if (NULL == p_driver)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-005] Close UART transport only if initialized and owned by this driver. */
    if (p_driver->initialized && p_driver->transport_opened_by_driver)
    {
        /* Block the ISR callback from touching runtime state while the UART is being torn down. */
        p_driver->initialized = false;

        if ((NULL != p_driver->p_uart) &&
            (NULL != p_driver->p_uart->p_api) &&
            (NULL != p_driver->p_uart->p_api->close))
        {
            err = p_driver->p_uart->p_api->close(p_driver->p_uart->p_ctrl);
        }
        else
        {
            err = FSP_ERR_INVALID_ARGUMENT;
        }
    }

    /* [RHUSKY-CR-005] Clear lifecycle flags, transport reference, and runtime state. */
    p_driver->initialized                = false;
    p_driver->transport_opened_by_driver = false;
    p_driver->p_uart                     = NULL;
    p_driver->timeout_ms                 = 0U;
    r_husky_reset_runtime(p_driver);
    p_driver->last_fsp_error             = err;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Tests UART connectivity by sending COMMAND_REQUEST_KNOCK up to R_HUSKY_KNOCK_RETRY_COUNT times.
 *
 * @req RHUSKY-CR-006
 *
 * @param[in,out] p_driver Initialized driver control block.
 *
 * @retval R_HUSKY_STATUS_OK               Camera acknowledged with COMMAND_RETURN_OK.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT p_driver is NULL.
 * @retval R_HUSKY_STATUS_NOT_INITIALIZED  Driver is not initialized.
 * @return Last error status after all retry attempts are exhausted.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_Ping(r_husky_t * const p_driver)
{
    r_husky_status_t status = R_HUSKY_STATUS_TIMEOUT;
    uint32_t         retry;
    /* One timeout budget is shared across all KNOCK retries so a silent camera cannot block for
     * R_HUSKY_KNOCK_RETRY_COUNT x timeout_ms; retry spacing is charged against the same budget. */
    uint32_t         budget_100us;

    /* [RHUSKY-CR-006] Validate handle and lifecycle state. */
    if (NULL == p_driver)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    budget_100us = r_husky_timeout_to_budget(p_driver->timeout_ms);

    /* [RHUSKY-CR-006] Retry KNOCK up to 5 times with 10 ms spacing between failed attempts. */
    for (retry = 0U; (retry < R_HUSKY_KNOCK_RETRY_COUNT) && (budget_100us > 0U); retry++)
    {
        status = r_husky_command_wait_ok_budget(p_driver,
                                                R_HUSKY_CMD_REQUEST_KNOCK,
                                                NULL,
                                                0U,
                                                &budget_100us);

        if (R_HUSKY_STATUS_OK == status)
        {
            return status;
        }

        if ((retry + 1U) < R_HUSKY_KNOCK_RETRY_COUNT)
        {
            uint32_t const delay_steps = r_husky_timeout_to_budget(R_HUSKY_KNOCK_RETRY_DELAY_MS);

            if (budget_100us > delay_steps)
            {
                budget_100us -= delay_steps;
            }
            else
            {
                budget_100us = 0U;
            }

            R_BSP_SoftwareDelay(R_HUSKY_KNOCK_RETRY_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);
        }
    }

    if (R_HUSKY_STATUS_TIMEOUT == status)
    {
        p_driver->last_fsp_error = FSP_ERR_TIMEOUT;
    }

    return status;
}

/*******************************************************************************************************************//**
 * @brief Switches the active HuskyLens AI algorithm.
 *
 * @req RHUSKY-CR-007
 *
 * @param[in,out] p_driver  Initialized driver control block.
 * @param[in]     algorithm Target algorithm in [R_HUSKY_ALGO_FACE_RECOGNITION .. R_HUSKY_ALGO_OBJECT_CLASSIFICATION].
 *
 * @retval R_HUSKY_STATUS_OK               Algorithm changed and acknowledged.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT p_driver is NULL or algorithm is out of range.
 * @retval R_HUSKY_STATUS_NOT_INITIALIZED  Driver is not initialized.
 * @return Protocol, transport, timeout, or camera status error.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SetAlgorithm(r_husky_t * const p_driver,
                                      r_husky_algorithm_t algorithm)
{
    uint8_t payload[2];

    /* [RHUSKY-CR-007] Validate algorithm enum range. */
    if ((NULL == p_driver) ||
        ((uint32_t) algorithm > (uint32_t) R_HUSKY_ALGO_OBJECT_CLASSIFICATION))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-007] Encode 16-bit LE algorithm ID and wait for RETURN_OK. */
    r_husky_write_le_u16(payload, (uint16_t) algorithm);

    return r_husky_command_wait_ok(p_driver,
                                   R_HUSKY_CMD_REQUEST_ALGORITHM,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Requests all blocks and arrows detected in the current frame.
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestAll(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests only block results detected in the current frame.
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestBlocks(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST_BLOCKS, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests only arrow results detected in the current frame.
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestArrows(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST_ARROWS, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests all learned blocks and arrows (ID >= 1).
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestLearned(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST_LEARNED, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests learned block results only.
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestBlocksLearned(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST_BLOCKS_LEARNED, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests learned arrow results only.
 * @req RHUSKY-CR-008
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestArrowsLearned(r_husky_t * const p_driver)
{
    return r_husky_request_results(p_driver, R_HUSKY_CMD_REQUEST_ARROWS_LEARNED, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests all result types matching one learned ID.
 * @req RHUSKY-CR-009
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestById(r_husky_t * const p_driver, uint16_t id)
{
    uint8_t payload[2];

    r_husky_write_le_u16(payload, id);
    return r_husky_request_results(p_driver,
                                   R_HUSKY_CMD_REQUEST_BY_ID,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Requests block results matching one learned ID.
 * @req RHUSKY-CR-009
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestBlocksById(r_husky_t * const p_driver, uint16_t id)
{
    uint8_t payload[2];

    r_husky_write_le_u16(payload, id);
    return r_husky_request_results(p_driver,
                                   R_HUSKY_CMD_REQUEST_BLOCKS_BY_ID,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Requests arrow results matching one learned ID.
 * @req RHUSKY-CR-009
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_RequestArrowsById(r_husky_t * const p_driver, uint16_t id)
{
    uint8_t payload[2];

    r_husky_write_le_u16(payload, id);
    return r_husky_request_results(p_driver,
                                   R_HUSKY_CMD_REQUEST_ARROWS_BY_ID,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to learn the current target under the specified non-zero ID.
 *
 * @req RHUSKY-CR-010
 *
 * @param[in,out] p_driver Initialized driver control block.
 * @param[in]     id       Learned object ID (must be >= 1U).
 *
 * @retval R_HUSKY_STATUS_OK               Object learned successfully.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT p_driver is NULL or id is 0U.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_Learn(r_husky_t * const p_driver, uint16_t id)
{
    uint8_t payload[2];

    /* [RHUSKY-CR-010] Reject NULL handle or zero ID. */
    if ((NULL == p_driver) || (0U == id))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    r_husky_write_le_u16(payload, id);

    return r_husky_command_wait_ok(p_driver,
                                   R_HUSKY_CMD_REQUEST_LEARN,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Commands HuskyLens to forget all learned objects for the active algorithm.
 * @req RHUSKY-CR-010
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_Forget(r_husky_t * const p_driver)
{
    return r_husky_command_wait_ok(p_driver, R_HUSKY_CMD_REQUEST_FORGET, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Assigns a custom null-terminated name (1..20 chars) to one learned object ID (1..255).
 *
 * @req RHUSKY-CR-011
 *
 * @param[in,out] p_driver Initialized driver control block.
 * @param[in]     id       Learned object ID in [1U, 255U].
 * @param[in]     p_name   Null-terminated ASCII name string (length 1..R_HUSKY_CUSTOM_NAME_MAX_LENGTH).
 *
 * @retval R_HUSKY_STATUS_OK               Custom name accepted by camera.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT p_driver is NULL, id is 0U, p_name is NULL, empty, or > 20 chars.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SetCustomName(r_husky_t * const p_driver,
                                       uint8_t id,
                                       char const * const p_name)
{
    uint8_t payload[R_HUSKY_CUSTOM_NAME_MAX_LENGTH + 3U];
    size_t  name_length;

    /* [RHUSKY-CR-011] Validate handle, non-zero ID, and non-NULL name pointer. */
    if ((NULL == p_driver) || (0U == id) || (NULL == p_name))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-011] Bounded length scan up to R_HUSKY_CUSTOM_NAME_MAX_LENGTH + 1. */
    for (name_length = 0U; name_length <= R_HUSKY_CUSTOM_NAME_MAX_LENGTH; name_length++)
    {
        if ('\0' == p_name[name_length])
        {
            break;
        }
    }

    if ((0U == name_length) || (name_length > R_HUSKY_CUSTOM_NAME_MAX_LENGTH))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-011] Build SEN0305 custom name payload: [id, len+1, chars..., 0x00]. */
    payload[0] = id;
    payload[1] = (uint8_t) (name_length + 1U);
    memcpy(&payload[2], p_name, name_length);
    payload[name_length + 2U] = 0U;

    return r_husky_command_wait_ok(p_driver,
                                   R_HUSKY_CMD_REQUEST_CUSTOM_NAME,
                                   payload,
                                   (uint8_t) (name_length + 3U));
}

/*******************************************************************************************************************//**
 * @brief Requests HuskyLens to save a camera photo to its SD card.
 * @req RHUSKY-CR-012
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SavePhoto(r_husky_t * const p_driver)
{
    return r_husky_command_wait_ok(p_driver, R_HUSKY_CMD_REQUEST_PHOTO, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Requests HuskyLens to save the current UI screenshot to its SD card.
 * @req RHUSKY-CR-012
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SaveScreenshot(r_husky_t * const p_driver)
{
    return r_husky_command_wait_ok(p_driver, R_HUSKY_CMD_REQUEST_SAVE_SCREENSHOT, NULL, 0U);
}

/*******************************************************************************************************************//**
 * @brief Saves the active algorithm model to an SD-card slot number.
 * @req RHUSKY-CR-012
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_SaveModel(r_husky_t * const p_driver, uint16_t file_number)
{
    uint8_t payload[2];

    if ((NULL == p_driver) || (0U == file_number))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    r_husky_write_le_u16(payload, file_number);
    return r_husky_command_wait_ok(p_driver,
                                   R_HUSKY_CMD_REQUEST_SAVE_MODEL,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Loads an algorithm model from an SD-card slot number.
 * @req RHUSKY-CR-012
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_LoadModel(r_husky_t * const p_driver, uint16_t file_number)
{
    uint8_t payload[2];

    if ((NULL == p_driver) || (0U == file_number))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    r_husky_write_le_u16(payload, file_number);
    return r_husky_command_wait_ok(p_driver,
                                   R_HUSKY_CMD_REQUEST_LOAD_MODEL,
                                   payload,
                                   (uint8_t) sizeof(payload));
}

/*******************************************************************************************************************//**
 * @brief Queries whether the connected HuskyLens reports itself as a Pro model.
 *
 * @req RHUSKY-CR-013
 *
 * @param[in,out] p_driver Initialized driver control block.
 * @param[out]    p_is_pro Receives true for a Pro model, false for a standard model.
 *
 * @retval R_HUSKY_STATUS_OK               Model capability decoded successfully.
 * @retval R_HUSKY_STATUS_INVALID_ARGUMENT p_driver or p_is_pro is NULL.
 * @retval R_HUSKY_STATUS_PROTOCOL_ERROR   Response payload length != 2 bytes.
 **********************************************************************************************************************/
r_husky_status_t R_HUSKY_IsPro(r_husky_t * const p_driver, bool * const p_is_pro)
{
    r_husky_frame_t  frame;
    r_husky_status_t status;

    /* [RHUSKY-CR-013] Validate handle and output pointer. */
    if ((NULL == p_driver) || (NULL == p_is_pro))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    status = r_husky_send_command(p_driver, R_HUSKY_CMD_REQUEST_IS_PRO, NULL, 0U);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    status = r_husky_wait_for_command(p_driver, R_HUSKY_CMD_REQUEST_IS_PRO, &frame);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    /* [RHUSKY-CR-013] Require exact 2-byte little-endian response payload. */
    if (R_HUSKY_IS_PRO_PAYLOAD_SIZE != frame.payload_length)
    {
        return R_HUSKY_STATUS_PROTOCOL_ERROR;
    }

    *p_is_pro = (0 != r_husky_read_le_i16(frame.payload));
    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Returns pointer to the most recently decoded COMMAND_RETURN_INFO structure.
 * @req RHUSKY-CR-014
 **********************************************************************************************************************/
r_husky_info_t const * R_HUSKY_GetInfo(r_husky_t const * const p_driver)
{
    return ((NULL != p_driver) && p_driver->initialized) ? &p_driver->info : NULL;
}

/*******************************************************************************************************************//**
 * @brief Returns the number of decoded results stored from the most recent request.
 * @req RHUSKY-CR-014
 **********************************************************************************************************************/
size_t R_HUSKY_GetResultCount(r_husky_t const * const p_driver)
{
    return ((NULL != p_driver) && p_driver->initialized) ? p_driver->result_count : 0U;
}

/*******************************************************************************************************************//**
 * @brief Returns one decoded result by zero-based index, or NULL if invalid/out of range.
 * @req RHUSKY-CR-014
 **********************************************************************************************************************/
r_husky_result_t const * R_HUSKY_GetResult(r_husky_t const * const p_driver, size_t index)
{
    if ((NULL == p_driver) || (!p_driver->initialized) || (index >= p_driver->result_count))
    {
        return NULL;
    }

    return &p_driver->results[index];
}

/*******************************************************************************************************************//**
 * @brief Returns the last raw FSP error captured by a transport operation.
 * @req RHUSKY-CR-014
 **********************************************************************************************************************/
fsp_err_t R_HUSKY_GetLastFspError(r_husky_t const * const p_driver)
{
    return (NULL != p_driver) ? p_driver->last_fsp_error : FSP_ERR_INVALID_ARGUMENT;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Resets volatile UART flags, ring buffer indices, and decoded result storage.
 * @req RHUSKY-CR-004, RHUSKY-CR-005
 **********************************************************************************************************************/
static void r_husky_reset_runtime(r_husky_t * const p_driver)
{
    p_driver->uart_tx_complete = false;
    p_driver->uart_error       = false;
    p_driver->uart_rx_overflow = false;
    p_driver->uart_rx_head     = 0U;
    p_driver->uart_rx_tail     = 0U;
    p_driver->result_count     = 0U;
    memset(&p_driver->info, 0, sizeof(p_driver->info));
    memset(p_driver->results, 0, sizeof(p_driver->results));
}

/*******************************************************************************************************************//**
 * @brief Discards stale RX ring bytes and clears latched error/overflow flags before a new command.
 * @req RHUSKY-CR-018
 **********************************************************************************************************************/
static void r_husky_flush_transport_rx(r_husky_t * const p_driver)
{
    p_driver->uart_rx_tail     = p_driver->uart_rx_head;
    p_driver->uart_rx_overflow = false;
    p_driver->uart_error       = false;
}

/*******************************************************************************************************************//**
 * @brief Computes the low byte of the additive HuskyLens checksum over [0 .. length - 1].
 * @req RHUSKY-CR-015
 **********************************************************************************************************************/
static uint8_t r_husky_checksum(uint8_t const * const p_data, size_t length)
{
    uint32_t sum = 0U;
    size_t   index;

    for (index = 0U; index < length; index++)
    {
        sum += p_data[index];
    }

    return (uint8_t) (sum & 0xFFU);
}

/*******************************************************************************************************************//**
 * @brief Builds one complete SEN0305 command frame into p_frame.
 * @req RHUSKY-CR-015
 **********************************************************************************************************************/
static size_t r_husky_build_frame(uint8_t command,
                                  uint8_t const * const p_payload,
                                  uint8_t payload_length,
                                  uint8_t * const p_frame,
                                  size_t frame_capacity)
{
    size_t frame_length = (size_t) payload_length + R_HUSKY_FRAME_FIXED_SIZE;

    if ((NULL == p_frame) ||
        (frame_capacity < frame_length) ||
        (payload_length > R_HUSKY_MAX_PAYLOAD_SIZE) ||
        ((0U != payload_length) && (NULL == p_payload)))
    {
        return 0U;
    }

    p_frame[0] = R_HUSKY_PROTOCOL_HEADER_0;
    p_frame[1] = R_HUSKY_PROTOCOL_HEADER_1;
    p_frame[2] = R_HUSKY_PROTOCOL_ADDRESS;
    p_frame[3] = payload_length;
    p_frame[4] = command;

    if (0U != payload_length)
    {
        memcpy(&p_frame[R_HUSKY_FRAME_DATA_START_INDEX], p_payload, payload_length);
    }

    p_frame[frame_length - 1U] = r_husky_checksum(p_frame, frame_length - 1U);

    return frame_length;
}

/*******************************************************************************************************************//**
 * @brief Reads a little-endian signed 16-bit field from two contiguous payload bytes.
 * @req RHUSKY-CR-015, RHUSKY-CR-022
 **********************************************************************************************************************/
static int16_t r_husky_read_le_i16(uint8_t const * const p_data)
{
    uint16_t value = (uint16_t) (((uint16_t) p_data[1] << 8U) | (uint16_t) p_data[0]);
    return (int16_t) value;
}

/*******************************************************************************************************************//**
 * @brief Writes a 16-bit unsigned integer in little-endian byte order.
 * @req RHUSKY-CR-015
 **********************************************************************************************************************/
static void r_husky_write_le_u16(uint8_t * const p_data, uint16_t value)
{
    p_data[0] = (uint8_t) (value & 0xFFU);
    p_data[1] = (uint8_t) ((value >> 8U) & 0xFFU);
}

/*******************************************************************************************************************//**
 * @brief Validates driver state and transmits raw bytes via FSP UART.
 * @req RHUSKY-CR-017
 **********************************************************************************************************************/
static r_husky_status_t r_husky_transport_write(r_husky_t * const p_driver,
                                                uint8_t const * const p_data,
                                                size_t length)
{
    if (NULL == p_driver)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    if ((NULL == p_data) || (0U == length))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    return r_husky_uart_write(p_driver, p_data, length);
}

static uint32_t r_husky_timeout_to_budget(uint32_t timeout_ms)
{
    if (timeout_ms > (UINT32_MAX / R_HUSKY_POLL_STEPS_PER_MS))
    {
        return UINT32_MAX;
    }

    return timeout_ms * R_HUSKY_POLL_STEPS_PER_MS;
}

/*******************************************************************************************************************//**
 * @brief Pops one byte from the RX ring buffer within the shared 100 us-step timeout budget.
 * @req RHUSKY-CR-017
 **********************************************************************************************************************/
static r_husky_status_t r_husky_transport_get_byte(r_husky_t * const p_driver,
                                                   uint8_t * const p_byte,
                                                   uint32_t * const p_budget_100us)
{
    if ((NULL == p_driver) || (NULL == p_byte) || (NULL == p_budget_100us))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    for (;;)
    {
        if (p_driver->uart_rx_overflow)
        {
            p_driver->uart_rx_overflow = false;
            p_driver->uart_error       = false;
            p_driver->last_fsp_error   = FSP_ERR_OVERFLOW;
            return R_HUSKY_STATUS_OVERFLOW;
        }

        if (p_driver->uart_error)
        {
            p_driver->uart_error     = false;
            p_driver->last_fsp_error = FSP_ERR_ABORTED;
            return R_HUSKY_STATUS_FSP_ERROR;
        }

        if (r_husky_uart_ring_pop(p_driver, p_byte))
        {
            return R_HUSKY_STATUS_OK;
        }

        if ((*p_budget_100us) == 0U)
        {
            p_driver->last_fsp_error = FSP_ERR_TIMEOUT;
            return R_HUSKY_STATUS_TIMEOUT;
        }

        R_HUSKY_WaitHook();
        R_BSP_SoftwareDelay(R_HUSKY_POLL_STEP_US, BSP_DELAY_UNITS_MICROSECONDS);
        (*p_budget_100us)--;
    }
}

/*******************************************************************************************************************//**
 * @brief Initiates an FSP UART write and waits for UART_EVENT_TX_COMPLETE or timeout.
 * @req RHUSKY-CR-017
 **********************************************************************************************************************/
static r_husky_status_t r_husky_uart_write(r_husky_t * const p_driver,
                                           uint8_t const * const p_data,
                                           size_t length)
{
    fsp_err_t err;
    uint32_t  elapsed_ms = 0U;

    p_driver->uart_tx_complete = false;
    p_driver->uart_error       = false;

    err = p_driver->p_uart->p_api->write(p_driver->p_uart->p_ctrl, p_data, (uint32_t) length);

    if (FSP_SUCCESS != err)
    {
        p_driver->last_fsp_error = err;
        return R_HUSKY_STATUS_FSP_ERROR;
    }

    while ((!p_driver->uart_tx_complete) && (!p_driver->uart_error) && (elapsed_ms < p_driver->timeout_ms))
    {
        R_HUSKY_WaitHook();
        R_BSP_SoftwareDelay(1U, BSP_DELAY_UNITS_MILLISECONDS);
        elapsed_ms++;
    }

    if (p_driver->uart_error)
    {
        /* Abort any partial TX so the next write is not rejected with FSP_ERR_IN_USE. */
        (void) p_driver->p_uart->p_api->communicationAbort(p_driver->p_uart->p_ctrl, UART_DIR_TX);
        p_driver->last_fsp_error = FSP_ERR_ABORTED;
        return R_HUSKY_STATUS_FSP_ERROR;
    }

    if (!p_driver->uart_tx_complete)
    {
        (void) p_driver->p_uart->p_api->communicationAbort(p_driver->p_uart->p_ctrl, UART_DIR_TX);
        p_driver->last_fsp_error = FSP_ERR_TIMEOUT;
        return R_HUSKY_STATUS_TIMEOUT;
    }

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Pops one received byte from the ISR-fed circular RX ring buffer.
 * @req RHUSKY-CR-016
 **********************************************************************************************************************/
static bool r_husky_uart_ring_pop(r_husky_t * const p_driver, uint8_t * const p_byte)
{
    uint16_t tail = p_driver->uart_rx_tail;

    if (tail == p_driver->uart_rx_head)
    {
        return false;
    }

    *p_byte = p_driver->uart_rx_ring[tail];
    tail++;

    if (tail >= R_HUSKY_UART_RX_RING_SIZE)
    {
        tail = 0U;
    }

    p_driver->uart_rx_tail = tail;
    return true;
}

/*******************************************************************************************************************//**
 * @brief Synchronizes to 0x55 0xAA, receives one complete SEN0305 frame, and validates address, length, and checksum.
 *
 * @details
 * Uses a two-state header synchronizer with overlap preservation (e.g., byte stream 55 55 AA matches on the second
 * 55 followed by AA) and bounds maximum discarded noise bytes to R_HUSKY_SYNC_MAX_DISCARD_BYTES.
 *
 * @req RHUSKY-CR-019
 **********************************************************************************************************************/
static r_husky_status_t r_husky_receive_frame(r_husky_t * const p_driver,
                                              r_husky_frame_t * const p_frame,
                                              uint32_t timeout_ms)
{
    uint32_t budget_100us = r_husky_timeout_to_budget(timeout_ms);

    return r_husky_receive_frame_budget(p_driver, p_frame, &budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Receives one complete frame using one shared timeout budget for header sync and all frame bytes.
 * @req RHUSKY-CR-019
 **********************************************************************************************************************/
static r_husky_status_t r_husky_receive_frame_budget(r_husky_t * const p_driver,
                                                     r_husky_frame_t * const p_frame,
                                                     uint32_t * const p_budget_100us)
{
    uint8_t              raw[R_HUSKY_FRAME_MAX_SIZE];
    uint8_t              byte;
    uint8_t              payload_length;
    size_t               index;
    size_t               total_length;
    uint32_t             discarded = 0U;
    bool                 synced    = false;
    r_husky_sync_state_t sync_state = R_HUSKY_SYNC_WAIT_HEADER_0;
    r_husky_status_t     status;

    if ((NULL == p_driver) || (NULL == p_frame) || (NULL == p_budget_100us))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-019] Synchronize to 0x55 0xAA with overlap preservation (e.g. 55 55 AA). */
    while (!synced)
    {
        status = r_husky_transport_get_byte(p_driver, &byte, p_budget_100us);

        if (R_HUSKY_STATUS_OK != status)
        {
            return status;
        }

        if (R_HUSKY_SYNC_WAIT_HEADER_0 == sync_state)
        {
            if (R_HUSKY_PROTOCOL_HEADER_0 == byte)
            {
                sync_state = R_HUSKY_SYNC_WAIT_HEADER_1;
            }
            else
            {
                discarded++;
            }
        }
        else
        {
            if (R_HUSKY_PROTOCOL_HEADER_1 == byte)
            {
                synced = true;
            }
            else if (R_HUSKY_PROTOCOL_HEADER_0 == byte)
            {
                /* Retain WAIT_HEADER_1 on consecutive 0x55 for overlap handling. */
                discarded++;
            }
            else
            {
                sync_state = R_HUSKY_SYNC_WAIT_HEADER_0;
                discarded += 2U;
            }
        }

        if ((!synced) && (discarded >= R_HUSKY_SYNC_MAX_DISCARD_BYTES))
        {
            return R_HUSKY_STATUS_PROTOCOL_ERROR;
        }
    }

    raw[0] = R_HUSKY_PROTOCOL_HEADER_0;
    raw[1] = R_HUSKY_PROTOCOL_HEADER_1;

    /* [RHUSKY-CR-019] Read protocol address, payload length, and command bytes (raw[2..4]). */
    for (index = 2U; index < R_HUSKY_FRAME_DATA_START_INDEX; index++)
    {
        status = r_husky_transport_get_byte(p_driver, &raw[index], p_budget_100us);

        if (R_HUSKY_STATUS_OK != status)
        {
            return status;
        }
    }

    /* [RHUSKY-CR-019] Validate fixed SEN0305 protocol address (0x11). */
    if (R_HUSKY_PROTOCOL_ADDRESS != raw[2])
    {
        return R_HUSKY_STATUS_PROTOCOL_ERROR;
    }

    payload_length = raw[3];

    /* [RHUSKY-CR-019] Reject payloads exceeding maximum buffer capacity (128 bytes). */
    if (payload_length > R_HUSKY_MAX_PAYLOAD_SIZE)
    {
        return R_HUSKY_STATUS_OVERFLOW;
    }

    total_length = (size_t) payload_length + R_HUSKY_FRAME_FIXED_SIZE;

    /* [RHUSKY-CR-019] Read payload bytes and trailing checksum byte. */
    for (index = R_HUSKY_FRAME_DATA_START_INDEX; index < total_length; index++)
    {
        status = r_husky_transport_get_byte(p_driver, &raw[index], p_budget_100us);

        if (R_HUSKY_STATUS_OK != status)
        {
            return status;
        }
    }

    /* [RHUSKY-CR-019] Verify additive 8-bit checksum. */
    if (raw[total_length - 1U] != r_husky_checksum(raw, total_length - 1U))
    {
        return R_HUSKY_STATUS_CHECKSUM_ERROR;
    }

    p_frame->command        = raw[4];
    p_frame->payload_length = payload_length;

    if (0U != payload_length)
    {
        memcpy(p_frame->payload, &raw[R_HUSKY_FRAME_DATA_START_INDEX], payload_length);
    }

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Waits for expected_command while mapping BUSY / NEED_PRO and skipping up to 8 unexpected frames.
 * @req RHUSKY-CR-020
 **********************************************************************************************************************/
static r_husky_status_t r_husky_wait_for_command(r_husky_t * const p_driver,
                                                 uint8_t expected_command,
                                                 r_husky_frame_t * const p_frame)
{
    /* One shared timeout budget bounds all skipped-frame attempts instead of 8 x timeout_ms. */
    uint32_t budget_100us = r_husky_timeout_to_budget(p_driver->timeout_ms);

    return r_husky_wait_for_command_budget(p_driver, expected_command, p_frame, &budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Polls frames until the expected command arrives, sharing the caller's timeout budget.
 * @req RHUSKY-CR-020
 **********************************************************************************************************************/
static r_husky_status_t r_husky_wait_for_command_budget(r_husky_t * const p_driver,
                                                        uint8_t expected_command,
                                                        r_husky_frame_t * const p_frame,
                                                        uint32_t * const p_budget_100us)
{
    r_husky_status_t status;
    uint32_t         attempts = 0U;

    if ((NULL == p_driver) || (NULL == p_frame) || (NULL == p_budget_100us))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    while ((attempts < R_HUSKY_WAIT_CMD_MAX_ATTEMPTS) && ((*p_budget_100us) > 0U))
    {
        status = r_husky_receive_frame_budget(p_driver, p_frame, p_budget_100us);

        if (R_HUSKY_STATUS_OK != status)
        {
            return status;
        }

        if (R_HUSKY_CMD_RETURN_BUSY == p_frame->command)
        {
            return R_HUSKY_STATUS_BUSY;
        }

        if (R_HUSKY_CMD_RETURN_NEED_PRO == p_frame->command)
        {
            return R_HUSKY_STATUS_NEED_PRO;
        }

        if (expected_command == p_frame->command)
        {
            return R_HUSKY_STATUS_OK;
        }

        attempts++;
    }

    return R_HUSKY_STATUS_PROTOCOL_ERROR;
}

/*******************************************************************************************************************//**
 * @brief Builds a command frame, flushes stale RX bytes, and writes the frame to UART.
 * @req RHUSKY-CR-015, RHUSKY-CR-018
 **********************************************************************************************************************/
static r_husky_status_t r_husky_send_command(r_husky_t * const p_driver,
                                             uint8_t command,
                                             uint8_t const * const p_payload,
                                             uint8_t payload_length)
{
    uint8_t frame[R_HUSKY_FRAME_MAX_SIZE];
    size_t  frame_length;

    if (NULL == p_driver)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    frame_length = r_husky_build_frame(command,
                                       p_payload,
                                       payload_length,
                                       frame,
                                       sizeof(frame));

    if (0U == frame_length)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    /* [RHUSKY-CR-018] Clear stale RX buffer and error flags prior to command transmit. */
    r_husky_flush_transport_rx(p_driver);
    return r_husky_transport_write(p_driver, frame, frame_length);
}

/*******************************************************************************************************************//**
 * @brief Transmits a command and waits for COMMAND_RETURN_OK acknowledgement.
 * @req RHUSKY-CR-020
 **********************************************************************************************************************/
static r_husky_status_t r_husky_command_wait_ok(r_husky_t * const p_driver,
                                                uint8_t command,
                                                uint8_t const * const p_payload,
                                                uint8_t payload_length)
{
    /* One shared timeout budget bounds all skipped-frame attempts instead of 8 x timeout_ms. */
    uint32_t budget_100us = r_husky_timeout_to_budget(p_driver->timeout_ms);

    return r_husky_command_wait_ok_budget(p_driver, command, p_payload, payload_length, &budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Sends a command and waits for COMMAND_RETURN_OK using the caller's shared timeout budget.
 * @req RHUSKY-CR-019, RHUSKY-CR-020
 **********************************************************************************************************************/
static r_husky_status_t r_husky_command_wait_ok_budget(r_husky_t * const p_driver,
                                                       uint8_t command,
                                                       uint8_t const * const p_payload,
                                                       uint8_t payload_length,
                                                       uint32_t * const p_budget_100us)
{
    r_husky_frame_t  frame;
    r_husky_status_t status;

    if ((NULL == p_driver) || (NULL == p_budget_100us))
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    status = r_husky_send_command(p_driver, command, p_payload, payload_length);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    return r_husky_wait_for_command_budget(p_driver, R_HUSKY_CMD_RETURN_OK, &frame, p_budget_100us);
}

/*******************************************************************************************************************//**
 * @brief Executes a result query: sends command, decodes RETURN_INFO, and receives all BLOCK/ARROW frames.
 * @req RHUSKY-CR-008, RHUSKY-CR-009, RHUSKY-CR-021
 **********************************************************************************************************************/
static r_husky_status_t r_husky_request_results(r_husky_t * const p_driver,
                                                uint8_t command,
                                                uint8_t const * const p_payload,
                                                uint8_t payload_length)
{
    r_husky_frame_t  frame;
    r_husky_status_t status;
    int16_t          expected_results;
    int16_t          index;
    bool             overflow = false;

    if (NULL == p_driver)
    {
        return R_HUSKY_STATUS_INVALID_ARGUMENT;
    }

    if (!p_driver->initialized)
    {
        return R_HUSKY_STATUS_NOT_INITIALIZED;
    }

    /* [RHUSKY-CR-021] Clear previous query results before issuing new request. */
    p_driver->result_count = 0U;
    memset(&p_driver->info, 0, sizeof(p_driver->info));

    status = r_husky_send_command(p_driver, command, p_payload, payload_length);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    status = r_husky_wait_for_command(p_driver, R_HUSKY_CMD_RETURN_INFO, &frame);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    status = r_husky_decode_info(p_driver, &frame);

    if (R_HUSKY_STATUS_OK != status)
    {
        return status;
    }

    expected_results = p_driver->info.result_count;

    if (expected_results < 0)
    {
        return R_HUSKY_STATUS_PROTOCOL_ERROR;
    }

    /* [RHUSKY-CR-021] Receive all expected BLOCK/ARROW frames; drain excess beyond R_HUSKY_MAX_RESULTS.
     * Bound the drain loop to R_HUSKY_MAX_RESULTS so a corrupted/hostile result_count (int16 up to 32767)
     * cannot block the caller for minutes waiting on per-frame timeouts. */
    if (expected_results > (int16_t) R_HUSKY_MAX_RESULTS)
    {
        overflow = true;
        expected_results = (int16_t) R_HUSKY_MAX_RESULTS;
    }

    for (index = 0; index < expected_results; index++)
    {
        status = r_husky_receive_frame(p_driver, &frame, p_driver->timeout_ms);

        if (R_HUSKY_STATUS_OK != status)
        {
            return status;
        }

        if (R_HUSKY_CMD_RETURN_BUSY == frame.command)
        {
            return R_HUSKY_STATUS_BUSY;
        }

        if (R_HUSKY_CMD_RETURN_NEED_PRO == frame.command)
        {
            return R_HUSKY_STATUS_NEED_PRO;
        }

        if ((R_HUSKY_CMD_RETURN_BLOCK != frame.command) &&
            (R_HUSKY_CMD_RETURN_ARROW != frame.command))
        {
            return R_HUSKY_STATUS_PROTOCOL_ERROR;
        }

        if (p_driver->result_count < R_HUSKY_MAX_RESULTS)
        {
            status = r_husky_decode_result(&frame, &p_driver->results[p_driver->result_count]);

            if (R_HUSKY_STATUS_OK != status)
            {
                return status;
            }

            p_driver->result_count++;
        }
        else
        {
            overflow = true;
        }
    }

    return overflow ? R_HUSKY_STATUS_OVERFLOW : R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Decodes the 10-byte COMMAND_RETURN_INFO payload into p_driver->info.
 * @req RHUSKY-CR-022
 **********************************************************************************************************************/
static r_husky_status_t r_husky_decode_info(r_husky_t * const p_driver,
                                            r_husky_frame_t const * const p_frame)
{
    if ((NULL == p_driver) ||
        (NULL == p_frame) ||
        (R_HUSKY_CMD_RETURN_INFO != p_frame->command) ||
        (R_HUSKY_INFO_PAYLOAD_SIZE != p_frame->payload_length))
    {
        return R_HUSKY_STATUS_PROTOCOL_ERROR;
    }

    p_driver->info.result_count     = r_husky_read_le_i16(&p_frame->payload[0]);
    p_driver->info.learned_id_count = r_husky_read_le_i16(&p_frame->payload[2]);
    p_driver->info.frame_number     = r_husky_read_le_i16(&p_frame->payload[4]);

    return R_HUSKY_STATUS_OK;
}

/*******************************************************************************************************************//**
 * @brief Decodes one 10-byte COMMAND_RETURN_BLOCK or COMMAND_RETURN_ARROW payload.
 * @req RHUSKY-CR-022
 **********************************************************************************************************************/
static r_husky_status_t r_husky_decode_result(r_husky_frame_t const * const p_frame,
                                              r_husky_result_t * const p_result)
{
    if ((NULL == p_frame) ||
        (NULL == p_result) ||
        (R_HUSKY_RESULT_PAYLOAD_SIZE != p_frame->payload_length))
    {
        return R_HUSKY_STATUS_PROTOCOL_ERROR;
    }

    if (R_HUSKY_CMD_RETURN_BLOCK == p_frame->command)
    {
        p_result->type                = R_HUSKY_RESULT_BLOCK;
        p_result->data.block.x_center = r_husky_read_le_i16(&p_frame->payload[0]);
        p_result->data.block.y_center = r_husky_read_le_i16(&p_frame->payload[2]);
        p_result->data.block.width    = r_husky_read_le_i16(&p_frame->payload[4]);
        p_result->data.block.height   = r_husky_read_le_i16(&p_frame->payload[6]);
        p_result->data.block.id       = r_husky_read_le_i16(&p_frame->payload[8]);
        return R_HUSKY_STATUS_OK;
    }

    if (R_HUSKY_CMD_RETURN_ARROW == p_frame->command)
    {
        p_result->type                = R_HUSKY_RESULT_ARROW;
        p_result->data.arrow.x_origin = r_husky_read_le_i16(&p_frame->payload[0]);
        p_result->data.arrow.y_origin = r_husky_read_le_i16(&p_frame->payload[2]);
        p_result->data.arrow.x_target = r_husky_read_le_i16(&p_frame->payload[4]);
        p_result->data.arrow.y_target = r_husky_read_le_i16(&p_frame->payload[6]);
        p_result->data.arrow.id       = r_husky_read_le_i16(&p_frame->payload[8]);
        return R_HUSKY_STATUS_OK;
    }

    return R_HUSKY_STATUS_PROTOCOL_ERROR;
}

/*******************************************************************************************************************//**
 * @brief FSP UART interrupt callback handling RX byte buffering, TX completion, and line error flags.
 * @req RHUSKY-CR-016
 **********************************************************************************************************************/
static void r_husky_uart_callback(uart_callback_args_t * p_args)
{
    r_husky_t * p_driver;
    uint16_t    next_head;

    if ((NULL == p_args) || (NULL == p_args->p_context))
    {
        return;
    }

    p_driver = (r_husky_t *) p_args->p_context;

    /* Ignore stray interrupts fired while the driver is closed or being torn down. */
    if (!p_driver->initialized)
    {
        return;
    }

    switch (p_args->event)
    {
        case UART_EVENT_RX_CHAR:
            next_head = (uint16_t) (p_driver->uart_rx_head + 1U);

            if (next_head >= R_HUSKY_UART_RX_RING_SIZE)
            {
                next_head = 0U;
            }

            if (next_head != p_driver->uart_rx_tail)
            {
                p_driver->uart_rx_ring[p_driver->uart_rx_head] = (uint8_t) p_args->data;
                p_driver->uart_rx_head                         = next_head;
            }
            else
            {
                p_driver->uart_rx_overflow = true;
                p_driver->uart_error       = true;
            }
            break;

        case UART_EVENT_TX_COMPLETE:
            p_driver->uart_tx_complete = true;
            break;

        case UART_EVENT_ERR_PARITY:
        case UART_EVENT_ERR_FRAMING:
        case UART_EVENT_ERR_OVERFLOW:
        case UART_EVENT_BREAK_DETECT:
            p_driver->uart_error = true;
            break;

        default:
            break;
    }
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_HUSKY)
 **********************************************************************************************************************/
