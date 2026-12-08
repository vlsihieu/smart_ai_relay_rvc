/*******************************************************************************************************************//**
 * @file r_ili9341.c
 * @brief Implementation of the R_ILI9341 TFT LCD driver using Renesas FSP SPI and IOPORT interfaces.
 *
 * @details
 * Implements blocking callback-synchronized SPI transport, hardware/software reset, full ILI9341 register
 * configuration, orientation management, GRAM address-window setup, RGB565 burst/stream transfers with guaranteed
 * CS deselection on error, and clipped primitive drawing operations.
 *
 * @req RDISP-CR-001, RDISP-CR-002, RDISP-CR-003, RDISP-CR-004, RDISP-CR-005,
 *      RDISP-CR-006, RDISP-CR-007, RDISP-CR-008, RDISP-CR-009, RDISP-CR-010
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "r_ioport.h"
#include "r_spi.h"
#include "r_ili9341.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_ILI9341_CMD_SWRESET        (0x01U)
#define R_ILI9341_CMD_SLPOUT         (0x11U)
#define R_ILI9341_CMD_GAMMASET       (0x26U)
#define R_ILI9341_CMD_DISPON         (0x29U)
#define R_ILI9341_CMD_CASET          (0x2AU)
#define R_ILI9341_CMD_PASET          (0x2BU)
#define R_ILI9341_CMD_RAMWR          (0x2CU)
#define R_ILI9341_CMD_MADCTL         (0x36U)
#define R_ILI9341_CMD_PIXFMT         (0x3AU)

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static fsp_err_t r_ili9341_write_cmd_seq(uint8_t cmd, uint8_t const * const p_data, uint32_t len);
static fsp_err_t r_ili9341_cs_select(void);
static fsp_err_t r_ili9341_cs_deselect(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static volatile bool     g_r_ili9341_spi_done   = false;
static volatile bool     g_r_ili9341_spi_error  = false;
static volatile uint16_t g_r_ili9341_width      = R_ILI9341_SCREEN_WIDTH;
static volatile uint16_t g_r_ili9341_height     = R_ILI9341_SCREEN_HEIGHT;
static bool              g_r_ili9341_spi_opened = false;

/*******************************************************************************************************************//**
 * @addtogroup R_ILI9341
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Opens the FSP SPI master instance used by the ILI9341 and initializes CS idle level.
 *
 * @req RDISP-CR-002
 *
 * @retval FSP_SUCCESS          SPI master initialized successfully.
 * @retval FSP_ERR_ALREADY_OPEN SPI instance was already opened by R_ILI9341.
 * @return Any FSP error returned by R_SPI_Open() or R_IOPORT_PinWrite().
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SpiInit(void)
{
    fsp_err_t err;

    /* [RDISP-CR-002] Prevent double SPI open. */
    if (g_r_ili9341_spi_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    err = R_SPI_Open(&g_spi_master_ctrl, &g_spi_master_cfg);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* [RDISP-CR-002] Start with CS deselected (HIGH) prior to first command. */
    err = r_ili9341_cs_deselect();

    if (FSP_SUCCESS != err)
    {
        (void) R_SPI_Close(&g_spi_master_ctrl);
        return err;
    }

    g_r_ili9341_spi_opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes the SPI master instance opened by R_ILI9341_SpiInit().
 *
 * @req RDISP-CR-002
 *
 * @retval FSP_SUCCESS      SPI transport closed cleanly.
 * @retval FSP_ERR_NOT_OPEN SPI transport was not open.
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_Close(void)
{
    fsp_err_t err;

    if (!g_r_ili9341_spi_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    (void) r_ili9341_cs_deselect();
    err                    = R_SPI_Close(&g_spi_master_ctrl);
    g_r_ili9341_spi_opened = false;
    g_r_ili9341_spi_done   = false;
    g_r_ili9341_spi_error  = false;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Transmits an SPI byte buffer and blocks until transfer-complete callback, error, or timeout.
 *
 * @req RDISP-CR-002
 *
 * @param[in] p_data Pointer to transmit buffer.
 * @param[in] length Number of bytes to transmit (must be > 0U).
 *
 * @retval FSP_SUCCESS              Transfer completed successfully.
 * @retval FSP_ERR_NOT_OPEN         SPI master not initialized.
 * @retval FSP_ERR_INVALID_ARGUMENT p_data is NULL or length is 0U.
 * @retval FSP_ERR_ABORTED          SPI callback reported a transfer error.
 * @retval FSP_ERR_TIMEOUT          Callback did not fire within R_ILI9341_SPI_TIMEOUT_LOOPS.
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SpiWriteBlocking(uint8_t const * const p_data, uint32_t length)
{
    fsp_err_t err;
    uint32_t  wait_loops = 0U;

    if (!g_r_ili9341_spi_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_data) || (0U == length))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_ili9341_spi_done  = false;
    g_r_ili9341_spi_error = false;

    err = R_SPI_Write(&g_spi_master_ctrl, p_data, length, SPI_BIT_WIDTH_8_BITS);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* [RDISP-CR-002] Bounded wait for ISR callback to prevent infinite lockup on bus fault. */
    while ((!g_r_ili9341_spi_done) && (!g_r_ili9341_spi_error))
    {
        if (wait_loops >= R_ILI9341_SPI_TIMEOUT_LOOPS)
        {
            return FSP_ERR_TIMEOUT;
        }

        wait_loops++;
    }

    if (g_r_ili9341_spi_error)
    {
        return FSP_ERR_ABORTED;
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Transmits a single byte over SPI.
 * @req RDISP-CR-002
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SpiSend(uint8_t data)
{
    return R_ILI9341_SpiWriteBlocking(&data, 1U);
}

/*******************************************************************************************************************//**
 * @brief Sends one command byte (DC = LOW) with guaranteed CS deselection HIGH on exit.
 * @req RDISP-CR-003
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_WriteCommand(uint8_t command)
{
    fsp_err_t err;

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = r_ili9341_cs_select();

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_ILI9341_SpiSend(command);

    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Sends one data byte (DC = HIGH) with guaranteed CS deselection HIGH on exit.
 * @req RDISP-CR-003
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_WriteData(uint8_t data)
{
    fsp_err_t err;

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = r_ili9341_cs_select();

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_ILI9341_SpiSend(data);

    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Configures the rectangular GRAM window (CASET 0x2A, PASET 0x2B, RAMWR 0x2C).
 * @req RDISP-CR-006
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SetAddress(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    fsp_err_t err;
    uint8_t   col_args[4];
    uint8_t   page_args[4];

    if ((x1 > x2) || (y1 > y2) || (x2 >= g_r_ili9341_width) || (y2 >= g_r_ili9341_height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    col_args[0] = (uint8_t) (x1 >> 8U);
    col_args[1] = (uint8_t) (x1 & 0xFFU);
    col_args[2] = (uint8_t) (x2 >> 8U);
    col_args[3] = (uint8_t) (x2 & 0xFFU);

    page_args[0] = (uint8_t) (y1 >> 8U);
    page_args[1] = (uint8_t) (y1 & 0xFFU);
    page_args[2] = (uint8_t) (y2 >> 8U);
    page_args[3] = (uint8_t) (y2 & 0xFFU);

    err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_CASET, col_args, 4U);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PASET, page_args, 4U);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    return R_ILI9341_WriteCommand(R_ILI9341_CMD_RAMWR);
}

/*******************************************************************************************************************//**
 * @brief Performs a hardware reset pulse on R_ILI9341_RESET_PIN (200 ms LOW + 200 ms HIGH recovery).
 * @req RDISP-CR-004
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_Reset(void)
{
    fsp_err_t err;

    err = r_ili9341_cs_deselect();

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_LOW);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(200U, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_HIGH);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(200U, BSP_DELAY_UNITS_MILLISECONDS);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Releases the ILI9341 hardware reset pin (HIGH).
 * @req RDISP-CR-004
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_Enable(void)
{
    return R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_HIGH);
}

/*******************************************************************************************************************//**
 * @brief Configures screen orientation (MADCTL 0x36) and updates active logical display dimensions.
 * @req RDISP-CR-005
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SetRotation(uint8_t rotation)
{
    fsp_err_t err;
    uint8_t   madctl;
    uint16_t  width;
    uint16_t  height;

    switch (rotation)
    {
        case R_ILI9341_ROT_VERTICAL_1:
            madctl = (uint8_t) (0x40U | 0x08U);
            width  = R_ILI9341_SCREEN_HEIGHT;
            height = R_ILI9341_SCREEN_WIDTH;
            break;

        case R_ILI9341_ROT_HORIZONTAL_1:
            madctl = (uint8_t) (0x20U | 0x08U);
            width  = R_ILI9341_SCREEN_WIDTH;
            height = R_ILI9341_SCREEN_HEIGHT;
            break;

        case R_ILI9341_ROT_VERTICAL_2:
            madctl = (uint8_t) (0x80U | 0x08U);
            width  = R_ILI9341_SCREEN_HEIGHT;
            height = R_ILI9341_SCREEN_WIDTH;
            break;

        case R_ILI9341_ROT_HORIZONTAL_2:
            madctl = (uint8_t) (0x40U | 0x80U | 0x20U | 0x08U);
            width  = R_ILI9341_SCREEN_WIDTH;
            height = R_ILI9341_SCREEN_HEIGHT;
            break;

        default:
            return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_MADCTL);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(1U, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_ILI9341_WriteData(madctl);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_ili9341_width  = width;
    g_r_ili9341_height = height;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns current active logical display width in pixels.
 * @req RDISP-CR-005
 **********************************************************************************************************************/
uint16_t R_ILI9341_GetWidth(void)
{
    return g_r_ili9341_width;
}

/*******************************************************************************************************************//**
 * @brief Returns current active logical display height in pixels.
 * @req RDISP-CR-005
 **********************************************************************************************************************/
uint16_t R_ILI9341_GetHeight(void)
{
    return g_r_ili9341_height;
}

/*******************************************************************************************************************//**
 * @brief Executes the full ILI9341 power-on, register, gamma, and RGB565 initialization sequence.
 * @req RDISP-CR-004
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_Init(void)
{
    static const uint8_t pwr_a[]   = { 0x39U, 0x2CU, 0x00U, 0x34U, 0x02U };
    static const uint8_t pwr_b[]   = { 0x00U, 0xC1U, 0x30U };
    static const uint8_t dtc_a[]   = { 0x85U, 0x00U, 0x78U };
    static const uint8_t dtc_b[]   = { 0x00U, 0x00U };
    static const uint8_t pwr_seq[] = { 0x64U, 0x03U, 0x12U, 0x81U };
    static const uint8_t pump[]    = { 0x20U };
    static const uint8_t pwr_1[]   = { 0x23U };
    static const uint8_t pwr_2[]   = { 0x10U };
    static const uint8_t vcm_1[]   = { 0x3EU, 0x28U };
    static const uint8_t vcm_2[]   = { 0x86U };
    static const uint8_t madctl[]  = { 0x48U };
    static const uint8_t pixfmt[]  = { 0x55U };
    static const uint8_t frmctr[]  = { 0x00U, 0x18U };
    static const uint8_t dispfn[]  = { 0x08U, 0x82U, 0x27U };
    static const uint8_t en3g[]    = { 0x00U };
    static const uint8_t gamset[]  = { 0x01U };
    static const uint8_t pgamma[]  = {
        0x0FU, 0x31U, 0x2BU, 0x0CU, 0x0EU, 0x08U, 0x4EU, 0xF1U,
        0x37U, 0x07U, 0x10U, 0x03U, 0x0EU, 0x09U, 0x00U
    };
    static const uint8_t ngamma[]  = {
        0x00U, 0x0EU, 0x14U, 0x03U, 0x11U, 0x07U, 0x31U, 0xC1U,
        0x48U, 0x08U, 0x0FU, 0x0CU, 0x31U, 0x36U, 0x0FU
    };

    fsp_err_t err;

    /* [RDISP-CR-004] Open SPI, enable panel, perform HW + SW reset. */
    err = R_ILI9341_SpiInit();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_Enable();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_Reset();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);

    /* [RDISP-CR-004] Program ILI9341 power, timing, RGB565 pixel format, and gamma registers. */
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCBU, pwr_a,   (uint32_t) sizeof(pwr_a))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCFU, pwr_b,   (uint32_t) sizeof(pwr_b))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE8U, dtc_a,   (uint32_t) sizeof(dtc_a))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEAU, dtc_b,   (uint32_t) sizeof(dtc_b))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEDU, pwr_seq, (uint32_t) sizeof(pwr_seq)))) { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF7U, pump,    (uint32_t) sizeof(pump))))    { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, pwr_1,   (uint32_t) sizeof(pwr_1))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, pwr_2,   (uint32_t) sizeof(pwr_2))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, vcm_1,   (uint32_t) sizeof(vcm_1))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC7U, vcm_2,   (uint32_t) sizeof(vcm_2))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL,   madctl, 1U)))         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT,   pixfmt, 1U)))         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB1U, frmctr,  (uint32_t) sizeof(frmctr))))  { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, dispfn,  (uint32_t) sizeof(dispfn))))  { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF2U, en3g,    1U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_GAMMASET, gamset, 1U)))         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, pgamma,  (uint32_t) sizeof(pgamma))))  { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, ngamma,  (uint32_t) sizeof(ngamma))))  { return err; }

    /* Exit sleep mode and turn display ON. */
    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(120U, BSP_DELAY_UNITS_MILLISECONDS);

    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
}

