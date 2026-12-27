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
static fsp_err_t r_ili9341_set_address(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, bool keep_cs_asserted);
static fsp_err_t r_ili9341_spi_write_read_blocking(uint8_t const * const p_tx, uint8_t * const p_rx, uint32_t length);
static fsp_err_t r_ili9341_read_id_cmd(uint8_t cmd, uint8_t p_id[4]);
static uint32_t  r_ili9341_bytes_per_pixel(void);
static void      r_ili9341_detect_controller(void);
static uint32_t  r_ili9341_pack_pixel(uint16_t color, uint8_t * const p_out);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static volatile bool     g_r_ili9341_spi_done   = false;
static volatile bool     g_r_ili9341_spi_error  = false;
static volatile uint16_t g_r_ili9341_width      = R_ILI9341_SCREEN_WIDTH;
static volatile uint16_t g_r_ili9341_height     = R_ILI9341_SCREEN_HEIGHT;
static volatile uint8_t  g_r_ili9341_rotation   = R_ILI9341_ROT_VERTICAL_1;
static bool              g_r_ili9341_spi_opened = false;
static uint32_t          g_r_lcd_controller     = R_LCD_CONTROLLER;
#if (R_ILI9341_ASYNC_ENABLE != 0U)
static r_ili9341_async_cb_t g_r_ili9341_async_cb  = NULL;
static void *               g_r_ili9341_async_ctx = NULL;
static volatile bool        g_r_ili9341_async_busy = false;
#endif

/***********************************************************************************************************************
 * Weak hook default
 **********************************************************************************************************************/

#if defined(__GNUC__)
__attribute__((weak))
#endif
/*******************************************************************************************************************//**
 * @brief Weak no-op default of the panel-init wait hook (see header); applications override it.
 **********************************************************************************************************************/

void R_ILI9341_WaitHook(void)
{
    /* Default no-op; the application may override this hook. */
}

/* Init/reset delays run up to 200 ms per step and ~2 s in total; slice them into 10 ms steps and service
 * the cooperative hook between slices so a mid-runtime re-init (recovery) cannot trip the watchdogs.
 * At boot the hook is a no-op (watchdogs not enabled/open yet), so timing is unchanged. */
