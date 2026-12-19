/*******************************************************************************************************************//**
 * @file r_touch.c
 * @brief Implementation of the R_TOUCH GPIO bit-banged resistive touchscreen driver on Renesas RA6M5 FSP.
 *
 * @req RDISP-CR-011, RDISP-CR-012, RDISP-CR-013, RDISP-CR-014, RDISP-CR-015
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "r_ioport.h"
#include "r_touch.h"

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void     r_touch_gpio_write(bsp_io_port_pin_t pin, bsp_io_level_t level);
static uint8_t  r_touch_gpio_read(bsp_io_port_pin_t pin);
static uint16_t r_touch_filter_samples(uint16_t samples[R_TOUCH_SAMPLE_COUNT]);
static uint16_t r_touch_float_to_u16(float value);

/*******************************************************************************************************************//**
 * @addtogroup R_TOUCH
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Shifts in one 16-bit raw ADC word from R_TOUCH_MISO_PIN using 16 software clock cycles.
 * @req RDISP-CR-012
 **********************************************************************************************************************/
uint16_t R_TOUCH_ReadRaw(void)
{
    uint8_t  bit_count = 16U;
    uint16_t value     = 0U;

    while (bit_count > 0U)
    {
        value <<= 1U;

        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_HIGH);
        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_LOW);

        if (0U != r_touch_gpio_read(R_TOUCH_MISO_PIN))
        {
            value++;
        }

        bit_count--;
    }

    return value;
}

/*******************************************************************************************************************//**
 * @brief Shifts out one 8-bit command byte MSB-first on R_TOUCH_MOSI_PIN.
 * @req RDISP-CR-012
 **********************************************************************************************************************/
void R_TOUCH_WriteCmd(uint8_t command)
{
    uint8_t bit_count = 8U;

    r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_LOW);

    while (bit_count > 0U)
    {
        if (0U != (command & 0x80U))
        {
            r_touch_gpio_write(R_TOUCH_MOSI_PIN, BSP_IO_LEVEL_HIGH);
        }
        else
        {
            r_touch_gpio_write(R_TOUCH_MOSI_PIN, BSP_IO_LEVEL_LOW);
        }

        command <<= 1U;

        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_HIGH);
        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_LOW);

        bit_count--;
    }
}

/*******************************************************************************************************************//**
 * @brief Acquires 7 raw X/Y pairs, applies trimmed-mean filtering, and outputs calibrated coordinates.
 *
 * @req RDISP-CR-014, RDISP-CR-015
 *
 * @param[out] p_coordinates Two-element destination array: [0] = X, [1] = Y.
 *
 * @retval R_TOUCH_DATA_OK    All 7 samples collected cleanly while touch remained active.
 * @retval R_TOUCH_DATA_NOISY Pointer is NULL or touch was released before acquisition finished.
 **********************************************************************************************************************/
uint8_t R_TOUCH_ReadCoordinates(uint16_t p_coordinates[2])
{
    uint16_t x_samples[R_TOUCH_SAMPLE_COUNT];
    uint16_t y_samples[R_TOUCH_SAMPLE_COUNT];
    uint16_t raw_x;
    uint16_t raw_y;
    uint32_t sample_idx;
    float    cal_x;
    float    cal_y;

    /* [RDISP-CR-015] Guard NULL destination buffer. */
    if (NULL == p_coordinates)
    {
        return R_TOUCH_DATA_NOISY;
    }

    p_coordinates[0] = 0U;
    p_coordinates[1] = 0U;

    /* Idle bus state prior to sampling. */
    r_touch_gpio_write(R_TOUCH_CLK_PIN,  BSP_IO_LEVEL_HIGH);
    r_touch_gpio_write(R_TOUCH_MOSI_PIN, BSP_IO_LEVEL_HIGH);
    r_touch_gpio_write(R_TOUCH_CS_PIN,   BSP_IO_LEVEL_HIGH);

    if (0U != r_touch_gpio_read(R_TOUCH_IRQ_PIN))
    {
        return R_TOUCH_DATA_NOISY;
    }

    r_touch_gpio_write(R_TOUCH_CS_PIN, BSP_IO_LEVEL_LOW);

    for (sample_idx = 0U; sample_idx < R_TOUCH_SAMPLE_COUNT; sample_idx++)
    {
        if (0U != r_touch_gpio_read(R_TOUCH_IRQ_PIN))
        {
            r_touch_gpio_write(R_TOUCH_CS_PIN, BSP_IO_LEVEL_HIGH);
            return R_TOUCH_DATA_NOISY;
        }

        R_TOUCH_WriteCmd(R_TOUCH_CMD_RDY);
        y_samples[sample_idx] = R_TOUCH_ReadRaw();

        R_TOUCH_WriteCmd(R_TOUCH_CMD_RDX);
        x_samples[sample_idx] = R_TOUCH_ReadRaw();
    }

    r_touch_gpio_write(R_TOUCH_CS_PIN, BSP_IO_LEVEL_HIGH);

    /* Reject release occurring immediately after final sample. */
    if (0U != r_touch_gpio_read(R_TOUCH_IRQ_PIN))
    {
        return R_TOUCH_DATA_NOISY;
    }

    /* [RDISP-CR-014] Apply trimmed-mean filter rejecting 2 lowest and 2 highest samples. */
    raw_x = r_touch_filter_samples(x_samples);
    raw_y = r_touch_filter_samples(y_samples);

    /* [RDISP-CR-015] Preserve legacy unsigned 16-bit inversion and linear calibration transform. */
    raw_x = (uint16_t) (0U - raw_x);
    raw_y = (uint16_t) (0U - raw_y);

    cal_x = ((240.0F - ((float) raw_x / (float) R_TOUCH_X_TRANSLATION)) - (float) R_TOUCH_X_OFFSET) * R_TOUCH_X_MAGNITUDE;
    cal_y = (((float) raw_y / (float) R_TOUCH_Y_TRANSLATION) - (float) R_TOUCH_Y_OFFSET) * R_TOUCH_Y_MAGNITUDE;

    /* Extend the legacy calibration span to the 480x320 3.5" panel (see r_touch.h, OPEN-009). */
    cal_x *= R_TOUCH_X_OUTPUT_SCALE;
    cal_y *= R_TOUCH_Y_OUTPUT_SCALE;

    p_coordinates[0] = r_touch_float_to_u16(cal_x);
    p_coordinates[1] = r_touch_float_to_u16(cal_y);

    return R_TOUCH_DATA_OK;
}