/*******************************************************************************************************************//**
 * @brief Transmits a single 16-bit RGB565 color value (big-endian on wire) with CS protection.
 * @req RDISP-CR-007
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawColor(uint16_t color)
{
    fsp_err_t err;
    uint8_t   buf[2];

    buf[0] = (uint8_t) (color >> 8U);
    buf[1] = (uint8_t) (color & 0xFFU);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_SpiWriteBlocking(buf, 2U);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Streams pixel_count repetitions of one RGB565 color in R_ILI9341_BURST_MAX_SIZE chunks.
 * @req RDISP-CR-007
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawColorBurst(uint16_t color, uint32_t pixel_count)
{
    fsp_err_t err;
    uint8_t   burst_buffer[R_ILI9341_BURST_MAX_SIZE];
    uint32_t  pixels_per_block;
    uint32_t  remaining_pixels;
    uint32_t  index;
    uint8_t   color_hi;
    uint8_t   color_lo;

    if (0U == pixel_count)
    {
        return FSP_SUCCESS;
    }

    pixels_per_block = R_ILI9341_BURST_MAX_SIZE / 2U;

    if (pixels_per_block > pixel_count)
    {
        pixels_per_block = pixel_count;
    }

    color_hi = (uint8_t) (color >> 8U);
    color_lo = (uint8_t) (color & 0xFFU);

    for (index = 0U; index < pixels_per_block; index++)
    {
        burst_buffer[index * 2U]      = color_hi;
        burst_buffer[index * 2U + 1U] = color_lo;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    remaining_pixels = pixel_count;

    while (remaining_pixels > 0U)
    {
        uint32_t const chunk_pixels = (remaining_pixels > pixels_per_block) ? pixels_per_block : remaining_pixels;
        err = R_ILI9341_SpiWriteBlocking(burst_buffer, chunk_pixels * 2U);

        if (FSP_SUCCESS != err)
        {
            (void) r_ili9341_cs_deselect();
            return err;
        }

        remaining_pixels -= chunk_pixels;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Streams an array of host-endian uint16_t RGB565 pixels to the active GRAM address window.
 * @req RDISP-CR-007
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_WritePixelStream(uint16_t const * const p_pixels, uint32_t pixel_count)
{
    fsp_err_t err;
    uint8_t   tx_buffer[R_ILI9341_BURST_MAX_SIZE];
    uint32_t  pixels_per_chunk = R_ILI9341_BURST_MAX_SIZE / 2U;
    uint32_t  offset           = 0U;
    uint32_t  remaining        = pixel_count;

    if ((NULL == p_pixels) || (0U == pixel_count))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    while (remaining > 0U)
    {
        uint32_t const chunk = (remaining > pixels_per_chunk) ? pixels_per_chunk : remaining;
        uint32_t       idx;

        for (idx = 0U; idx < chunk; idx++)
        {
            uint16_t const px = p_pixels[offset + idx];
            tx_buffer[idx * 2U]      = (uint8_t) (px >> 8U);
            tx_buffer[idx * 2U + 1U] = (uint8_t) (px & 0xFFU);
        }

        err = R_ILI9341_SpiWriteBlocking(tx_buffer, chunk * 2U);

        if (FSP_SUCCESS != err)
        {
            (void) r_ili9341_cs_deselect();
            return err;
        }

        offset    += chunk;
        remaining -= chunk;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Streams pre-formatted big-endian RGB565 raw bytes to the active GRAM address window.
 * @req RDISP-CR-007
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_WriteRawStream(uint8_t const * const p_raw_bytes, uint32_t byte_count)
{
    fsp_err_t err;
    uint8_t   tx_buffer[R_ILI9341_BURST_MAX_SIZE];
    uint32_t  offset    = 0U;
    uint32_t  remaining = byte_count;

    if ((NULL == p_raw_bytes) || (0U == byte_count))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    while (remaining > 0U)
    {
        uint32_t const chunk = (remaining > R_ILI9341_BURST_MAX_SIZE) ? R_ILI9341_BURST_MAX_SIZE : remaining;
        memcpy(tx_buffer, &p_raw_bytes[offset], chunk);

        err = R_ILI9341_SpiWriteBlocking(tx_buffer, chunk);

        if (FSP_SUCCESS != err)
        {
            (void) r_ili9341_cs_deselect();
            return err;
        }

        offset    += chunk;
        remaining -= chunk;
    }

    return r_ili9341_cs_deselect();
}

/*******************************************************************************************************************//**
 * @brief Fills the entire active logical screen area with one RGB565 color.
 * @req RDISP-CR-008
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_FillScreen(uint16_t color)
{
    fsp_err_t err;
    uint16_t  w = g_r_ili9341_width;
    uint16_t  h = g_r_ili9341_height;

    if ((0U == w) || (0U == h))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_ILI9341_SetAddress(0U, 0U, (uint16_t) (w - 1U), (uint16_t) (h - 1U));
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColorBurst(color, (uint32_t) w * (uint32_t) h);
}

/*******************************************************************************************************************//**
 * @brief Draws a single 1x1 pixel at (x, y) using exact address window and color write.
 * @req RDISP-CR-008
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    fsp_err_t err;

    if ((x >= g_r_ili9341_width) || (y >= g_r_ili9341_height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_ILI9341_SetAddress(x, y, x, y);
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColor(color);
}

/*******************************************************************************************************************//**
 * @brief Draws a filled rectangle at (x, y) with automatic right/bottom edge clipping.
 * @req RDISP-CR-009
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawRectangle(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color)
{
    fsp_err_t err;
    uint16_t  w = g_r_ili9341_width;
    uint16_t  h = g_r_ili9341_height;

    if ((x >= w) || (y >= h) || (0U == width) || (0U == height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (width > (uint16_t) (w - x))
    {
        width = (uint16_t) (w - x);
    }

    if (height > (uint16_t) (h - y))
    {
        height = (uint16_t) (h - y);
    }

    err = R_ILI9341_SetAddress(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U));
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColorBurst(color, (uint32_t) width * (uint32_t) height);
}

/*******************************************************************************************************************//**
 * @brief Draws a horizontal line starting at (x, y) with right-edge clipping.
 * @req RDISP-CR-010
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawHorizontalLine(uint16_t x, uint16_t y, uint16_t width, uint16_t color)
{
    fsp_err_t err;
    uint16_t  w = g_r_ili9341_width;

    if ((x >= w) || (y >= g_r_ili9341_height) || (0U == width))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (width > (uint16_t) (w - x))
    {
        width = (uint16_t) (w - x);
    }

    err = R_ILI9341_SetAddress(x, y, (uint16_t) (x + width - 1U), y);
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColorBurst(color, width);
}

/*******************************************************************************************************************//**
 * @brief Draws a vertical line starting at (x, y) with bottom-edge clipping.
 * @req RDISP-CR-010
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawVerticalLine(uint16_t x, uint16_t y, uint16_t height, uint16_t color)
{
    fsp_err_t err;
    uint16_t  h = g_r_ili9341_height;

    if ((x >= g_r_ili9341_width) || (y >= h) || (0U == height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (height > (uint16_t) (h - y))
    {
        height = (uint16_t) (h - y);
    }

    err = R_ILI9341_SetAddress(x, y, x, (uint16_t) (y + height - 1U));
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColorBurst(color, height);
}

/*******************************************************************************************************************//**
 * @brief FSP SPI master interrupt callback configured in hal_data.c.
 * @req RDISP-CR-002
 **********************************************************************************************************************/
