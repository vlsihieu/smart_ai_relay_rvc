/*******************************************************************************************************************//**
 * @file r_system_service.c
 * @brief Implementation of the R_SYSTEM_SVC MCU infrastructure service for Smart Relay v2 (Renesas RA6M5).
 *
 * @req RSYS-CR-004, RSYS-CR-005, RSYS-CR-006, RSYS-CR-007, RSYS-CR-008, RSYS-CR-009, RSYS-CR-010,
 *      RSYS-CR-011, RSYS-CR-012, RSYS-CR-013, RSYS-CR-014, RSYS-CR-015, RSYS-CR-016, RSYS-CR-017,
 *      RSYS-CR-018, RSYS-CR-019, RSYS-CR-020, RSYS-CR-021, RSYS-CR-022
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_system_service.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_SYS_SVC_MS_PER_SECOND         (1000U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_sys_svc_runtime
{
    bool                     opened;
    volatile uint32_t        tick_ms;
    uint64_t                 uptime_ms;
    uint32_t                 uptime_sec;
    uint32_t                 heartbeat_accum_ms;
    uint32_t                 heartbeat_count;
    uint32_t                 wdt_dwell_ms;
    uint32_t                 wdt_refresh_count;
    uint32_t                 wdt_err_count;
    r_sys_svc_reset_reason_t reset_reason;
    r_sys_svc_uid_t          uid;
    r_sys_svc_pre_reset_cb_t p_pre_reset_cb;
} r_sys_svc_runtime_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t                 r_sys_svc_sat_add_u32(uint32_t value, uint32_t increment);
static uint64_t                 r_sys_svc_sat_add_u64(uint64_t value, uint64_t increment);
static r_sys_svc_reset_reason_t r_sys_svc_read_reset_reason(void);
static void                     r_sys_svc_read_unique_id(r_sys_svc_uid_t * const p_uid);
static void                     r_sys_svc_fill_status(r_sys_svc_status_t * const p_status);
static fsp_err_t                r_sys_svc_wdt_refresh_hw(void);
static void                     r_sys_svc_hw_soft_reset(void);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_sys_svc_runtime_t g_r_sys_svc = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_SYSTEM_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_SYSTEM_SVC, captures MCU reset reason and 128-bit Unique ID, and opens WDT if enabled.
 * @req RSYS-CR-004, RSYS-CR-013, RSYS-CR-017, RSYS-CR-022
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_Init(void)
{
    /* [RSYS-CR-004] Prevent double initialization. */
    if (g_r_sys_svc.opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    memset(&g_r_sys_svc, 0, sizeof(g_r_sys_svc));

    /* [RSYS-CR-013, RSYS-CR-017] Capture hardware reset cause and 128-bit Unique ID once at startup. */
    g_r_sys_svc.reset_reason = r_sys_svc_read_reset_reason();
    r_sys_svc_read_unique_id(&g_r_sys_svc.uid);

    /* Prime WDT dwell timer so the first R_SYS_SVC_WdtRefresh() call is immediately eligible. */
    g_r_sys_svc.wdt_dwell_ms = R_SYS_SVC_WDT_MIN_REFRESH_MS;

#if (1U == R_SYS_SVC_ENABLE_WDT)
    {
        fsp_err_t const err = R_WDT_Open(&g_wdt0_ctrl, &g_wdt0_cfg);
        if (FSP_SUCCESS != err)
        {
            memset(&g_r_sys_svc, 0, sizeof(g_r_sys_svc));
            return err;
        }
    }
#endif

    g_r_sys_svc.opened = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief De-initializes R_SYSTEM_SVC and clears internal runtime records.
 * @req RSYS-CR-005
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_Close(void)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    memset(&g_r_sys_svc, 0, sizeof(g_r_sys_svc));

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_SYSTEM_SVC is initialized.
 * @req RSYS-CR-006
 **********************************************************************************************************************/
bool R_SYS_SVC_IsReady(void)
{
    return g_r_sys_svc.opened;
}

/*******************************************************************************************************************//**
 * @brief Advances monotonic uptime, heartbeat cadence, and WDT dwell timer non-blockingly in O(1) time.
 * @req RSYS-CR-007, RSYS-CR-010, RSYS-CR-021, RSYS-CR-022
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_Process(uint32_t elapsed_ms, r_sys_svc_status_t * const p_status)
{
    uint64_t uptime_sec_u64;

    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U == elapsed_ms)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    /* [RSYS-CR-010] Advance 64-bit uptime and saturating 32-bit uptime seconds. */
    g_r_sys_svc.uptime_ms = r_sys_svc_sat_add_u64(g_r_sys_svc.uptime_ms, (uint64_t) elapsed_ms);
    uptime_sec_u64        = g_r_sys_svc.uptime_ms / (uint64_t) R_SYS_SVC_MS_PER_SECOND;
    g_r_sys_svc.uptime_sec = (uptime_sec_u64 > (uint64_t) UINT32_MAX) ? UINT32_MAX : (uint32_t) uptime_sec_u64;

    /* Advance WDT minimum-refresh dwell counter with saturation protection. */
    g_r_sys_svc.wdt_dwell_ms = r_sys_svc_sat_add_u32(g_r_sys_svc.wdt_dwell_ms, elapsed_ms);

    /* Advance periodic system heartbeat counter. */
    if (0U != R_SYS_SVC_HEARTBEAT_PERIOD_MS)
    {
        g_r_sys_svc.heartbeat_accum_ms = r_sys_svc_sat_add_u32(g_r_sys_svc.heartbeat_accum_ms, elapsed_ms);

        if (g_r_sys_svc.heartbeat_accum_ms >= R_SYS_SVC_HEARTBEAT_PERIOD_MS)
        {
            uint32_t const beats = g_r_sys_svc.heartbeat_accum_ms / R_SYS_SVC_HEARTBEAT_PERIOD_MS;
            g_r_sys_svc.heartbeat_accum_ms %= R_SYS_SVC_HEARTBEAT_PERIOD_MS;
            g_r_sys_svc.heartbeat_count     = r_sys_svc_sat_add_u32(g_r_sys_svc.heartbeat_count, beats);
        }
    }

    if (NULL != p_status)
    {
        r_sys_svc_fill_status(p_status);
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Advances the monotonic 32-bit tick counter (safe to call from SysTick / GPT ISR or super-loop).
 * @req RSYS-CR-008
 **********************************************************************************************************************/
void R_SYS_SVC_TickIsr(uint32_t tick_ms)
{
    if (0U != tick_ms)
    {
        g_r_sys_svc.tick_ms += tick_ms;
    }
}

/*******************************************************************************************************************//**
 * @brief Returns the current monotonic 32-bit millisecond tick counter.
 * @req RSYS-CR-009
 **********************************************************************************************************************/
uint32_t R_SYS_SVC_GetTickMs(void)
{
    return g_r_sys_svc.tick_ms;
}

/*******************************************************************************************************************//**
 * @brief Computes wraparound-safe elapsed milliseconds since prev_tick_ms.
 * @req RSYS-CR-009
 **********************************************************************************************************************/
uint32_t R_SYS_SVC_GetElapsedMs(uint32_t prev_tick_ms)
{
    return (uint32_t) (g_r_sys_svc.tick_ms - prev_tick_ms);
}

/*******************************************************************************************************************//**
 * @brief Returns accumulated system uptime in milliseconds (0 when closed).
 * @req RSYS-CR-011
 **********************************************************************************************************************/
uint64_t R_SYS_SVC_GetUptimeMs(void)
{
    return g_r_sys_svc.opened ? g_r_sys_svc.uptime_ms : 0ULL;
}

/*******************************************************************************************************************//**
 * @brief Returns accumulated system uptime in whole seconds (0 when closed).
 * @req RSYS-CR-011
 **********************************************************************************************************************/
uint32_t R_SYS_SVC_GetUptimeSec(void)
{
    return g_r_sys_svc.opened ? g_r_sys_svc.uptime_sec : 0U;
}

/*******************************************************************************************************************//**
 * @brief Refreshes the hardware Watchdog Timer (or performs guarded no-op when WDT is disabled).
 * @req RSYS-CR-007, RSYS-CR-012
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_WdtRefresh(void)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    /* [RSYS-CR-012] Guard against excessively rapid refresh calls inside WDT window. */
    if ((0U != R_SYS_SVC_WDT_MIN_REFRESH_MS) && (g_r_sys_svc.wdt_dwell_ms < R_SYS_SVC_WDT_MIN_REFRESH_MS))
    {
        return FSP_ERR_IN_USE;
    }

    return r_sys_svc_wdt_refresh_hw();
}

/*******************************************************************************************************************//**
 * @brief Services the hardware WDT immediately from a blocking wait context (e.g. UART/file operation).
 *
 * @details Bypasses the cooperative dwell guard because R_SYS_SVC_Process() cannot advance while the main loop is
 * blocked. Callers are responsible for rate-limiting the call; it is intended for tight polling loops that already
 * have a time base (e.g. the HuskyLens RX/TX wait hook, flash erase/write chunks).
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_WdtRefreshForce(void)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return r_sys_svc_wdt_refresh_hw();
}

static fsp_err_t r_sys_svc_wdt_refresh_hw(void)
{
    fsp_err_t err = FSP_SUCCESS;

#if (1U == R_SYS_SVC_ENABLE_WDT)
    err = R_WDT_Refresh(&g_wdt0_ctrl);
#endif

    if (FSP_SUCCESS == err)
    {
        g_r_sys_svc.wdt_dwell_ms      = 0U;
        g_r_sys_svc.wdt_refresh_count = r_sys_svc_sat_add_u32(g_r_sys_svc.wdt_refresh_count, 1U);
    }
    else
    {
        g_r_sys_svc.wdt_err_count = r_sys_svc_sat_add_u32(g_r_sys_svc.wdt_err_count, 1U);
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns the cached MCU reset reason captured during R_SYS_SVC_Init().
 * @req RSYS-CR-014
 **********************************************************************************************************************/
r_sys_svc_reset_reason_t R_SYS_SVC_GetResetReason(void)
{
    return g_r_sys_svc.opened ? g_r_sys_svc.reset_reason : R_SYS_SVC_RESET_UNKNOWN;
}

/*******************************************************************************************************************//**
 * @brief Converts an r_sys_svc_reset_reason_t value to a non-NULL human-readable label.
 * @req RSYS-CR-014
 **********************************************************************************************************************/
char const * R_SYS_SVC_ResetReasonToString(r_sys_svc_reset_reason_t reason)
{
    switch (reason)
    {
        case R_SYS_SVC_RESET_POR:          return "POR";
        case R_SYS_SVC_RESET_PIN:          return "PIN";
        case R_SYS_SVC_RESET_WDT:          return "WDT";
        case R_SYS_SVC_RESET_IWDT:         return "IWDT";
        case R_SYS_SVC_RESET_SOFTWARE:     return "SOFTWARE";
        case R_SYS_SVC_RESET_LVD:          return "LVD";
        case R_SYS_SVC_RESET_DEEP_STANDBY: return "DEEP_STANDBY";
        case R_SYS_SVC_RESET_UNKNOWN:
        default:                           return "UNKNOWN";
    }
}

/*******************************************************************************************************************//**
 * @brief Registers or clears (NULL) an optional application pre-reset safety callback.
 * @req RSYS-CR-007, RSYS-CR-016
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_RegisterPreResetCallback(r_sys_svc_pre_reset_cb_t p_cb)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    g_r_sys_svc.p_pre_reset_cb = p_cb;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Invokes optional pre-reset safety callback and executes a controlled MCU software reset.
 * @req RSYS-CR-007, RSYS-CR-015
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_SoftReset(void)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL != g_r_sys_svc.p_pre_reset_cb)
    {
        g_r_sys_svc.p_pre_reset_cb();
    }

    r_sys_svc_hw_soft_reset();

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Populates static firmware version, WDT flag, reset reason, and 128-bit MCU Unique ID.
 * @req RSYS-CR-007, RSYS-CR-018, RSYS-CR-022
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_GetInfo(r_sys_svc_info_t * const p_info)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_info)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    p_info->fw_major     = R_SYS_SVC_FW_VERSION_MAJOR;
    p_info->fw_minor     = R_SYS_SVC_FW_VERSION_MINOR;
    p_info->fw_patch     = R_SYS_SVC_FW_VERSION_PATCH;
    p_info->wdt_enabled  = (1U == R_SYS_SVC_ENABLE_WDT);
    p_info->reset_reason = g_r_sys_svc.reset_reason;
    p_info->uid          = g_r_sys_svc.uid;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Captures a non-destructive runtime telemetry snapshot.
 * @req RSYS-CR-007, RSYS-CR-019, RSYS-CR-022
 **********************************************************************************************************************/
fsp_err_t R_SYS_SVC_GetStatus(r_sys_svc_status_t * const p_status)
{
    if (!g_r_sys_svc.opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_status)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    r_sys_svc_fill_status(p_status);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Enters an interrupt-masked critical section and returns the prior PRIMASK state.
 * @req RSYS-CR-020
 **********************************************************************************************************************/
uint32_t R_SYS_SVC_CriticalEnter(void)
{
#if defined(__ARM_ARCH)
    uint32_t const primask = __get_PRIMASK();
    __disable_irq();
    return primask;
#else
    return 0U;
#endif
}

/*******************************************************************************************************************//**
 * @brief Restores the prior PRIMASK interrupt state saved by R_SYS_SVC_CriticalEnter().
 * @req RSYS-CR-020
 **********************************************************************************************************************/
void R_SYS_SVC_CriticalExit(uint32_t primask)
{
#if defined(__ARM_ARCH)
    __set_PRIMASK(primask);
#else
    (void) primask;
#endif
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_sys_svc_sat_add_u32(uint32_t value, uint32_t increment)
{
    return (increment > (UINT32_MAX - value)) ? UINT32_MAX : (value + increment);
}

static uint64_t r_sys_svc_sat_add_u64(uint64_t value, uint64_t increment)
{
    return (increment > (UINT64_MAX - value)) ? UINT64_MAX : (value + increment);
}

static r_sys_svc_reset_reason_t r_sys_svc_read_reset_reason(void)
{
#if defined(R_SYSTEM)
    uint8_t const  rstsr0 = R_SYSTEM->RSTSR0;
    uint16_t const rstsr1 = R_SYSTEM->RSTSR1;

    /* Check the specific watchdog/software reset flags before PORF/LVDxRF: RSTSR0 flags are sticky after
     * power-up, so testing PORF first would mask every later WDT/software reset cause. */
    if (0U != (rstsr1 & 0x0002U))      /* WDTRF */
    {
        return R_SYS_SVC_RESET_WDT;
    }
    if (0U != (rstsr1 & 0x0001U))      /* IWDTRF */
    {
        return R_SYS_SVC_RESET_IWDT;
    }
    if (0U != (rstsr1 & 0x0004U))      /* SWRF */
    {
        return R_SYS_SVC_RESET_SOFTWARE;
    }
    if (0U != (rstsr0 & 0x0EU))        /* LVD0RF / LVD1RF / LVD2RF */
    {
        return R_SYS_SVC_RESET_LVD;
    }
    if (0U != (rstsr0 & 0x01U))        /* PORF */
    {
        return R_SYS_SVC_RESET_POR;
    }
    if (0U != (rstsr0 & 0x80U))        /* DPSRSTF */
    {
        return R_SYS_SVC_RESET_DEEP_STANDBY;
    }

    return R_SYS_SVC_RESET_PIN;
#else
    return R_SYS_SVC_RESET_POR;
#endif
}

static void r_sys_svc_read_unique_id(r_sys_svc_uid_t * const p_uid)
{
    if (NULL == p_uid)
    {
        return;
    }

    memset(p_uid, 0, sizeof(*p_uid));

#if defined(BSP_FEATURE_BSP_UNIQUE_ID_SUPPORTED) || defined(R_SYS_SVC_HAS_BSP_UID)
    {
        bsp_unique_id_t const * const p_bsp_uid = R_BSP_UniqueIdGet();
        if (NULL != p_bsp_uid)
        {
            memcpy(p_uid->bytes, p_bsp_uid->unique_id_bytes, sizeof(p_uid->bytes));
        }
    }
#endif
}

static void r_sys_svc_fill_status(r_sys_svc_status_t * const p_status)
{
    if (NULL == p_status)
    {
        return;
    }

    p_status->initialized       = g_r_sys_svc.opened;
    p_status->tick_ms           = g_r_sys_svc.tick_ms;
    p_status->uptime_ms         = g_r_sys_svc.uptime_ms;
    p_status->uptime_sec        = g_r_sys_svc.uptime_sec;
    p_status->heartbeat_count   = g_r_sys_svc.heartbeat_count;
    p_status->wdt_refresh_count = g_r_sys_svc.wdt_refresh_count;
    p_status->wdt_err_count     = g_r_sys_svc.wdt_err_count;
}

static void r_sys_svc_hw_soft_reset(void)
{
#if defined(__ARM_ARCH)
    NVIC_SystemReset();
#endif
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_SYSTEM_SVC)
 **********************************************************************************************************************/