/*******************************************************************************************************************//**
 * @brief Checks active-low R_TOUCH_IRQ_PIN state.
 * @req RDISP-CR-013
 **********************************************************************************************************************/
uint8_t R_TOUCH_IsPressed(void)
{
    return (0U == r_touch_gpio_read(R_TOUCH_IRQ_PIN)) ? R_TOUCH_PRESSED : R_TOUCH_NOT_PRESSED;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Drives one touchscreen GPIO output pin via FSP IOPORT.
 * @req RDISP-CR-012
 **********************************************************************************************************************/
static void r_touch_gpio_write(bsp_io_port_pin_t pin, bsp_io_level_t level)
{
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, pin, level);
}

/*******************************************************************************************************************//**
 * @brief Reads one touchscreen GPIO input pin via FSP IOPORT (returns 0U on read error or LOW).
 * @req RDISP-CR-012, RDISP-CR-013
 **********************************************************************************************************************/
static uint8_t r_touch_gpio_read(bsp_io_port_pin_t pin)
{
    bsp_io_level_t level = BSP_IO_LEVEL_LOW;

    if (FSP_SUCCESS != R_IOPORT_PinRead(&g_ioport_ctrl, pin, &level))
    {
        return 0U;
    }

    return (BSP_IO_LEVEL_HIGH == level) ? 1U : 0U;
}

/*******************************************************************************************************************//**
 * @brief Sorts 7 samples via insertion sort and returns the mean of middle indices [2..4].
 * @req RDISP-CR-014
 **********************************************************************************************************************/
static uint16_t r_touch_filter_samples(uint16_t samples[R_TOUCH_SAMPLE_COUNT])
{
    uint32_t sum = 0U;
    uint32_t index;
    uint32_t inner;
    uint16_t temp;

    for (index = 1U; index < R_TOUCH_SAMPLE_COUNT; index++)
    {
        temp  = samples[index];
        inner = index;

        while ((inner > 0U) && (samples[inner - 1U] > temp))
        {
            samples[inner] = samples[inner - 1U];
            inner--;
        }

        samples[inner] = temp;
    }

    for (index = R_TOUCH_FILTER_FIRST_IDX; index <= R_TOUCH_FILTER_LAST_IDX; index++)
    {
        sum += samples[index];
    }

    return (uint16_t) (sum / ((R_TOUCH_FILTER_LAST_IDX - R_TOUCH_FILTER_FIRST_IDX) + 1U));
}

/*******************************************************************************************************************//**
 * @brief Safely converts a calibrated float coordinate to uint16_t without negative-cast UB.
 * @req RDISP-CR-015
 **********************************************************************************************************************/
static uint16_t r_touch_float_to_u16(float value)
{
    if (value <= 0.0F)
    {
        return 0U;
    }

    if (value >= 65535.0F)
    {
        return 65535U;
    }

    return (uint16_t) value;
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_TOUCH)
 **********************************************************************************************************************/
