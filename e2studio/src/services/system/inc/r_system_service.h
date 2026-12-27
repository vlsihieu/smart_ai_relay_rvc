/*******************************************************************************************************************//**
 * @file r_system_service.h
 * @brief Public interface for the R_SYSTEM_SVC MCU infrastructure service layer (Renesas RA6M5 FSP).
 *
 * @details
 * Provides non-blocking, O(1) MCU core infrastructure services reusable by upper application layers
 * without any upward dependency on app/ or peripheral modules:
 * - Monotonic 32-bit tick timebase and 64-bit uptime tracking (wraparound-safe delta calculation).
 * - Watchdog (WDT) refresh wrapper with minimum-interval guard and diagnostic counters.
 * - MCU reset-reason decoding (RA6M5 RSTSR0/RSTSR1) and controlled software reset with pre-reset safety hook.
 * - 128-bit MCU Unique ID and firmware version reporting.
 * - Portable ARM Cortex-M33 PRIMASK critical-section primitives.
 *
 * @req RSYS-CR-001, RSYS-CR-002, RSYS-CR-003, RSYS-CR-016, RSYS-CR-020, RSYS-CR-021
 **********************************************************************************************************************/

#ifndef R_SYSTEM_SERVICE_H_
#define R_SYSTEM_SERVICE_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_data.h"
#include "r_system_service_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_SYSTEM_SVC R_SYSTEM MCU Infrastructure Service
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RSYS-CR-002] Length of Renesas RA6M5 hardware Unique ID in bytes (128 bits). */
#define R_SYS_SVC_UID_BYTE_LEN          (16U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Decoded MCU reset cause captured during R_SYS_SVC_Init().
 * @req RSYS-CR-002, RSYS-CR-013
 */
typedef enum e_r_sys_svc_reset_reason
{
    R_SYS_SVC_RESET_UNKNOWN      = 0U, /**< Unrecognized or cleared reset flags. */
    R_SYS_SVC_RESET_POR          = 1U, /**< Power-On Reset (RSTSR0.PORF). */
    R_SYS_SVC_RESET_PIN          = 2U, /**< External RES# pin reset. */
    R_SYS_SVC_RESET_WDT          = 3U, /**< Watchdog Timer reset (RSTSR1.WDTRF). */
    R_SYS_SVC_RESET_IWDT         = 4U, /**< Independent Watchdog Timer reset (RSTSR1.IWDTRF). */
    R_SYS_SVC_RESET_SOFTWARE     = 5U, /**< Software reset via NVIC_SystemReset() (RSTSR1.SWRF). */
    R_SYS_SVC_RESET_LVD          = 6U, /**< Low-Voltage Detection reset (RSTSR0.LVD0RF/1RF/2RF). */
    R_SYS_SVC_RESET_DEEP_STANDBY = 7U  /**< Deep Software Standby wake reset (RSTSR0.DPSRSTF). */
} r_sys_svc_reset_reason_t;

/**
 * @brief 128-bit Renesas RA6M5 MCU Unique ID container.
 * @req RSYS-CR-002, RSYS-CR-017
 */
typedef struct st_r_sys_svc_uid
{
    uint8_t bytes[R_SYS_SVC_UID_BYTE_LEN]; /**< Raw 16-byte hardware unique ID. */
} r_sys_svc_uid_t;

/**
 * @brief Static hardware and firmware identification snapshot returned by R_SYS_SVC_GetInfo().
 * @req RSYS-CR-003, RSYS-CR-018
 */
typedef struct st_r_sys_svc_info
{
    uint8_t                  fw_major;     /**< Firmware major version. */
    uint8_t                  fw_minor;     /**< Firmware minor version. */
    uint8_t                  fw_patch;     /**< Firmware patch version. */
    bool                     wdt_enabled;  /**< True if R_SYS_SVC_ENABLE_WDT is active. */
    r_sys_svc_reset_reason_t reset_reason; /**< Cached MCU reset reason at boot. */
    r_sys_svc_uid_t          uid;          /**< Cached 128-bit MCU Unique ID. */
} r_sys_svc_info_t;

/**
 * @brief Consolidated runtime telemetry snapshot returned by R_SYS_SVC_Process() / R_SYS_SVC_GetStatus().
 * @req RSYS-CR-003, RSYS-CR-019
 */
typedef struct st_r_sys_svc_status
{
    bool     initialized;       /**< True while R_SYSTEM_SVC is open. */
    uint32_t tick_ms;           /**< Current monotonic 32-bit millisecond tick counter. */
    uint64_t uptime_ms;         /**< Total accumulated uptime in milliseconds. */
    uint32_t uptime_sec;        /**< Saturating uptime in whole seconds. */
    uint32_t heartbeat_count;   /**< Saturating count of R_SYS_SVC_HEARTBEAT_PERIOD_MS ticks. */
    uint32_t wdt_refresh_count; /**< Saturating count of successful WDT refreshes. */
    uint32_t wdt_err_count;     /**< Saturating count of failed WDT refresh attempts. */
} r_sys_svc_status_t;

/**
 * @brief Optional pre-reset safety callback registered by upper application layer.
 * @details Invoked by R_SYS_SVC_SoftReset() immediately before issuing NVIC_SystemReset() so
 *          the application can place outputs (e.g., relays) into fail-safe state without creating
 *          any upward include dependency from services/ to app/.
 * @req RSYS-CR-015, RSYS-CR-016
 */
typedef void (*r_sys_svc_pre_reset_cb_t)(void);

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

fsp_err_t                R_SYS_SVC_Init(void);
fsp_err_t                R_SYS_SVC_Close(void);
bool                     R_SYS_SVC_IsReady(void);
fsp_err_t                R_SYS_SVC_Process(uint32_t elapsed_ms, r_sys_svc_status_t * const p_status);

void                     R_SYS_SVC_TickIsr(uint32_t tick_ms);
uint32_t                 R_SYS_SVC_GetTickMs(void);
uint32_t                 R_SYS_SVC_GetElapsedMs(uint32_t prev_tick_ms);
uint64_t                 R_SYS_SVC_GetUptimeMs(void);
uint32_t                 R_SYS_SVC_GetUptimeSec(void);

fsp_err_t                R_SYS_SVC_WdtRefresh(void);
fsp_err_t                R_SYS_SVC_WdtRefreshForce(void);
r_sys_svc_reset_reason_t R_SYS_SVC_GetResetReason(void);
char const             * R_SYS_SVC_ResetReasonToString(r_sys_svc_reset_reason_t reason);
fsp_err_t                R_SYS_SVC_RegisterPreResetCallback(r_sys_svc_pre_reset_cb_t p_cb);
fsp_err_t                R_SYS_SVC_SoftReset(void);

fsp_err_t                R_SYS_SVC_GetInfo(r_sys_svc_info_t * const p_info);
fsp_err_t                R_SYS_SVC_GetStatus(r_sys_svc_status_t * const p_status);

uint32_t                 R_SYS_SVC_CriticalEnter(void);
void                     R_SYS_SVC_CriticalExit(uint32_t primask);

/*******************************************************************************************************************//**
 * @} (end defgroup R_SYSTEM_SVC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_SYSTEM_SERVICE_H_ */
