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
#include "r_ili9341.h"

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

/** [RDISP-CR-011] XPT2046 command bytes. */
#define R_TOUCH_CMD_RDY              (0x90U)
#define R_TOUCH_CMD_RDX              (0xD0U)

/**
 * Bit-bang half-cycle delay in microseconds. With ICLK raised to 160 MHz the direct IOPORT toggles became too fast
 * for XPT2046 timing; 1 us keeps SCLK around 500 kHz (XPT2046 max ~2.5 MHz) and costs < 1 ms per coordinate read.
 */
#ifndef R_TOUCH_CLK_DELAY_US
#define R_TOUCH_CLK_DELAY_US         (1U)
#endif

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

/** 4-corner calibration record stored in the reserved last Data Flash block (0x08001800). */
#define R_TOUCH_CAL_FLASH_OFFSET     (0x1800UL)
#define R_TOUCH_CAL_MAGIC            (0x4C414354UL) /**< 'TCAL' little-endian bytes. */
#define R_TOUCH_CAL_VERSION          (2U)
#define R_TOUCH_CAL_POINT_COUNT      (4U)

/*
 * Output coordinate scale for the fitted panel.
 * The legacy formulas above were derived on the old 2.8" panel (nominal ~240 x ~320 raw span).
 * For the 2.8" ILI9341 320x240 panel keep 1.0; for a 3.5" 480x320 module extend X to 480 pixels.
 * Touch is OPEN-009 (bench recalibration, 4 corners): tweak the two factors below if needed.
 */
#if (R_LCD_CTRL_ILI9341 == R_LCD_CONTROLLER)
#ifndef R_TOUCH_X_OUTPUT_SCALE
#define R_TOUCH_X_OUTPUT_SCALE       (1.0F)
#endif
#ifndef R_TOUCH_Y_OUTPUT_SCALE
#define R_TOUCH_Y_OUTPUT_SCALE       (1.0F)
#endif
#else
#ifndef R_TOUCH_X_OUTPUT_SCALE
#define R_TOUCH_X_OUTPUT_SCALE       (2.0F)
#endif
#ifndef R_TOUCH_Y_OUTPUT_SCALE
#define R_TOUCH_Y_OUTPUT_SCALE       (1.0F)
#endif
#endif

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
uint8_t  R_TOUCH_ReadRawCoordinates(uint16_t p_raw[2]);
uint8_t  R_TOUCH_IsPressed(void);

/**
 * @brief Applies and persists a 4-corner affine touch calibration.
 *
 * Corner order is top-left, top-right, bottom-left, bottom-right.  The raw samples are the filtered
 * values returned by R_TOUCH_ReadRawCoordinates(); they can use any controller framing/orientation
 * (axis swap and inversion are solved by the affine transform).
 */
bool     R_TOUCH_CalibrationApply(uint16_t const p_raw[4][2], uint16_t const p_target[4][2]);
bool     R_TOUCH_CalibrationSave(void);
bool     R_TOUCH_CalibrationLoad(void);
bool     R_TOUCH_CalibrationClear(void);
void     R_TOUCH_CalibrationReset(void);
bool     R_TOUCH_CalibrationIsCustom(void);

/*******************************************************************************************************************//**
 * @} (end defgroup R_TOUCH)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_TOUCH_H_ */
