/*******************************************************************************************************************//**
 * @file r_system_service_cfg.h
 * @brief Smart Relay v2 (RA6M5) MCU infrastructure configuration for the R_SYSTEM_SVC service layer.
 *
 * @details
 * Isolates hardware-dependent infrastructure switches (Watchdog integration, minimum WDT refresh guard,
 * heartbeat cadence, firmware semantic version, and board identification) from core R_SYSTEM_SVC logic.
 *
 * @req RSYS-CR-001
 **********************************************************************************************************************/

#ifndef R_SYSTEM_SERVICE_CFG_H_
#define R_SYSTEM_SERVICE_CFG_H_

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_SYSTEM_SVC_CFG R_SYSTEM Service Configuration
 * @{
 **********************************************************************************************************************/

/** [RSYS-CR-001] Firmware semantic version reported by R_SYS_SVC_GetInfo(). */
#define R_SYS_SVC_FW_VERSION_MAJOR      (2U)
#define R_SYS_SVC_FW_VERSION_MINOR      (0U)
#define R_SYS_SVC_FW_VERSION_PATCH      (0U)

/** [RSYS-CR-001] Board identification string. */
#define R_SYS_SVC_BOARD_NAME            "Smart Relay v2 (RA6M5)"

/**
 * [RSYS-CR-001] Enable FSP Watchdog (r_wdt) integration.
 * Set to 1U when a g_wdt0 stack is configured in FSP Smart Configurator; 0U for safe no-op mode.
 */
#ifndef R_SYS_SVC_ENABLE_WDT
#define R_SYS_SVC_ENABLE_WDT            (0U)
#endif

/** [RSYS-CR-001] Minimum interval (ms) between consecutive WDT refreshes (0U disables window guard). */
#define R_SYS_SVC_WDT_MIN_REFRESH_MS    (10U)

/** [RSYS-CR-001] Periodic system heartbeat interval (ms) tracked inside R_SYS_SVC_Process(). */
#define R_SYS_SVC_HEARTBEAT_PERIOD_MS   (1000U)

/** [RSYS-CR-001] Default super-loop tick period recommendation (ms). */
#define R_SYS_SVC_DEFAULT_TICK_MS       (1U)

/*******************************************************************************************************************//**
 * @} (end defgroup R_SYSTEM_SVC_CFG)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_SYSTEM_SERVICE_CFG_H_ */
