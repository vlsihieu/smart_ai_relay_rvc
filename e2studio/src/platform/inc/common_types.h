/*******************************************************************************************************************//**
 * @file common_types.h
 * @brief Shared primitive types, status enums, and defensive utility macros for Smart Relay v2 (RA6M5 FSP).
 *
 * @details
 * Provides cross-cutting platform definitions reusable across drivers/, services/, and app/ layers
 * without introducing upward dependencies.
 **********************************************************************************************************************/

#ifndef COMMON_TYPES_H_
#define COMMON_TYPES_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup PLATFORM_COMMON_TYPES Platform Common Types
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** Firmware semantic version for Smart Relay v2. */
#define FW_VERSION_MAJOR            (2U)
#define FW_VERSION_MINOR            (0U)
#define FW_VERSION_PATCH            (0U)

/** Safe array element count macro. */
#define ARRAY_SIZE(arr)             (sizeof(arr) / sizeof((arr)[0]))

/** Explicitly suppress unused parameter/variable warnings cleanly. */
#define UNUSED_PARAM(x)             ((void) (x))

/** Bitmask helper for unsigned 32-bit flags. */
#define BIT_MASK_U32(bit_pos)       ((uint32_t) 1UL << (uint32_t) (bit_pos))

/** Value clamping helpers. */
#define MIN_VAL(a, b)               (((a) < (b)) ? (a) : (b))
#define MAX_VAL(a, b)               (((a) > (b)) ? (a) : (b))
#define CLAMP_VAL(val, lo, hi)      (((val) < (lo)) ? (lo) : (((val) > (hi)) ? (hi) : (val)))

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/**
 * @brief Standardized 3-state health lifecycle shared across application controllers.
 */
typedef enum e_app_health_state
{
    APP_HEALTH_UNINITIALIZED = 0U, /**< Module not initialized. */
    APP_HEALTH_READY         = 1U, /**< Module operating normally. */
    APP_HEALTH_FAULT         = 2U  /**< Hardware or transport fault detected; recovery required. */
} app_health_state_t;

/**
 * @brief Logical module identifiers for centralized error reporting and logging.
 */
typedef enum e_app_module_id
{
    APP_MOD_PLATFORM = 0U, /**< Platform / system utilities. */
    APP_MOD_RELAY    = 1U, /**< 8-channel relay driver/service/app. */
    APP_MOD_BTN      = 2U, /**< 7-button input driver/service/app. */
    APP_MOD_RS485    = 3U, /**< RS485 half-duplex driver/service. */
    APP_MOD_USB      = 4U, /**< Dual USB PCDC (USBFS/USBHS) driver/service. */
    APP_MOD_BRIDGE   = 5U, /**< USB CDC <-> RS485 bridge service. */
    APP_MOD_DISPLAY  = 6U, /**< ILI9341 LCD & Touch display subsystem. */
    APP_MOD_HUSKY    = 7U, /**< HuskyLens AI camera module. */
    APP_MOD_WIFI     = 8U, /**< CJM410 Wi-Fi module. */
    APP_MOD_RTC      = 9U, /**< External RTC module. */
    APP_MOD_MAX      = 10U /**< Sentinel count of registered module IDs. */
} app_module_id_t;

/**
 * @brief Semantic firmware version descriptor.
 */
typedef struct st_app_version
{
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
} app_version_t;

/*******************************************************************************************************************//**
 * @} (end defgroup PLATFORM_COMMON_TYPES)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* COMMON_TYPES_H_ */
