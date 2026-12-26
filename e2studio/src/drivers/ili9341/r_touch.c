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
#include <string.h>
#include "r_ioport.h"
#include "r_touch.h"
#include "r_storage_flash.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_touch_cal_record
{
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    float    ax;
    float    bx;
    float    cx;
    float    ay;
    float    by;
    float    cy;
    uint32_t crc;
} r_touch_cal_record_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static void     r_touch_gpio_write(bsp_io_port_pin_t pin, bsp_io_level_t level);
static uint8_t  r_touch_gpio_read(bsp_io_port_pin_t pin);
static void     r_touch_clk_delay(void);
static uint16_t r_touch_filter_samples(uint16_t samples[R_TOUCH_SAMPLE_COUNT]);
static uint16_t r_touch_float_to_u16(float value);
static uint32_t r_touch_cal_crc(r_touch_cal_record_t const * p_rec);

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static bool  s_cal_custom;
static float s_cal_ax;
static float s_cal_bx;
static float s_cal_cx;
static float s_cal_ay;
static float s_cal_by;
static float s_cal_cy;

/* Compact calibration record must fit one 64-byte Data Flash block (36 bytes currently). */
typedef char r_touch_cal_record_fits[(sizeof(r_touch_cal_record_t) <= R_STORAGE_FLASH_BLOCK_SIZE) ? 1 : -1];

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
        r_touch_clk_delay();
        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_LOW);
        r_touch_clk_delay();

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
        r_touch_clk_delay();
        r_touch_gpio_write(R_TOUCH_CLK_PIN, BSP_IO_LEVEL_LOW);
        r_touch_clk_delay();

        bit_count--;
    }
}

/*******************************************************************************************************************//**
 * @brief Acquires 7 raw X/Y pairs and returns the trimmed-mean filtered raw values (no calibration applied).
 *
 * @req RDISP-CR-014, RDISP-CR-015
 *
 * @param[out] p_raw Two-element destination array: [0] = raw X, [1] = raw Y.
 * @retval R_TOUCH_DATA_OK    All 7 samples collected cleanly while touch remained active.
 * @retval R_TOUCH_DATA_NOISY Pointer is NULL or touch was released before acquisition finished.
 **********************************************************************************************************************/
uint8_t R_TOUCH_ReadRawCoordinates(uint16_t p_raw[2])
{
    uint16_t x_samples[R_TOUCH_SAMPLE_COUNT];
    uint16_t y_samples[R_TOUCH_SAMPLE_COUNT];
    uint32_t sample_idx;

    if (NULL == p_raw)
    {
        return R_TOUCH_DATA_NOISY;
    }

    p_raw[0] = 0U;
    p_raw[1] = 0U;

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
    p_raw[0] = r_touch_filter_samples(x_samples);
    p_raw[1] = r_touch_filter_samples(y_samples);

    return R_TOUCH_DATA_OK;
}

/*******************************************************************************************************************//**
 * @brief Reads filtered touch coordinates, applying the stored 4-corner affine calibration when available.
 *
 * @req RDISP-CR-014, RDISP-CR-015
 *
 * @param[out] p_coordinates Two-element destination array: [0] = X, [1] = Y.
 * @retval R_TOUCH_DATA_OK    All 7 samples collected cleanly while touch remained active.
 * @retval R_TOUCH_DATA_NOISY Pointer is NULL or touch was released before acquisition finished.
 **********************************************************************************************************************/
uint8_t R_TOUCH_ReadCoordinates(uint16_t p_coordinates[2])
{
    uint16_t raw[2];
    uint16_t raw_x;
    uint16_t raw_y;
    float    cal_x;
    float    cal_y;

    /* [RDISP-CR-015] Guard NULL destination buffer. */
    if (NULL == p_coordinates)
    {
        return R_TOUCH_DATA_NOISY;
    }

    p_coordinates[0] = 0U;
    p_coordinates[1] = 0U;

    if (R_TOUCH_DATA_OK != R_TOUCH_ReadRawCoordinates(raw))
    {
        return R_TOUCH_DATA_NOISY;
    }

    if (s_cal_custom)
    {
        cal_x = (s_cal_ax * (float) raw[0]) + (s_cal_bx * (float) raw[1]) + s_cal_cx;
        cal_y = (s_cal_ay * (float) raw[0]) + (s_cal_by * (float) raw[1]) + s_cal_cy;
    }
    else
    {
        /* [RDISP-CR-015] Fallback: preserve the legacy unsigned 16-bit inversion and factory transform. */
        raw_x = (uint16_t) (0U - raw[0]);
        raw_y = (uint16_t) (0U - raw[1]);

        cal_x = ((240.0F - ((float) raw_x / (float) R_TOUCH_X_TRANSLATION)) - (float) R_TOUCH_X_OFFSET) * R_TOUCH_X_MAGNITUDE;
        cal_y = (((float) raw_y / (float) R_TOUCH_Y_TRANSLATION) - (float) R_TOUCH_Y_OFFSET) * R_TOUCH_Y_MAGNITUDE;

        /* Extend the legacy calibration span to the 480x320 3.5" panel (see r_touch.h, OPEN-009). */
        cal_x *= R_TOUCH_X_OUTPUT_SCALE;
        cal_y *= R_TOUCH_Y_OUTPUT_SCALE;
    }

    p_coordinates[0] = r_touch_float_to_u16(cal_x);
    p_coordinates[1] = r_touch_float_to_u16(cal_y);

    return R_TOUCH_DATA_OK;
}