static void r_ili9341_delay_ms(uint32_t ms)
{
    while (ms > 0U)
    {
        uint32_t const step = (ms > 10U) ? 10U : ms;

        R_ILI9341_WaitHook();
        R_BSP_SoftwareDelay(step, BSP_DELAY_UNITS_MILLISECONDS);
        ms -= step;
    }

    R_ILI9341_WaitHook();
}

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
 * @retval FSP_SUCCESS    SPI master initialized (or already open — initialization is idempotent so a failed
 *                         R_ILI9341_Init() can simply be retried after a transient bus error).
 * @return Any FSP error returned by R_SPI_Open() or R_IOPORT_PinWrite().
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_SpiInit(void)
{
    fsp_err_t err;

    /* [RDISP-CR-002] Idempotent open: re-init after a failed Init() must recover, not deadlock. */
    if (g_r_ili9341_spi_opened)
    {
        return FSP_SUCCESS;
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
 * @brief Reads the controller ID4 register (command 0xD3) over SPI for bring-up diagnostics.
 *
 * @details
 * Typical replies (4 bytes): ILI9488 = 00 94 88 00, ILI9341 = 00 93 41 00, ST7796 = 00 77 96 F6 (varies slightly
 * by clone). All-zero or all-FF means the panel is not answering (power, reset, wiring or MISO not connected).
 * Call R_ILI9341_SpiInit() first; the panel is left deselected.
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_ReadId(uint8_t p_id[4])
{
    return r_ili9341_read_id_cmd(0xD3U, p_id);
}

/*******************************************************************************************************************//**
 * @brief Reads 4 bytes following an arbitrary MIPI DCS read command (e.g. 0xD3, 0x04, 0x09, 0x0A, 0x0B, 0x0C, 0x0F).
 *
 * @details Used by the controller probe to fingerprint the panel. Call R_ILI9341_SpiInit() first.
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_ReadIdCmd(uint8_t cmd, uint8_t p_id[4])
{
    return r_ili9341_read_id_cmd(cmd, p_id);
}

uint8_t R_ILI9341_GetController(void)
{
    return (uint8_t) g_r_lcd_controller;
}

static fsp_err_t r_ili9341_read_id_cmd(uint8_t cmd, uint8_t p_id[4])
{
    static uint8_t const dummy[4] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU };
    fsp_err_t err;

    if (NULL == p_id)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    p_id[0] = 0U;
    p_id[1] = 0U;
    p_id[2] = 0U;
    p_id[3] = 0U;

    if (!g_r_ili9341_spi_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_SpiSend(cmd);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    err = r_ili9341_spi_write_read_blocking(dummy, p_id, 4U);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return r_ili9341_cs_deselect();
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
    err = R_SPI_Close(&g_spi_master_ctrl);

    /* Only drop the driver-side opened flag when FSP actually closed the instance. */
    if (FSP_SUCCESS == err)
    {
        g_r_ili9341_spi_opened = false;
        g_r_ili9341_spi_done   = false;
        g_r_ili9341_spi_error  = false;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Recovers the SPI transport and panel state after a fatal transfer failure.
 *
 * @details A timed-out blocking transfer closes the SPI instance and drops the opened flag, so plain
 * writes keep failing with FSP_ERR_NOT_OPEN until reboot. Close (if still flagged open), then rerun
 * the full Init sequence (SPI open, hardware reset, controller probe, register/gamma setup, rotation).
 * The caller reapplies its own rotation afterwards if needed. The init delays are watchdog-serviced
 * through R_ILI9341_WaitHook(), so recovery is safe from the runtime loop.
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_Recover(void)
{
    if (g_r_ili9341_spi_opened)
    {
        (void) R_ILI9341_Close();
    }

    return R_ILI9341_Init();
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
    uint32_t  wait_loops    = 0U;
    uint32_t  timeout_loops = R_ILI9341_SPI_TIMEOUT_LOOPS;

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

    /* Scale the wait with transfer length (saturating) so large bursts are not timed out spuriously. */
    if (length <= ((UINT32_MAX - timeout_loops) / 100U))
    {
        timeout_loops += length * 100U;
    }
    else
    {
        timeout_loops = UINT32_MAX;
    }

    /* [RDISP-CR-002] Bounded wait for ISR callback to prevent infinite lockup on bus fault. */
    while ((!g_r_ili9341_spi_done) && (!g_r_ili9341_spi_error))
    {
        if (wait_loops >= timeout_loops)
        {
            /* Abort the dangling transfer: without this SPE stays set, the (possibly stack) TX buffer
             * outlives this frame, and every later R_SPI_Write fails with FSP_ERR_IN_USE forever. */
            (void) R_SPI_Close(&g_spi_master_ctrl);
            g_r_ili9341_spi_opened = false;
            g_r_ili9341_spi_done   = false;
            g_r_ili9341_spi_error  = false;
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
    return r_ili9341_set_address(x1, y1, x2, y2, false);
}

/* [RDISP-CR-006] Same window setup, but CS stays asserted after RAMWR so the immediately following pixel
 * stream is part of the same CS assertion (ILI9341 requires CS LOW for the whole memory-write sequence).
 * The streaming call that follows (DrawColor/DrawColorBurst/WritePixelStream/WriteRawStream) deselects CS. */
fsp_err_t R_ILI9341_SetAddressKeepCs(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    return r_ili9341_set_address(x1, y1, x2, y2, true);
}

static fsp_err_t r_ili9341_set_address(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, bool keep_cs_asserted)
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

    if (!keep_cs_asserted)
    {
        return R_ILI9341_WriteCommand(R_ILI9341_CMD_RAMWR);
    }

    /* Send RAMWR with DC LOW/CS asserted and intentionally leave CS LOW for the pixel stream. */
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

    err = R_ILI9341_SpiSend(R_ILI9341_CMD_RAMWR);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return FSP_SUCCESS;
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

    r_ili9341_delay_ms(200U);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_HIGH);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    r_ili9341_delay_ms(200U);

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

    err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, &madctl, 1U);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_ili9341_width    = width;
    g_r_ili9341_height   = height;
    g_r_ili9341_rotation = rotation;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns the last successfully applied display rotation mode.
 * @req RDISP-CR-005
 **********************************************************************************************************************/
uint8_t R_ILI9341_GetRotation(void)
{
    return g_r_ili9341_rotation;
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
    /* ILI9488 3.5" 480x320 (4-wire SPI, 18-bit RGB666 pixels): TFT_eSPI reference sequence. */
    static const uint8_t ili9488_pgamma[] = {
        0x00U, 0x03U, 0x09U, 0x08U, 0x16U, 0x0AU, 0x3FU, 0x78U,
        0x4CU, 0x09U, 0x0AU, 0x08U, 0x16U, 0x1AU, 0x0FU
    };
    static const uint8_t ili9488_ngamma[] = {
        0x00U, 0x16U, 0x19U, 0x03U, 0x0FU, 0x05U, 0x32U, 0x45U,
        0x46U, 0x04U, 0x0EU, 0x0DU, 0x35U, 0x37U, 0x0FU
    };
    static const uint8_t pwr_17_15[]    = { 0x17U, 0x15U };
    static const uint8_t pwr_41[]       = { 0x41U };
    static const uint8_t vcm_00_12_80[] = { 0x00U, 0x12U, 0x80U };
    static const uint8_t madctl_48[]    = { 0x48U };
    static const uint8_t pixfmt_66[]    = { 0x66U };
    static const uint8_t ifmode_00[]    = { 0x00U };
    static const uint8_t frmctr_a0[]    = { 0xA0U };
    static const uint8_t invctl_02[]    = { 0x02U };
    static const uint8_t dispfn_02[]    = { 0x02U, 0x02U, 0x3BU };
    static const uint8_t entry_b7[]     = { 0xC6U };
    static const uint8_t adj3[]         = { 0xA9U, 0x51U, 0x2CU, 0x82U };

    /* ST7796S 3.5" 480x320 (4-wire SPI, 16-bit RGB565): TFT_eSPI reference sequence. */
    static const uint8_t st7796_ext_i[]  = { 0xC3U };
    static const uint8_t st7796_ext_ii[] = { 0x96U };
    static const uint8_t st7796_pixfmt[] = { 0x55U };
    static const uint8_t st7796_invctl[] = { 0x01U };
    static const uint8_t st7796_dispfn[] = { 0x80U, 0x02U, 0x3BU };
    static const uint8_t st7796_outctl[] = { 0x40U, 0x8AU, 0x00U, 0x00U, 0x29U, 0x19U, 0xA5U, 0x33U };
    static const uint8_t st7796_pwr2[]   = { 0x06U };
    static const uint8_t st7796_pwr3[]   = { 0xA7U };
    static const uint8_t st7796_vcom[]   = { 0x18U };
    static const uint8_t st7796_pgamma[] = {
        0xF0U, 0x09U, 0x0BU, 0x06U, 0x04U, 0x15U, 0x2FU,
        0x54U, 0x42U, 0x3CU, 0x17U, 0x14U, 0x18U, 0x1BU
    };
    static const uint8_t st7796_ngamma[] = {
        0xE0U, 0x09U, 0x0BU, 0x06U, 0x04U, 0x03U, 0x2BU,
        0x43U, 0x42U, 0x3BU, 0x16U, 0x14U, 0x17U, 0x1BU
    };
    static const uint8_t st7796_dis_i[]  = { 0x3CU };
    static const uint8_t st7796_dis_ii[] = { 0x69U };

    /* ST7789 240x320 RGB565 (TFT_eSPI reference values; portrait-native, rotated to landscape by MADCTL). */
    static const uint8_t st7789_porctrl[] = { 0x0CU, 0x0CU, 0x00U, 0x33U, 0x33U };
    static const uint8_t st7789_gctrl[]   = { 0x35U };
    static const uint8_t st7789_vcom[]    = { 0x2BU };
    static const uint8_t st7789_lcm[]     = { 0x2CU };
    static const uint8_t st7789_vdv[]     = { 0x01U };
    static const uint8_t st7789_vrhs[]    = { 0x12U };
    static const uint8_t st7789_vdvscl[]  = { 0x20U };
    static const uint8_t st7789_frctrl2[] = { 0x0FU };
    static const uint8_t st7789_pwctrl1[] = { 0xA4U, 0xA1U };

    /* HX8357D 480x320 RGB565 (TFT_eSPI reference power/gamma sequence). */
    static const uint8_t hx8357_setosc[]  = { 0x01U, 0x2BU, 0x65U, 0x65U };
    static const uint8_t hx8357_setpwr2[] = { 0x64U, 0x03U, 0x12U, 0x81U };
    static const uint8_t hx8357_setprev[] = { 0x85U, 0x00U, 0x78U };
    static const uint8_t hx8357_setpwr4[] = { 0x00U, 0x00U };

    /* ILI9341 2.4"/2.8" 320x240 (16-bit RGB565). */
    static const uint8_t pwr_a[]   = { 0x39U, 0x2CU, 0x00U, 0x34U, 0x02U };
    static const uint8_t pwr_b[]   = { 0x00U, 0xC1U, 0x30U };
    static const uint8_t dtc_a[]   = { 0x85U, 0x00U, 0x78U };
    static const uint8_t dtc_b[]   = { 0x00U, 0x00U };
    static const uint8_t pwr_seq[] = { 0x64U, 0x03U, 0x12U, 0x81U };
    static const uint8_t pump[]    = { 0x20U };
    static const uint8_t pwr_23[]  = { 0x23U };
    static const uint8_t pwr_10[]  = { 0x10U };
    static const uint8_t vcm_3e[]  = { 0x3EU, 0x28U };
    static const uint8_t vcm_86[]  = { 0x86U };
    static const uint8_t pixfmt_55[] = { 0x55U };
    static const uint8_t frmctr_00[] = { 0x00U, 0x18U };
    static const uint8_t dispfn_08[] = { 0x08U, 0x82U, 0x27U };
    static const uint8_t en3g[]    = { 0x00U };
    static const uint8_t gamset[]  = { 0x01U };
    static const uint8_t ili9341_pgamma[] = {
        0x0FU, 0x31U, 0x2BU, 0x0CU, 0x0EU, 0x08U, 0x4EU, 0xF1U,
        0x37U, 0x07U, 0x10U, 0x03U, 0x0EU, 0x09U, 0x00U
    };
    static const uint8_t ili9341_ngamma[] = {
        0x00U, 0x0EU, 0x14U, 0x03U, 0x11U, 0x07U, 0x31U, 0xC1U,
        0x48U, 0x08U, 0x0FU, 0x0CU, 0x31U, 0x36U, 0x0FU
    };

    fsp_err_t err;

    err = R_ILI9341_SpiInit();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_Enable();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_Reset();
    if (FSP_SUCCESS != err) { return err; }

    r_ili9341_detect_controller();

    if (R_LCD_CTRL_ILI9488 == g_r_lcd_controller)
    {
        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(150U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, ili9488_pgamma, (uint32_t) sizeof(ili9488_pgamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, ili9488_ngamma, (uint32_t) sizeof(ili9488_ngamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, pwr_17_15, 2U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, pwr_41, 1U)))         { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, vcm_00_12_80, 3U)))   { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, pixfmt_66, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB0U, ifmode_00, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB1U, frmctr_a0, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB4U, invctl_02, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, dispfn_02, 3U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB7U, entry_b7, 1U)))       { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF7U, adj3, 4U)))           { return err; }

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(120U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(100U);

        return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
    }

    if (R_LCD_CTRL_ST7796 == g_r_lcd_controller)
    {
        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(120U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(120U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF0U, st7796_ext_i, 1U)))   { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF0U, st7796_ext_ii, 1U)))  { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, st7796_pixfmt, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB4U, st7796_invctl, 1U)))  { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, st7796_dispfn, (uint32_t) sizeof(st7796_dispfn)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE8U, st7796_outctl, (uint32_t) sizeof(st7796_outctl)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, st7796_pwr2, 1U)))    { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC2U, st7796_pwr3, 1U)))    { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, st7796_vcom, 1U)))    { return err; }
        r_ili9341_delay_ms(120U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, st7796_pgamma, (uint32_t) sizeof(st7796_pgamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, st7796_ngamma, (uint32_t) sizeof(st7796_ngamma)))) { return err; }
        r_ili9341_delay_ms(120U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF0U, st7796_dis_i, 1U)))   { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF0U, st7796_dis_ii, 1U)))  { return err; }
        r_ili9341_delay_ms(120U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(100U);

        return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
    }

    if (R_LCD_CTRL_ST7789 == g_r_lcd_controller)
    {
        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(150U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(120U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, st7796_pixfmt, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB2U, st7789_porctrl, (uint32_t) sizeof(st7789_porctrl)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB7U, st7789_gctrl, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xBBU, st7789_vcom, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, st7789_lcm, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC2U, st7789_vdv, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC3U, st7789_vrhs, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC4U, st7789_vdvscl, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC6U, st7789_frctrl2, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xD0U, st7789_pwctrl1, (uint32_t) sizeof(st7789_pwctrl1)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, st7796_pgamma, (uint32_t) sizeof(st7796_pgamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, st7796_ngamma, (uint32_t) sizeof(st7796_ngamma)))) { return err; }

        err = R_ILI9341_WriteCommand(0x13U); /* NORON: normal display mode. */
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(10U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(100U);

        return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
    }

    if (R_LCD_CTRL_ILI9486 == g_r_lcd_controller)
    {
        /* ILI9488 command set with 16-bit RGB565 pixel format (COLMOD 0x55 instead of 0x66). */
        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(150U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, ili9488_pgamma, (uint32_t) sizeof(ili9488_pgamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, ili9488_ngamma, (uint32_t) sizeof(ili9488_ngamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, pwr_17_15, 2U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, pwr_41, 1U)))         { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, vcm_00_12_80, 3U)))   { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, pixfmt_55, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB0U, ifmode_00, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB1U, frmctr_a0, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB4U, invctl_02, 1U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, dispfn_02, 3U)))      { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB7U, entry_b7, 1U)))       { return err; }

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(120U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(100U);

        return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
    }

    if (R_LCD_CTRL_HX8357D == g_r_lcd_controller)
    {
        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(150U);

        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB9U, hx8357_setosc, (uint32_t) sizeof(hx8357_setosc)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCFU, pwr_b, (uint32_t) sizeof(pwr_b)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEDU, hx8357_setpwr2, (uint32_t) sizeof(hx8357_setpwr2)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE8U, hx8357_setprev, (uint32_t) sizeof(hx8357_setprev)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCBU, pwr_a, (uint32_t) sizeof(pwr_a)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF7U, pump, (uint32_t) sizeof(pump)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEAU, hx8357_setpwr4, (uint32_t) sizeof(hx8357_setpwr4)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, pwr_23, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, pwr_10, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, vcm_3e, 2U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC7U, vcm_86, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, pixfmt_55, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB1U, frmctr_00, 2U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, dispfn_08, 3U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF2U, en3g, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_GAMMASET, gamset, 1U))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, ili9341_pgamma, (uint32_t) sizeof(ili9341_pgamma)))) { return err; }
        if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, ili9341_ngamma, (uint32_t) sizeof(ili9341_ngamma)))) { return err; }

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(150U);

        err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
        if (FSP_SUCCESS != err) { return err; }
        r_ili9341_delay_ms(100U);

        return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
    }

    /* ILI9341 */
    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SWRESET);
    if (FSP_SUCCESS != err) { return err; }
    r_ili9341_delay_ms(150U);

    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCBU, pwr_a,   (uint32_t) sizeof(pwr_a))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xCFU, pwr_b,   (uint32_t) sizeof(pwr_b))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE8U, dtc_a,   (uint32_t) sizeof(dtc_a))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEAU, dtc_b,   (uint32_t) sizeof(dtc_b))))   { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xEDU, pwr_seq, (uint32_t) sizeof(pwr_seq)))) { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF7U, pump,    (uint32_t) sizeof(pump))))    { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC0U, pwr_23,  1U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC1U, pwr_10,  1U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC5U, vcm_3e,  2U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xC7U, vcm_86,  1U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_MADCTL, madctl_48, 1U)))        { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_PIXFMT, pixfmt_55, 1U)))        { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB1U, frmctr_00, 2U)))                       { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xB6U, dispfn_08, 3U)))                       { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xF2U, en3g,    1U)))                         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(R_ILI9341_CMD_GAMMASET, gamset, 1U)))         { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE0U, ili9341_pgamma, (uint32_t) sizeof(ili9341_pgamma)))) { return err; }
    if (FSP_SUCCESS != (err = r_ili9341_write_cmd_seq(0xE1U, ili9341_ngamma, (uint32_t) sizeof(ili9341_ngamma)))) { return err; }

    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_SLPOUT);
    if (FSP_SUCCESS != err) { return err; }
    r_ili9341_delay_ms(150U);

    err = R_ILI9341_WriteCommand(R_ILI9341_CMD_DISPON);
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_SetRotation(R_ILI9341_ROT_VERTICAL_1);
}

