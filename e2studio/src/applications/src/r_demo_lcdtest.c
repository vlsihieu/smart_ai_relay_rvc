/*******************************************************************************************************************//**
 * @file r_demo_lcdtest.c
 * @brief Multi-controller TFT probe for the Smart Relay Display V1 board (3.2" module on the 14-pin U1 header).
 *
 * @details
 * The board wires the LCD module (standard 14-pin TFT header) to the MCU as:
 *   CS=P406, MISO=P700, MOSI=P701, SCK=P702, DC=P703, RESET=P704.
 *
 * This probe uses the same FSP SPI master path as the production LCD driver (fast, verified working), and tries each
 * candidate controller with a minimal init + solid full-screen fill. The colour shown identifies the controller:
 *
 *   RED      -> ILI9341  240x320 RGB565
 *   GREEN    -> ST7789   240x320 RGB565
 *   BLUE     -> ST7796   240x320 RGB565
 *   YELLOW   -> ILI9488  240x320 RGB666 (3 bytes/px)
 *   MAGENTA  -> ILI9486  240x320 RGB565
 *   CYAN     -> HX8357   240x320 RGB565
 *
 * Each phase lasts 5 s and repeats forever. Every phase also logs ID registers 0xD3, 0x04, 0x0B (MADCTL), 0x0C (COLMOD),
 * 0x09 (DISPSTAT), 0x0A (POWMODE) over RTT. Reading back the written COLMOD (0x55/0x66) proves the controller is alive
 * even when it does not implement the ID commands.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include "hal_data.h"
#include "bsp_pin_cfg.h"
#include "r_ili9341.h"
#include "r_demo.h"
#include "common_utils.h"

#define LCDTEST_PHASE_SECONDS    (5U)
#define LCDTEST_TX_BUFSIZE       (512U)
#define LCDTEST_PHASE_WIDTH      (240U)
#define LCDTEST_PHASE_HEIGHT     (320U)

typedef struct st_lcdtest_phase
{
    char const * name;
    uint8_t      colmod;
    uint8_t      bpp;
    bool         invert;
    uint16_t     color;
} lcdtest_phase_t;

static lcdtest_phase_t const g_lcdtest_phases[] =
{
    { "ILI9341  RED",     0x55U, 2U, false, 0xF800U },
    { "ST7789   GREEN",   0x55U, 2U, true,  0x07E0U },
    { "ST7796   BLUE",    0x55U, 2U, true,  0x001FU },
    { "ILI9488  YELLOW",  0x66U, 3U, false, 0xFFE0U },
    { "ILI9486  MAGENTA", 0x55U, 2U, false, 0xF81FU },
    { "HX8357   CYAN",    0x55U, 2U, false, 0x07FFU },
};

static uint8_t g_lcdtest_tx_buf[LCDTEST_TX_BUFSIZE];

static void lcdtest_pin_diag(char const * const p_name, bsp_io_port_pin_t pin)
{
    bsp_io_level_t low_read  = BSP_IO_LEVEL_HIGH;
    bsp_io_level_t high_read = BSP_IO_LEVEL_LOW;

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, pin, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinRead(&g_ioport_ctrl, pin, &low_read);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, pin, BSP_IO_LEVEL_HIGH);
    (void) R_IOPORT_PinRead(&g_ioport_ctrl, pin, &high_read);

    APP_PRINT("[LCDTEST] pin %s: drive LOW -> read %u, drive HIGH -> read %u\r\n",
              p_name, (unsigned int) low_read, (unsigned int) high_read);
}

static fsp_err_t lcdtest_cmd_data(uint8_t command, uint8_t const * const p_data, uint32_t length)
{
    fsp_err_t err;
    uint32_t  index;

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }

    err = R_ILI9341_SpiSend(command);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
        return err;
    }

    if (0U != length)
    {
        err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
        if (FSP_SUCCESS != err)
        {
            (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
            return err;
        }

        for (index = 0U; index < length; ++index)
        {
            err = R_ILI9341_SpiSend(p_data[index]);
            if (FSP_SUCCESS != err)
            {
                (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
                return err;
            }
        }
    }

    return R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
}

static fsp_err_t lcdtest_cmd(uint8_t command)
{
    return lcdtest_cmd_data(command, NULL, 0U);
}

static fsp_err_t lcdtest_fill(uint16_t width, uint16_t height, uint16_t color, uint8_t bpp)
{
    fsp_err_t err;
    uint8_t   caset[4];
    uint8_t   paset[4];
    uint32_t  pixels_left;
    uint32_t  pixels_per_block = LCDTEST_TX_BUFSIZE / (uint32_t) bpp;
    uint32_t  index;

    caset[0] = 0U;
    caset[1] = 0U;
    caset[2] = (uint8_t) ((uint16_t) (width - 1U) >> 8U);
    caset[3] = (uint8_t) ((uint16_t) (width - 1U) & 0xFFU);
    paset[0] = 0U;
    paset[1] = 0U;
    paset[2] = (uint8_t) ((uint16_t) (height - 1U) >> 8U);
    paset[3] = (uint8_t) ((uint16_t) (height - 1U) & 0xFFU);

    err = lcdtest_cmd_data(0x2AU, caset, 4U);
    if (FSP_SUCCESS != err) { return err; }
    err = lcdtest_cmd_data(0x2BU, paset, 4U);
    if (FSP_SUCCESS != err) { return err; }

    if (3U == bpp)
    {
        uint8_t const r = (uint8_t) (((color >> 11U) & 0x1FU) << 3U);
        uint8_t const g = (uint8_t) (((color >> 5U)  & 0x3FU) << 2U);
        uint8_t const b = (uint8_t) ((color & 0x1FU) << 3U);

        for (index = 0U; index < pixels_per_block; ++index)
        {
            g_lcdtest_tx_buf[(index * 3U) + 0U] = r;
            g_lcdtest_tx_buf[(index * 3U) + 1U] = g;
            g_lcdtest_tx_buf[(index * 3U) + 2U] = b;
        }
    }
    else
    {
        uint8_t const hi = (uint8_t) (color >> 8U);
        uint8_t const lo = (uint8_t) (color & 0xFFU);

        for (index = 0U; index < pixels_per_block; ++index)
        {
            g_lcdtest_tx_buf[(index * 2U) + 0U] = hi;
            g_lcdtest_tx_buf[(index * 2U) + 1U] = lo;
        }
    }

    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }
    err = R_ILI9341_SpiSend(0x2CU);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
        return err;
    }
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err)
    {
        (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
        return err;
    }

    pixels_left = (uint32_t) width * (uint32_t) height;

    while (pixels_left > 0U)
    {
        uint32_t const chunk = (pixels_left > pixels_per_block) ? pixels_per_block : pixels_left;

        err = R_ILI9341_SpiWriteBlocking(g_lcdtest_tx_buf, chunk * (uint32_t) bpp);
        if (FSP_SUCCESS != err)
        {
            (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
            return err;
        }

        pixels_left -= chunk;
    }

    return R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
}

static void lcdtest_log_reg(char const * const p_name, uint8_t cmd)
{
    uint8_t   reply[4] = { 0U, 0U, 0U, 0U };
    fsp_err_t err = R_ILI9341_ReadIdCmd(cmd, reply);

    APP_PRINT("[LCDTEST]   %s (0x%02X) err=%d = %02X %02X %02X %02X\r\n",
              p_name, (unsigned int) cmd, (int) err,
              (unsigned int) reply[0], (unsigned int) reply[1],
              (unsigned int) reply[2], (unsigned int) reply[3]);
}

static fsp_err_t lcdtest_phase_init(lcdtest_phase_t const * const p_phase)
{
    fsp_err_t err;
    uint8_t   madctl = 0x48U;   /* MX + BGR, portrait 240x320 (MV=0 on every candidate controller). */

    /* Hardware reset pulse. */
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_LOW);
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(50U, BSP_DELAY_UNITS_MILLISECONDS);
    err = R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_HIGH);
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);

    err = lcdtest_cmd(0x01U);   /* SWRESET */
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);

    err = lcdtest_cmd(0x11U);   /* SLPOUT */
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);

    err = lcdtest_cmd_data(0x36U, &madctl, 1U);              /* MADCTL */
    if (FSP_SUCCESS != err) { return err; }
    err = lcdtest_cmd_data(0x3AU, &p_phase->colmod, 1U);     /* COLMOD */
    if (FSP_SUCCESS != err) { return err; }

    if (p_phase->invert)
    {
        err = lcdtest_cmd(0x21U);   /* INVON */
        if (FSP_SUCCESS != err) { return err; }
    }

    err = lcdtest_cmd(0x29U);       /* DISPON */
    if (FSP_SUCCESS != err) { return err; }
    R_BSP_SoftwareDelay(100U, BSP_DELAY_UNITS_MILLISECONDS);

    return FSP_SUCCESS;
}