/*******************************************************************************************************************//**
 * @brief Solves a 4-corner affine calibration (handles axis swap/inversion) and applies it in RAM.
 *
 * Corner order: [0] top-left, [1] top-right, [2] bottom-left, [3] bottom-right.
 *
 * @req RDISP-CR-015
 **********************************************************************************************************************/
bool R_TOUCH_CalibrationApply(uint16_t const p_raw[4][2], uint16_t const p_target[4][2])
{
    float p0x;
    float p0y;
    float dxx;
    float dxy;
    float dyx;
    float dyy;
    float det;
    float adet;
    float sx;
    float sy;

    if ((NULL == p_raw) || (NULL == p_target))
    {
        return false;
    }

    /* Average horizontal vector (top-left->top-right, bottom-left->bottom-right). */
    dxx = (((float) p_raw[1][0] + (float) p_raw[3][0]) -
           ((float) p_raw[0][0] + (float) p_raw[2][0])) * 0.5F;
    dxy = (((float) p_raw[1][1] + (float) p_raw[3][1]) -
           ((float) p_raw[0][1] + (float) p_raw[2][1])) * 0.5F;
    /* Average vertical vector (top-left->bottom-left, top-right->bottom-right). */
    dyx = (((float) p_raw[2][0] + (float) p_raw[3][0]) -
           ((float) p_raw[0][0] + (float) p_raw[1][0])) * 0.5F;
    dyy = (((float) p_raw[2][1] + (float) p_raw[3][1]) -
           ((float) p_raw[0][1] + (float) p_raw[1][1])) * 0.5F;

    sx = (float) ((int32_t) p_target[1][0] - (int32_t) p_target[0][0]);
    sy = (float) ((int32_t) p_target[2][1] - (int32_t) p_target[0][1]);

    det  = (dxx * dyy) - (dxy * dyx);
    adet = (det < 0.0F) ? (-det) : det;

    /* Reject collapsed/degenerate corner samples. */
    if ((adet < 10000.0F) || (sx <= 0.0F) || (sy <= 0.0F))
    {
        return false;
    }

    p0x = (float) p_raw[0][0];
    p0y = (float) p_raw[0][1];

    /* raw = p0 + u*(dxx,dxy) + v*(dyx,dyy); u -> X target span, v -> Y target span. */
    s_cal_ax = (dyy / det) * sx;
    s_cal_bx = (-dyx / det) * sx;
    s_cal_cx = (float) p_target[0][0] - (s_cal_ax * p0x) - (s_cal_bx * p0y);
    s_cal_ay = (-dxy / det) * sy;
    s_cal_by = (dxx / det) * sy;
    s_cal_cy = (float) p_target[0][1] - (s_cal_ay * p0x) - (s_cal_by * p0y);
    s_cal_custom = true;

    APP_PRINT("[DISP][TOUCH] cal applied: raw TL(%u,%u) TR(%u,%u) BL(%u,%u) BR(%u,%u)\r\n",
              (unsigned int) p_raw[0][0], (unsigned int) p_raw[0][1],
              (unsigned int) p_raw[1][0], (unsigned int) p_raw[1][1],
              (unsigned int) p_raw[2][0], (unsigned int) p_raw[2][1],
              (unsigned int) p_raw[3][0], (unsigned int) p_raw[3][1]);
    return true;
}

/*******************************************************************************************************************//**
 * @brief Saves the active affine calibration to the reserved Data Flash block and verifies readback.
 **********************************************************************************************************************/
bool R_TOUCH_CalibrationSave(void)
{
    r_touch_cal_record_t rec;
    r_touch_cal_record_t verify;

    if (!s_cal_custom)
    {
        return false;
    }

    if (!R_STORAGE_FLASH_IsReady())
    {
        if (!R_STORAGE_FLASH_Open())
        {
            APP_PRINT("[DISP][TOUCH] cal save failed: flash not ready\r\n");
            return false;
        }
    }

    (void) memset(&rec, 0, sizeof(rec));
    (void) memset(&verify, 0, sizeof(verify));
    rec.magic   = R_TOUCH_CAL_MAGIC;
    rec.version = (uint16_t) R_TOUCH_CAL_VERSION;
    rec.ax      = s_cal_ax;
    rec.bx      = s_cal_bx;
    rec.cx      = s_cal_cx;
    rec.ay      = s_cal_ay;
    rec.by      = s_cal_by;
    rec.cy      = s_cal_cy;
    rec.crc     = r_touch_cal_crc(&rec);

    if ((!R_STORAGE_FLASH_EraseBlock(R_TOUCH_CAL_FLASH_OFFSET)) ||
        (!R_STORAGE_FLASH_Write(R_TOUCH_CAL_FLASH_OFFSET, &rec, (uint32_t) sizeof(rec))))
    {
        APP_PRINT("[DISP][TOUCH] cal save failed: flash write error\r\n");
        return false;
    }

    if ((!R_STORAGE_FLASH_Read(R_TOUCH_CAL_FLASH_OFFSET, &verify, (uint32_t) sizeof(verify))) ||
        (0 != memcmp(&rec, &verify, sizeof(rec))))
    {
        APP_PRINT("[DISP][TOUCH] cal save failed: verify mismatch\r\n");
        return false;
    }

    APP_PRINT("[DISP][TOUCH] cal saved to Data Flash 0x%08lX\r\n",
              (unsigned long) (R_STORAGE_FLASH_BASE_ADDR + R_TOUCH_CAL_FLASH_OFFSET));
    return true;
}