/*******************************************************************************************************************//**
 * @brief Transmits a single RGB565 color value converted to the panel wire format with CS protection.
 * @req RDISP-CR-007
 **********************************************************************************************************************/
fsp_err_t R_ILI9341_DrawColor(uint16_t color)
{
    fsp_err_t err;
    uint8_t   buf[R_LCD_MAX_BYTES_PER_PIXEL];
    uint32_t  const len = r_ili9341_pack_pixel(color, buf);

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_SpiWriteBlocking(buf, len);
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
    uint8_t   color_bytes[R_LCD_MAX_BYTES_PER_PIXEL];
    uint32_t  const bpp = r_ili9341_bytes_per_pixel();
    uint32_t  pixels_per_block;
    uint32_t  remaining_pixels;
    uint32_t  index;

    if (0U == pixel_count)
    {
        return FSP_SUCCESS;
    }

    pixels_per_block = R_ILI9341_BURST_MAX_SIZE / bpp;

    if (pixels_per_block > pixel_count)
    {
        pixels_per_block = pixel_count;
    }

    (void) r_ili9341_pack_pixel(color, color_bytes);

    for (index = 0U; index < pixels_per_block; index++)
    {
        memcpy(&burst_buffer[index * bpp], color_bytes, bpp);
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    remaining_pixels = pixel_count;

    while (remaining_pixels > 0U)
    {
        uint32_t const chunk_pixels = (remaining_pixels > pixels_per_block) ? pixels_per_block : remaining_pixels;
        err = R_ILI9341_SpiWriteBlocking(burst_buffer, chunk_pixels * bpp);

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
    uint32_t  const bpp            = r_ili9341_bytes_per_pixel();
    uint32_t  pixels_per_chunk     = R_ILI9341_BURST_MAX_SIZE / bpp;
    uint32_t  offset               = 0U;
    uint32_t  remaining            = pixel_count;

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
            (void) r_ili9341_pack_pixel(p_pixels[offset + idx], &tx_buffer[idx * bpp]);
        }

        err = R_ILI9341_SpiWriteBlocking(tx_buffer, chunk * bpp);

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
    uint32_t  const bpp              = r_ili9341_bytes_per_pixel();
    uint32_t  offset_pixels          = 0U;
    uint32_t  total_pixels;
    uint32_t  const pixels_per_chunk = R_ILI9341_BURST_MAX_SIZE / bpp;

    if ((NULL == p_raw_bytes) || (0U == byte_count) || (0U != (byte_count & 1U)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    total_pixels = byte_count / 2U;

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    while (offset_pixels < total_pixels)
    {
        uint32_t const remaining = total_pixels - offset_pixels;
        uint32_t const chunk = (remaining > pixels_per_chunk) ? pixels_per_chunk : remaining;

        if (2U == bpp)
        {
            /* RGB565 panels (ILI9341/ST7796): source bytes are already in panel wire order (big-endian). */
            err = R_ILI9341_SpiWriteBlocking(&p_raw_bytes[offset_pixels * 2U], chunk * 2U);
        }
        else
        {
            uint32_t idx;

            for (idx = 0U; idx < chunk; ++idx)
            {
                uint32_t const src = (offset_pixels + idx) * 2U;
                uint16_t const px  = (uint16_t) (((uint16_t) p_raw_bytes[src] << 8U) |
                                                 (uint16_t) p_raw_bytes[src + 1U]);
                (void) r_ili9341_pack_pixel(px, &tx_buffer[idx * bpp]);
            }

            err = R_ILI9341_SpiWriteBlocking(tx_buffer, chunk * bpp);
        }

        if (FSP_SUCCESS != err)
        {
            (void) r_ili9341_cs_deselect();
            return err;
        }

        offset_pixels += chunk;
    }

    return r_ili9341_cs_deselect();
}

/* [RDISP-CR-007] Asynchronous raw-stream scaffold: one SPI/DTC transfer, completion reported from spi_master_callback(). */
fsp_err_t R_ILI9341_WriteRawStreamAsync(uint8_t const * const p_raw_bytes,
                                        uint32_t byte_count,
                                        r_ili9341_async_cb_t done_cb,
                                        void * p_context)
{
#if (R_ILI9341_ASYNC_ENABLE != 0U)
    fsp_err_t err;

    if (!g_r_ili9341_spi_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }
    if ((NULL == p_raw_bytes) || (0U == byte_count) || (0U != (byte_count & 1U)) || (NULL == done_cb))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }
    if ((2U != r_ili9341_bytes_per_pixel()) || (NULL == g_spi_master_cfg.p_transfer_tx))
    {
        /* 3-byte RGB666 conversion or missing DTC: caller must fall back to the blocking raw stream. */
        (void) r_ili9341_cs_deselect();
        return FSP_ERR_UNSUPPORTED;
    }
    if (g_r_ili9341_async_busy)
    {
        (void) r_ili9341_cs_deselect();
        return FSP_ERR_IN_USE;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    g_r_ili9341_spi_done   = false;
    g_r_ili9341_spi_error  = false;
    g_r_ili9341_async_cb   = done_cb;
    g_r_ili9341_async_ctx  = p_context;
    g_r_ili9341_async_busy = true;

    err = R_SPI_Write(&g_spi_master_ctrl, p_raw_bytes, byte_count, SPI_BIT_WIDTH_8_BITS);
    if (FSP_SUCCESS != err)
    {
        g_r_ili9341_async_busy = false;
        g_r_ili9341_async_cb   = NULL;
        g_r_ili9341_async_ctx  = NULL;
        (void) r_ili9341_cs_deselect();
        return err;
    }

    return FSP_SUCCESS;
#else
    (void) p_raw_bytes;
    (void) byte_count;
    (void) done_cb;
    (void) p_context;
    (void) r_ili9341_cs_deselect();
    return FSP_ERR_UNSUPPORTED;
#endif
}

/*******************************************************************************************************************//**
 * @brief Returns true while an asynchronous pixel transfer is in flight.
 **********************************************************************************************************************/

bool R_ILI9341_IsAsyncBusy(void)
{
#if (R_ILI9341_ASYNC_ENABLE != 0U)
    return g_r_ili9341_async_busy;
#else
    return false;
#endif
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

    err = r_ili9341_set_address(0U, 0U, (uint16_t) (w - 1U), (uint16_t) (h - 1U), true);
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

    err = r_ili9341_set_address(x, y, x, y, true);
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

    err = r_ili9341_set_address(x, y, (uint16_t) (x + width - 1U), (uint16_t) (y + height - 1U), true);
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

    err = r_ili9341_set_address(x, y, (uint16_t) (x + width - 1U), y, true);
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

    err = r_ili9341_set_address(x, y, x, (uint16_t) (y + height - 1U), true);
    if (FSP_SUCCESS != err) { return err; }

    return R_ILI9341_DrawColorBurst(color, height);
}

/*******************************************************************************************************************//**
 * @brief Full-duplex SPI blocking transfer (used for display ID readback).
 **********************************************************************************************************************/
static fsp_err_t r_ili9341_spi_write_read_blocking(uint8_t const * const p_tx, uint8_t * const p_rx, uint32_t length)
{
    fsp_err_t err;
    uint32_t  wait_loops    = 0U;
    uint32_t  timeout_loops = R_ILI9341_SPI_TIMEOUT_LOOPS;

    if (!g_r_ili9341_spi_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((NULL == p_tx) || (NULL == p_rx) || (0U == length))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_ili9341_spi_done  = false;
    g_r_ili9341_spi_error = false;

    err = R_SPI_WriteRead(&g_spi_master_ctrl, p_tx, p_rx, length, SPI_BIT_WIDTH_8_BITS);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    if (length <= ((UINT32_MAX - timeout_loops) / 100U))
    {
        timeout_loops += length * 100U;
    }
    else
    {
        timeout_loops = UINT32_MAX;
    }

    while ((!g_r_ili9341_spi_done) && (!g_r_ili9341_spi_error))
    {
        if (wait_loops >= timeout_loops)
        {
            (void) R_SPI_Close(&g_spi_master_ctrl);
            g_r_ili9341_spi_opened = false;
            g_r_ili9341_spi_done   = false;
            g_r_ili9341_spi_error  = false;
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
 * @brief Returns the wire bytes per pixel for the active controller.
 **********************************************************************************************************************/
static uint32_t r_ili9341_bytes_per_pixel(void)
{
    return (R_LCD_CTRL_ILI9488 == g_r_lcd_controller) ? 3U : 2U;
}

/*******************************************************************************************************************//**
 * @brief Detects the panel controller from ID4 (0xD3) and RDDID (0x04) after hardware reset.
 **********************************************************************************************************************/
static void r_ili9341_detect_controller(void)
{
#if (1U == R_LCD_AUTO_DETECT)
    uint8_t  id_d3[4] = { 0U, 0U, 0U, 0U };
    uint8_t  id_04[4] = { 0U, 0U, 0U, 0U };
    uint32_t i;

    g_r_lcd_controller = R_LCD_CONTROLLER;

    (void) r_ili9341_read_id_cmd(0xD3U, id_d3);
    (void) r_ili9341_read_id_cmd(0x04U, id_04);

    for (i = 0U; i < 3U; ++i)
    {
        uint8_t const a3 = id_d3[i];
        uint8_t const b3 = id_d3[i + 1U];
        uint8_t const a4 = id_04[i];
        uint8_t const b4 = id_04[i + 1U];

        if (((0x94U == a3) && (0x88U == b3)) || ((0x94U == a4) && (0x88U == b4)))
        {
            g_r_lcd_controller = R_LCD_CTRL_ILI9488;
            return;
        }
        if (((0x77U == a3) && (0x96U == b3)) || ((0x77U == a4) && (0x96U == b4)))
        {
            g_r_lcd_controller = R_LCD_CTRL_ST7796;
            return;
        }
        if (((0x93U == a3) && (0x41U == b3)) || ((0x93U == a4) && (0x41U == b4)))
        {
            g_r_lcd_controller = R_LCD_CTRL_ILI9341;
            return;
        }
    }
#else
    g_r_lcd_controller = R_LCD_CONTROLLER;
#endif
}

/*******************************************************************************************************************//**
 * @brief Converts one host RGB565 color to the active controller's SPI wire format.
 *
 * @details
 * ILI9488 over 4-wire SPI requires 18-bit RGB666 pixels (3 bytes); ILI9341 and ST7796 use 16-bit RGB565 (2 bytes).
 **********************************************************************************************************************/
static uint32_t r_ili9341_pack_pixel(uint16_t color, uint8_t * const p_out)
{
    if (R_LCD_CTRL_ILI9488 == g_r_lcd_controller)
    {
        p_out[0] = (uint8_t) ((color >> 8U) & 0xF8U);
        p_out[1] = (uint8_t) ((color >> 3U) & 0xFCU);
        p_out[2] = (uint8_t) ((color << 3U) & 0xF8U);
        return 3U;
    }

    p_out[0] = (uint8_t) (color >> 8U);
    p_out[1] = (uint8_t) (color & 0xFFU);
    return 2U;
}

/*******************************************************************************************************************//**
 * @brief FSP SPI master interrupt callback configured in hal_data.c.
 * @req RDISP-CR-002
 **********************************************************************************************************************/
void spi_master_callback(spi_callback_args_t * p_args)
{
#if (R_ILI9341_ASYNC_ENABLE != 0U)
    if (g_r_ili9341_async_busy)
    {
        r_ili9341_async_cb_t const cb  = g_r_ili9341_async_cb;
        void * const               ctx = g_r_ili9341_async_ctx;
        bool const                 ok  = (NULL != p_args) && (SPI_EVENT_TRANSFER_COMPLETE == p_args->event);

        g_r_ili9341_async_busy = false;
        g_r_ili9341_async_cb   = NULL;
        g_r_ili9341_async_ctx  = NULL;
        g_r_ili9341_spi_done   = ok;
        g_r_ili9341_spi_error  = !ok;
        (void) r_ili9341_cs_deselect();

        if (NULL != cb)
        {
            cb(ok ? FSP_SUCCESS : FSP_ERR_ABORTED, ctx);
        }
        return;
    }
#endif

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

    /* Validate before anything reaches the panel (previously the command byte was already sent). */
    if ((0U != len) && (NULL == p_data))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* Keep CS asserted across the whole command + parameter sequence, switching DC inside it. */
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }

    err = r_ili9341_cs_select();
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_SpiSend(cmd);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err)
    {
        (void) r_ili9341_cs_deselect();
        return err;
    }

    for (index = 0U; index < len; index++)
    {
        err = R_ILI9341_SpiSend(p_data[index]);
        if (FSP_SUCCESS != err)
        {
            (void) r_ili9341_cs_deselect();
            return err;
        }
    }

    return r_ili9341_cs_deselect();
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
