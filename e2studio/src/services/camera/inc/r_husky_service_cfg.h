/*******************************************************************************************************************//**
 * @file r_husky_service_cfg.h
 * @brief Board-specific UART instance, timeout, and startup configuration for the R_HUSKY_SVC service layer.
 *
 * @details
 * Isolates Renesas RA6M5 board bindings (FSP UART instance, command timeout, default AI algorithm, default frame
 * query mode, and standalone test polling period) from the core R_HUSKY_SVC service implementation.
 *
 * @req RHUSKY-CR-023
 **********************************************************************************************************************/

#ifndef R_HUSKY_SERVICE_CFG_H_
#define R_HUSKY_SERVICE_CFG_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include "hal_data.h"
#include "r_husky.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup R_HUSKY_SVC_CFG R_HUSKY Service Configuration
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RHUSKY-CR-023] Dedicated FSP UART instance symbol from hal_data.h (override via compiler -D if needed). */
#ifndef R_HUSKY_SVC_UART_INSTANCE
#define R_HUSKY_SVC_UART_INSTANCE         (g_uart_husky)
#endif

/** [RHUSKY-CR-023] Blocking UART transaction timeout in milliseconds (0U uses R_HUSKY_DEFAULT_TIMEOUT_MS). */
#define R_HUSKY_SVC_TIMEOUT_MS            (R_HUSKY_DEFAULT_TIMEOUT_MS)

/** [RHUSKY-CR-023] Default AI algorithm selected during R_HUSKY_SVC_Init(). */
#define R_HUSKY_SVC_DEFAULT_ALGORITHM     (R_HUSKY_ALGO_FACE_RECOGNITION)

/** [RHUSKY-CR-023] Default query filter used by standalone diagnostics. */
#define R_HUSKY_SVC_DEFAULT_QUERY_MODE    (R_HUSKY_SVC_QUERY_ALL)

/** [RHUSKY-CR-023] Standalone diagnostic polling interval in milliseconds (used exclusively by test/). */
#define R_HUSKY_SVC_POLL_PERIOD_MS        (100U)

/*******************************************************************************************************************//**
 * @} (end defgroup R_HUSKY_SVC_CFG)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_HUSKY_SERVICE_CFG_H_ */
