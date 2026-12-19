/*******************************************************************************************************************//**
 * @file r_iopin_service.h
 * @brief Public interface for the non-blocking R_IOPIN_SVC 12-channel digital input service.
 *
 * @details
 * Owns Smart Relay v2 board pin configuration, aggregates debounced states and rising/falling edges across all
 * 12 channels into compact 16-bit masks, supports optional per-channel logical inversion for NC/NO sensors, and
 * enforces strict layered access without any debug-print or blocking-delay dependency.
 *
 * @req RIOPIN-CR-019, RIOPIN-CR-020, RIOPIN-CR-021, RIOPIN-CR-022, RIOPIN-CR-023, RIOPIN-CR-024, RIOPIN-CR-025
 **********************************************************************************************************************/

#ifndef R_IOPIN_SERVICE_H_
#define R_IOPIN_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "r_iopin.h"
#include "r_iopin_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_IOPIN_SVC R_IOPIN Digital Input Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Aggregated 12-channel digital input snapshot returned after each R_IOPIN_SVC_Process() cycle.
 * @req RIOPIN-CR-020, RIOPIN-CR-022
 */
typedef struct st_r_iopin_svc_output
{
    uint16_t active_mask;  /**< Debounced logical state mask after invert_mask applied (bit 0=X1 .. bit 11=X12). */
    uint16_t rising_mask;  /**< Channels with logical inactive -> active transition this cycle. */
    uint16_t falling_mask; /**< Channels with logical active -> inactive transition this cycle. */
    uint16_t changed_mask; /**< Bitwise OR of rising_mask and falling_mask. */
} r_iopin_svc_output_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_IOPIN_SVC_Init(void);
fsp_err_t R_IOPIN_SVC_Close(void);
bool      R_IOPIN_SVC_IsReady(void);
fsp_err_t R_IOPIN_SVC_Process(uint32_t elapsed_ms, r_iopin_svc_output_t * const p_output);
fsp_err_t R_IOPIN_SVC_GetStateMask(uint16_t * const p_active_mask);
fsp_err_t R_IOPIN_SVC_SetInvertMask(uint16_t invert_mask);
fsp_err_t R_IOPIN_SVC_GetPulseCount(r_iopin_id_t channel_id, uint32_t * const p_count, bool reset_after_read);

/*******************************************************************************************************************//**
 * @} (end defgroup R_IOPIN_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_IOPIN_SERVICE_H_ */
