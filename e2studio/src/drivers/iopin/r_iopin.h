/*******************************************************************************************************************//**
 * @file r_iopin.h
 * @brief Public interface for the R_IOPIN 12-channel opto-isolated digital input driver on Renesas RA6M5 FSP.
 *
 * @details
 * Provides non-blocking GPIO polling, software debouncing, rising/falling edge detection, active-state bitmask
 * queries, and saturating pulse counting for the 12 PC847 optocoupler-isolated digital inputs (X1..X12) of the
 * Smart Relay v2 platform accessed via the Renesas FSP IOPORT interface.
 *
 * @req RIOPIN-CR-001, RIOPIN-CR-002, RIOPIN-CR-003
 **********************************************************************************************************************/

#ifndef R_IOPIN_H_
#define R_IOPIN_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "bsp_pin_cfg.h"
#include "r_ioport.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_IOPIN R_IOPIN 12-Channel Digital Input Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RIOPIN-CR-001] Number of optically isolated digital input channels supported (X1..X12). */
#define R_IOPIN_CHANNEL_COUNT        (12U)

/** [RIOPIN-CR-001] Bitmask covering all 12 valid digital input channels (bits 0..11). */
#define R_IOPIN_ALL_CHANNELS_MASK    (0x0FFFU)

/** [RIOPIN-CR-001] Converts a valid r_iopin_id_t index [0..11] to its bitmask position. */
#define R_IOPIN_CHANNEL_MASK(id)     ((uint16_t) ((uint32_t) 1UL << (uint32_t) (id)))

/**
 * [RIOPIN-CR-001] Hardware pin mappings for Smart Relay v2 (RA6M5 + PS2805-4 optocouplers).
 * Uses FSP-generated X1_Pin..X12_Pin symbols when present in bsp_pin_cfg.h; otherwise falls back to the exact
 * schematic port-pin constants (P511, P512, P513, P805, P003..P006, P102..P105).
 */
#ifdef X1_Pin
#define R_IOPIN_X1_PIN               (X1_Pin)
#else
#define R_IOPIN_X1_PIN               (BSP_IO_PORT_05_PIN_11)
#endif

#ifdef X2_Pin
#define R_IOPIN_X2_PIN               (X2_Pin)
#else
#define R_IOPIN_X2_PIN               (BSP_IO_PORT_05_PIN_12)
#endif

#ifdef X3_Pin
#define R_IOPIN_X3_PIN               (X3_Pin)
#else
#define R_IOPIN_X3_PIN               (BSP_IO_PORT_05_PIN_13)
#endif

#ifdef X4_Pin
#define R_IOPIN_X4_PIN               (X4_Pin)
#else
#define R_IOPIN_X4_PIN               (BSP_IO_PORT_08_PIN_05)
#endif

#ifdef X5_Pin
#define R_IOPIN_X5_PIN               (X5_Pin)
#else
#define R_IOPIN_X5_PIN               (BSP_IO_PORT_00_PIN_03)
#endif

#ifdef X6_Pin
#define R_IOPIN_X6_PIN               (X6_Pin)
#else
#define R_IOPIN_X6_PIN               (BSP_IO_PORT_00_PIN_04)
#endif

#ifdef X7_Pin
#define R_IOPIN_X7_PIN               (X7_Pin)
#else
#define R_IOPIN_X7_PIN               (BSP_IO_PORT_00_PIN_05)
#endif

#ifdef X8_Pin
#define R_IOPIN_X8_PIN               (X8_Pin)
#else
#define R_IOPIN_X8_PIN               (BSP_IO_PORT_00_PIN_06)
#endif

#ifdef X9_Pin
#define R_IOPIN_X9_PIN               (X9_Pin)
#else
#define R_IOPIN_X9_PIN               (BSP_IO_PORT_01_PIN_02)
#endif

#ifdef X10_Pin
#define R_IOPIN_X10_PIN              (X10_Pin)
#else
#define R_IOPIN_X10_PIN              (BSP_IO_PORT_01_PIN_03)
#endif

#ifdef X11_Pin
#define R_IOPIN_X11_PIN              (X11_Pin)
#else
#define R_IOPIN_X11_PIN              (BSP_IO_PORT_01_PIN_04)
#endif

#ifdef X12_Pin
#define R_IOPIN_X12_PIN              (X12_Pin)
#else
#define R_IOPIN_X12_PIN              (BSP_IO_PORT_01_PIN_05)
#endif

/** [RIOPIN-CR-002] Bitmask representing all valid non-zero R_IOPIN event flags. */
#define R_IOPIN_EVENT_VALID_MASK     ((uint32_t) R_IOPIN_EVENT_RISING | (uint32_t) R_IOPIN_EVENT_FALLING)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Logical digital input channel identifiers (X1 through X12).
 * @req RIOPIN-CR-001
 */