static void lcdtest_phase_log_reg(char const * const p_name, uint8_t cmd)
{
    uint8_t   reply[4] = { 0U, 0U, 0U, 0U };
    fsp_err_t err = R_ILI9341_ReadIdCmd(cmd, reply);

    APP_PRINT("[LCDTEST] %s (0x%02X) err=%d = %02X %02X %02X %02X\r\n",
              p_name, (unsigned int) cmd, (int) err,
              (unsigned int) reply[0], (unsigned int) reply[1],
              (unsigned int) reply[2], (unsigned int) reply[3]);
}

static void lcdtest_dc_walk(void)
{
    uint32_t cycle;

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
    APP_PRINT("[LCDTEST] D/C walk: P703 HIGH/LOW 1 s each, 4 cycles - measure module D/C pin with a multimeter\r\n");

    for (cycle = 0U; cycle < 4U; ++cycle)
    {
        (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_HIGH);
        APP_PRINT("[LCDTEST]   D/C = HIGH (3.3 V expected on module pin D/C)\r\n");
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);

        (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
        APP_PRINT("[LCDTEST]   D/C = LOW (0 V expected on module pin D/C)\r\n");
        R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
    }
}

/*******************************************************************************************************************//**
 * @brief Detects whether the module's D/C pin is actually seeing the MCU P703 level.
 *
 * @details Sends 0x36 (MADCTL) then a DATA byte of 0x28. If D/C reaches the panel, 0x28 is only the MADCTL parameter
 * and the display stays ON (RDDPM 0x0A stays 0x9C). If D/C is stuck LOW at the panel, the byte is executed as the
 * DISPOFF command and RDDPM loses the Display-ON bit (0x9C -> 0x98).
 **********************************************************************************************************************/
