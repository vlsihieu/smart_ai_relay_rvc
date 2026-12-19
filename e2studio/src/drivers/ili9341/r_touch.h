/*******************************************************************************************************************//**
 * @file r_touch.h
 * @brief Public interface for the R_TOUCH GPIO bit-banged resistive touchscreen driver on Renesas RA6M5 FSP.
 *
 * @details
 * Communicates with an XPT2046-compatible resistive touch controller using direct FSP IOPORT GPIO bit-banging
 * (CLK, CS, MOSI, MISO, IRQ). Applies a 7-sample sorted trimmed-mean filter and hardware calibration transform.
 *
 * @req RDISP-CR-011, RDISP-CR-012, RDISP-CR-013, RDISP-CR-014, RDISP-CR-015
 **********************************************************************************************************************/

#ifndef R_TOUCH_H_
#define R_TOUCH_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "hal_data.h"
#include "bsp_pin_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_TOUCH R_TOUCH Resistive Touchscreen Driver
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RDISP-CR-011] FSP GPIO pin mappings for bit-banged touch controller interface. */
#define R_TOUCH_CLK_PIN              (RSPCKA_B_Pin)
#define R_TOUCH_CS_PIN               (SSLA0_B_Pin)
#define R_TOUCH_MISO_PIN             (MISOA_B_Pin)
#define R_TOUCH_MOSI_PIN             (MOSIA_B_Pin)
#define R_TOUCH_IRQ_PIN              (T_IRQ_Pin)

/** [RDISP-CR-011] XPT2046 axis conversion command bytes. */
#define R_TOUCH_CMD_RDY              (0x90U)
#define R_TOUCH_CMD_RDX              (0xD0U)

/** [RDISP-CR-011] Touch detection and acquisition status constants. */
#define R_TOUCH_NOT_PRESSED          (0U)
#define R_TOUCH_PRESSED              (1U)
#define R_TOUCH_DATA_NOISY           (0U)
#define R_TOUCH_DATA_OK              (1U)

/** [RDISP-CR-011, RDISP-CR-015] Resistive touch calibration constants for Smart Relay panel. */
#define R_TOUCH_X_OFFSET             (13U)
#define R_TOUCH_Y_OFFSET             (15U)
#define R_TOUCH_X_MAGNITUDE          (1.16F)
#define R_TOUCH_Y_MAGNITUDE          (1.16F)
#define R_TOUCH_X_TRANSLATION        (273U)
#define R_TOUCH_Y_TRANSLATION        (204U)

/** [RDISP-CR-011, RDISP-CR-014] 7-sample trimmed-mean filter parameters (averages sorted indices 2..4). */
#define R_TOUCH_SAMPLE_COUNT         (7U)
#define R_TOUCH_FILTER_FIRST_IDX     (2U)
#define R_TOUCH_FILTER_LAST_IDX      (4U)

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

uint16_t R_TOUCH_ReadRaw(void);
void     R_TOUCH_WriteCmd(uint8_t command);
uint8_t  R_TOUCH_ReadCoordinates(uint16_t p_coordinates[2]);
uint8_t  R_TOUCH_IsPressed(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_TOUCH)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_TOUCH_H_ */