typedef enum e_r_iopin_id
{
    R_IOPIN_ID_X1  = 0U,  /**< Digital input X1  (RA6M5 P513, PC847 active-low). */
    R_IOPIN_ID_X2  = 1U,  /**< Digital input X2  (RA6M5 P512, PC847 active-low). */
    R_IOPIN_ID_X3  = 2U,  /**< Digital input X3  (RA6M5 P511, PC847 active-low). */
    R_IOPIN_ID_X4  = 3U,  /**< Digital input X4  (RA6M5 P805, PC847 active-low). */
    R_IOPIN_ID_X5  = 4U,  /**< Digital input X5  (RA6M5 P003, PC847 active-low). */
    R_IOPIN_ID_X6  = 5U,  /**< Digital input X6  (RA6M5 P004, PC847 active-low). */
    R_IOPIN_ID_X7  = 6U,  /**< Digital input X7  (RA6M5 P005, PC847 active-low). */
    R_IOPIN_ID_X8  = 7U,  /**< Digital input X8  (RA6M5 P006, PC847 active-low). */
    R_IOPIN_ID_X9  = 8U,  /**< Digital input X9  (RA6M5 P102, PC847 active-low). */
    R_IOPIN_ID_X10 = 9U,  /**< Digital input X10 (RA6M5 P103, PC847 active-low). */
    R_IOPIN_ID_X11 = 10U, /**< Digital input X11 (RA6M5 P104, PC847 active-low). */
    R_IOPIN_ID_X12 = 11U, /**< Digital input X12 (RA6M5 P105, PC847 active-low). */
    R_IOPIN_ID_MAX = 12U  /**< Sentinel value equal to R_IOPIN_CHANNEL_COUNT. */
} r_iopin_id_t;

/**
 * @brief Bitmask-encoded debounced edge transition flags for one digital input channel.
 * @req RIOPIN-CR-002
 */
typedef enum e_r_iopin_event
{
    R_IOPIN_EVENT_NONE    = 0x00U, /**< No edge transition pending. */
    R_IOPIN_EVENT_RISING  = 0x01U, /**< Debounced transition from inactive to active. */
    R_IOPIN_EVENT_FALLING = 0x02U  /**< Debounced transition from active to inactive. */
} r_iopin_event_t;

/**
 * @brief GPIO pin and electrical polarity configuration for one digital input channel.
 * @req RIOPIN-CR-003
 */
typedef struct st_r_iopin_pin_cfg
{
    bsp_io_port_pin_t pin;          /**< FSP/BSP GPIO port-pin identifier. */
    bsp_io_level_t    active_level; /**< Electrical level representing logical active state (LOW for PC847). */
} r_iopin_pin_cfg_t;

/**
 * @brief Driver configuration structure for R_IOPIN_Open().
 * @note  The pointed configuration structure and p_pins array must remain valid in memory until R_IOPIN_Close().
 * @req RIOPIN-CR-003
 */
typedef struct st_r_iopin_cfg
{
    r_iopin_pin_cfg_t const * p_pins;           /**< Pointer to array of R_IOPIN_ID_MAX pin entries. */
    uint32_t                  channel_count;    /**< Number of entries in p_pins (must equal R_IOPIN_ID_MAX). */
    uint32_t                  debounce_time_ms; /**< Debounce interval in ms (must be > 0U). */
} r_iopin_cfg_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t R_IOPIN_Open(r_iopin_cfg_t const * const p_cfg);
fsp_err_t R_IOPIN_Close(void);
fsp_err_t R_IOPIN_Process(uint32_t elapsed_ms);
fsp_err_t R_IOPIN_Read(r_iopin_id_t channel_id, bool * const p_active);
fsp_err_t R_IOPIN_ReadRaw(r_iopin_id_t channel_id, bool * const p_active);
fsp_err_t R_IOPIN_ReadMask(uint16_t * const p_active_mask);
fsp_err_t R_IOPIN_EventGet(r_iopin_id_t channel_id, r_iopin_event_t event, bool * const p_detected);
fsp_err_t R_IOPIN_EventsGet(r_iopin_id_t channel_id, uint32_t * const p_events);
fsp_err_t R_IOPIN_EventsClear(r_iopin_id_t channel_id);
fsp_err_t R_IOPIN_PulseCountGet(r_iopin_id_t channel_id, uint32_t * const p_count, bool reset_after_read);

/*******************************************************************************************************************//**
 * @} (end defgroup R_IOPIN)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_IOPIN_H_ */
