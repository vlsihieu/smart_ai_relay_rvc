/*******************************************************************************************************************//**
 * @file r_wdt_ext.h
 * @brief External hardware watchdog service for the Smart Relay v2 board (ROHM BD37B34 + replacement BD37B28/29).
 *
 * @details
 *  The schematic connects the reset/WDT supervisor to two MCU GPIOs:
 *   - WDT_EN  (P206) : high = watchdog ON, low = OFF (10K pull-up on board).
 *   - WDT_CLK (P205) : rising edge >= 0.5 us feeds the watchdog; timeout ~200 ms (C44/C45 = 100 nF).
 *  The driver keeps the watchdog disabled during boot/demo bring-up and enables it only for the application runtime.
 *  Traceability: D2-WDT-001..004.
 **********************************************************************************************************************/

#ifndef R_WDT_EXT_H_
#define R_WDT_EXT_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** D2-WDT-001: disable external WDT for safe boot / bring-up (P206 low, P205 low). */
void R_WDT_EXT_Init(void);

/** D2-WDT-002: enable external WDT (P206 high) and send an initial CLK pulse. Requires 1 ms tick ISR running. */
void R_WDT_EXT_Enable(void);

/** D2-WDT-003: disable external WDT (P206 low). Used before software reset / factory reset. */
void R_WDT_EXT_Disable(void);

/** D2-WDT-003: periodic service from the runtime loop (kicks every ~50 ms while enabled). */
void R_WDT_EXT_Service(void);

/**
 * D2-WDT-004: kick now (guarded to >= 5 ms spacing) for long blocking operations such as Data Flash erase/write.
 * Call between 64-byte flash blocks/chunks so the 200 ms hardware timeout is never exceeded.
 */
void R_WDT_EXT_KickNow(void);

/** D2-WDT-002: 1 ms tick hook from SysTick_Handler. */
void R_WDT_EXT_TickIsr(void);

/** D2-WDT-001: true while the external watchdog is enabled. */
bool     R_WDT_EXT_IsEnabled(void);
uint32_t R_WDT_EXT_GetKickCount(void);

#ifdef __cplusplus
}
#endif

#endif /* R_WDT_EXT_H_ */