static void lcdtest_dc_path_test(void)
{
    uint8_t byte_28 = 0x28U;

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_CS_PIN, BSP_IO_LEVEL_HIGH);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_DC_PIN, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_LOW);
    R_BSP_SoftwareDelay(50U, BSP_DELAY_UNITS_MILLISECONDS);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, R_ILI9341_RESET_PIN, BSP_IO_LEVEL_HIGH);
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);

    (void) lcdtest_cmd(0x01U);
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);
    (void) lcdtest_cmd(0x11U);
    R_BSP_SoftwareDelay(250U, BSP_DELAY_UNITS_MILLISECONDS);
    (void) lcdtest_cmd(0x29U);
    R_BSP_SoftwareDelay(100U, BSP_DELAY_UNITS_MILLISECONDS);

    APP_PRINT("[LCDTEST] --- D/C data-path test ---\r\n");
    lcdtest_phase_log_reg("RDDPM before/0A", 0x0AU);

    (void) lcdtest_cmd_data(0x36U, &byte_28, 1U);

    lcdtest_phase_log_reg("RDDPM after /0A", 0x0AU);
    lcdtest_phase_log_reg("MADCTL read /0B", 0x0BU);
}

/*******************************************************************************************************************//**
 * @brief Diagnostic entry point: cycles panel controllers/resolutions to identify the fitted TFT.
 **********************************************************************************************************************/

void R_DEMO_LcdTest_Run(void)
{
    uint32_t phase;
    fsp_err_t err;

    APP_PRINT("\r\n[LCDTEST] Multi-controller TFT probe over FSP SPI (CS=P406, MISO=P700, MOSI=P701, SCK=P702, DC=P703, RST=P704)\r\n");
    APP_PRINT("[LCDTEST] RED=ILI9341 GREEN=ST7789 BLUE=ST7796 YELLOW=ILI9488 MAGENTA=ILI9486 CYAN=HX8357\r\n");

    err = R_ILI9341_SpiInit();
    APP_PRINT("[LCDTEST] R_ILI9341_SpiInit() = %d\r\n", (int) err);
    if (FSP_SUCCESS != err)
    {
        for (;;)
        {
            R_BSP_SoftwareDelay(1000U, BSP_DELAY_UNITS_MILLISECONDS);
        }
    }

    lcdtest_pin_diag("DC/P703",    R_ILI9341_DC_PIN);
    lcdtest_pin_diag("CS/P406",    R_ILI9341_CS_PIN);
    lcdtest_pin_diag("RESET/P704", R_ILI9341_RESET_PIN);

    lcdtest_dc_walk();
    lcdtest_dc_path_test();

    for (;;)
    {
        for (phase = 0U; phase < (sizeof(g_lcdtest_phases) / sizeof(g_lcdtest_phases[0])); ++phase)
        {
            lcdtest_phase_t const * const p_phase = &g_lcdtest_phases[phase];

            APP_PRINT("[LCDTEST] Phase %u: %s\r\n", (unsigned int) phase, p_phase->name);

            err = lcdtest_phase_init(p_phase);
            APP_PRINT("[LCDTEST]   init err=%d\r\n", (int) err);

            lcdtest_log_reg("ID4/D3",   0xD3U);
            lcdtest_log_reg("RDDID/04", 0x04U);
            lcdtest_log_reg("MADCTL/0B", 0x0BU);
            lcdtest_log_reg("COLMOD/0C", 0x0CU);
            lcdtest_log_reg("DISPSTAT/09", 0x09U);
            lcdtest_log_reg("POWMODE/0A", 0x0AU);

            err = lcdtest_fill(LCDTEST_PHASE_WIDTH, LCDTEST_PHASE_HEIGHT, p_phase->color, p_phase->bpp);
            APP_PRINT("[LCDTEST]   fill err=%d\r\n", (int) err);

            R_BSP_SoftwareDelay(LCDTEST_PHASE_SECONDS * 1000U, BSP_DELAY_UNITS_MILLISECONDS);
        }
    }
}