/*******************************************************************************************************************//**
 * @brief Loads and validates the affine calibration from the reserved Data Flash block.
 **********************************************************************************************************************/
bool R_TOUCH_CalibrationLoad(void)
{
    r_touch_cal_record_t rec;

    (void) memset(&rec, 0, sizeof(rec));

    if (!R_STORAGE_FLASH_IsReady())
    {
        if (!R_STORAGE_FLASH_Open())
        {
            return false;
        }
    }

    if (!R_STORAGE_FLASH_Read(R_TOUCH_CAL_FLASH_OFFSET, &rec, (uint32_t) sizeof(rec)))
    {
        return false;
    }
    if ((rec.magic != R_TOUCH_CAL_MAGIC) || (rec.version != (uint16_t) R_TOUCH_CAL_VERSION) ||
        (rec.crc != r_touch_cal_crc(&rec)))
    {
        return false;
    }

    s_cal_ax     = rec.ax;
    s_cal_bx     = rec.bx;
    s_cal_cx     = rec.cx;
    s_cal_ay     = rec.ay;
    s_cal_by     = rec.by;
    s_cal_cy     = rec.cy;
    s_cal_custom = true;

    APP_PRINT("[DISP][TOUCH] cal loaded from Data Flash\r\n");
    return true;
}

/*******************************************************************************************************************//**
 * @brief Clears the stored calibration block and drops the RAM calibration (back to compiled legacy transform).
 **********************************************************************************************************************/
bool R_TOUCH_CalibrationClear(void)
{
    bool erased = false;

    R_TOUCH_CalibrationReset();

    if (!R_STORAGE_FLASH_IsReady())
    {
        if (!R_STORAGE_FLASH_Open())
        {
            return false;
        }
    }

    erased = R_STORAGE_FLASH_EraseBlock(R_TOUCH_CAL_FLASH_OFFSET);
    if (erased)
    {
        APP_PRINT("[DISP][TOUCH] cal cleared at Data Flash 0x%08lX\r\n",
                  (unsigned long) (R_STORAGE_FLASH_BASE_ADDR + R_TOUCH_CAL_FLASH_OFFSET));
    }
    else
    {
        APP_PRINT("[DISP][TOUCH] cal clear failed: flash erase error\r\n");
    }
    return erased;
}

/*******************************************************************************************************************//**
 * @brief Drops the runtime calibration and falls back to the compiled legacy transform.
 **********************************************************************************************************************/
void R_TOUCH_CalibrationReset(void)
{
    s_cal_custom = false;
    s_cal_ax     = 0.0F;
    s_cal_bx     = 0.0F;
    s_cal_cx     = 0.0F;
    s_cal_ay     = 0.0F;
    s_cal_by     = 0.0F;
    s_cal_cy     = 0.0F;
}

/*******************************************************************************************************************//**
 * @brief Returns true when a 4-corner affine calibration is active.
 **********************************************************************************************************************/
bool R_TOUCH_CalibrationIsCustom(void)
{
    return s_cal_custom;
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

static void r_touch_clk_delay(void)
{
    R_BSP_SoftwareDelay(R_TOUCH_CLK_DELAY_US, BSP_DELAY_UNITS_MICROSECONDS);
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
 * @brief CRC-32 (IEEE 802.3) over the calibration record fields preceding the crc member.
 **********************************************************************************************************************/
static uint32_t r_touch_cal_crc(r_touch_cal_record_t const * p_rec)
{
    uint8_t const * bytes = (uint8_t const *) p_rec;
    size_t          len   = offsetof(r_touch_cal_record_t, crc);
    uint32_t        crc   = 0xFFFFFFFFUL;
    size_t          i;

    for (i = 0U; i < len; i++)
    {
        uint32_t const b = (uint32_t) bytes[i];
        uint32_t       bit;

        crc ^= b;
        for (bit = 0U; bit < 8U; bit++)
        {
            if (0U != (crc & 1UL))
            {
                crc = (crc >> 1U) ^ 0xEDB88320UL;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return (crc ^ 0xFFFFFFFFUL);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_TOUCH)
 **********************************************************************************************************************/