void spi_master_callback(spi_callback_args_t * p_args)
{
    if (NULL == p_args)
    {
        g_r_ili9341_spi_error = true;
    }
    else if (SPI_EVENT_TRANSFER_COMPLETE == p_args->event)
    {
        g_r_ili9341_spi_done = true;
    }
    else
    {
        g_r_ili9341_spi_error = true;
    }
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Sends a command byte followed by len parameter data bytes.
 * @req RDISP-CR-003, RDISP-CR-004, RDISP-CR-006
 **********************************************************************************************************************/
static fsp_err_t r_ili9341_write_cmd_seq(uint8_t cmd, uint8_t const * const p_data, uint32_t len)
{
    fsp_err_t err;
    uint32_t  index;

    err = R_ILI9341_WriteCommand(cmd);
    if (FSP_SUCCESS != err) { return err; }

    if ((0U != len) && (NULL == p_data))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    for (index = 0U; index < len; index++)
    {
        err = R_ILI9341_WriteData(p_data[index]);
        if (FSP_SUCCESS != err) { return err; }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Drives LCD CS pin LOW (active).
 * @req RDISP-CR-002, RDISP-CR-003
 **********************************************************************************************************************/
static fsp_err_t r_ili9341_cs_select(void)
{
    return R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_LOW);
}

/*******************************************************************************************************************//**
 * @brief Drives LCD CS pin HIGH (idle/deselected).
 * @req RDISP-CR-002, RDISP-CR-003
 **********************************************************************************************************************/
static fsp_err_t r_ili9341_cs_deselect(void)
{
    return R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_ILI9341)
 **********************************************************************************************************************/
