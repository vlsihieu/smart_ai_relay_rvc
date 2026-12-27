/*******************************************************************************************************************//**
 * @file r_wdt_ext.c
 * @brief External hardware watchdog service implementation (GPIO-fed BD37B34/BD37B28/BD37B29 supervisor).
 *
 * @details Traceability: [D2-WDT-001] init/disable, [D2-WDT-002] enable/pulse, [D2-WDT-003] runtime service,
 *          [D2-WDT-004] flash-safe kick guard. Uses the 1 ms SysTick tick already running for LVGL in APP builds.
 **********************************************************************************************************************/

#include <stddef.h>
#include "r_wdt_ext.h"
#include "bsp_pin_cfg.h"
#include "hal_data.h"
#include "r_ioport.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_WDT_EXT_SERVICE_PERIOD_MS   (50U) /**< Runtime kick period, well below ~200 ms hardware timeout. */
#define R_WDT_EXT_KICK_GUARD_MS       (5U)  /**< Minimum spacing for forced kicks during flash operations. */
#define R_WDT_EXT_PULSE_WIDTH_US      (2U)  /**< BD37B34 CLK high pulse width (>= 0.5 us required). */

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static volatile uint32_t s_tick_ms;
static volatile bool     s_enabled;
static uint32_t          s_last_kick_ms;
static uint32_t          s_kick_count;

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/
static void r_wdt_ext_pulse(void)
{
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_CLK_Pin, BSP_IO_LEVEL_HIGH);
    R_BSP_SoftwareDelay(R_WDT_EXT_PULSE_WIDTH_US, BSP_DELAY_UNITS_MICROSECONDS);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_CLK_Pin, BSP_IO_LEVEL_LOW);
    s_last_kick_ms = s_tick_ms;
    s_kick_count++;
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/
/*******************************************************************************************************************//**
 * @brief Drives WDT_EN/WDT_CLK low (watchdog disabled) and clears service state.
 **********************************************************************************************************************/

void R_WDT_EXT_Init(void)
{
    /* [D2-WDT-001] Disable WDT until the application runtime is fully initialized. */
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_EN_Pin, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_CLK_Pin, BSP_IO_LEVEL_LOW);
    s_enabled      = false;
    s_last_kick_ms = s_tick_ms;
    s_kick_count   = 0U;
}

/*******************************************************************************************************************//**
 * @brief Enables the external watchdog (WDT_EN high) and kicks it immediately.
 **********************************************************************************************************************/

void R_WDT_EXT_Enable(void)
{
    if (s_enabled)
    {
        return;
    }

    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_CLK_Pin, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_EN_Pin, BSP_IO_LEVEL_HIGH);
    s_enabled      = true;
    s_last_kick_ms = s_tick_ms;
    r_wdt_ext_pulse(); /* Start the watchdog window with a clean edge. */
}

/*******************************************************************************************************************//**
 * @brief Disables the external watchdog (both pins low).
 **********************************************************************************************************************/

void R_WDT_EXT_Disable(void)
{
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_EN_Pin, BSP_IO_LEVEL_LOW);
    (void) R_IOPORT_PinWrite(&g_ioport_ctrl, WDT_CLK_Pin, BSP_IO_LEVEL_LOW);
    s_enabled = false;
}

/*******************************************************************************************************************//**
 * @brief Kicks the external watchdog when the 50 ms service period has elapsed.
 **********************************************************************************************************************/

void R_WDT_EXT_Service(void)
{
    if ((!s_enabled) || ((uint32_t) (s_tick_ms - s_last_kick_ms) < R_WDT_EXT_SERVICE_PERIOD_MS))
    {
        return;
    }
    r_wdt_ext_pulse();
}

/*******************************************************************************************************************//**
 * @brief Forces an immediate watchdog kick, rate-limited to 5 ms spacing.
 **********************************************************************************************************************/

void R_WDT_EXT_KickNow(void)
{
    if ((!s_enabled) || ((uint32_t) (s_tick_ms - s_last_kick_ms) < R_WDT_EXT_KICK_GUARD_MS))
    {
        return;
    }
    r_wdt_ext_pulse();
}

/*******************************************************************************************************************//**
 * @brief Advances the 1 ms software tick (called from SysTick).
 **********************************************************************************************************************/

void R_WDT_EXT_TickIsr(void)
{
    s_tick_ms++;
}

/*******************************************************************************************************************//**
 * @brief Returns true while the external watchdog is enabled.
 **********************************************************************************************************************/

bool R_WDT_EXT_IsEnabled(void)
{
    return s_enabled;
}

/*******************************************************************************************************************//**
 * @brief Returns the total number of watchdog kicks since init.
 **********************************************************************************************************************/

uint32_t R_WDT_EXT_GetKickCount(void)
{
    return s_kick_count;
}
