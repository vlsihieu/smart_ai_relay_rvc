/*******************************************************************************************************************//**
 * @file common_utils.h
 * @brief Common Renesas FSP debug/RTT utility macros for Smart Relay v2 (RA6M5).
 *
 * @details
 * Wraps SEGGER RTT (SEGGER_RTT_printf / SEGGER_RTT_Read) into standard APP_PRINT, APP_ERR_PRINT,
 * and APP_ERR_TRAP macros. Set APP_USE_SEGGER_RTT=0 via compiler -D flag for host unit tests or
 * release builds without RTT.
 **********************************************************************************************************************/

#ifndef COMMON_UTILS_H_
#define COMMON_UTILS_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "hal_data.h"

#ifndef APP_USE_SEGGER_RTT
#define APP_USE_SEGGER_RTT          (1U)
#endif

#if (1U == APP_USE_SEGGER_RTT)
#include "SEGGER_RTT/SEGGER_RTT.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @defgroup PLATFORM_COMMON_UTILS Platform Common Utilities (RTT / FSP)
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define BIT_SHIFT_8                 (8U)
#define SIZE_64                     (64U)
#define RESET_VALUE                 (0x00U)

#define LVL_ERR                     (1U)
#define SEGGER_INDEX                (0U)

#define KIT_NAME                    "Smart Relay v2 (RA6M5)"
#define APP_BANNER_INFO             "\r\n==================================================\r\n" \
                                    "  " KIT_NAME " Firmware\r\n" \
                                    "==================================================\r\n"

#if (1U == APP_USE_SEGGER_RTT)

#define APP_PRINT(...)              SEGGER_RTT_printf(SEGGER_INDEX, __VA_ARGS__)

#define APP_ERR_PRINT(...)          do { \
                                        if (LVL_ERR) \
                                        { \
                                            SEGGER_RTT_printf(SEGGER_INDEX, "[ERR] In Function: %s(), ", __func__); \
                                            SEGGER_RTT_printf(SEGGER_INDEX, __VA_ARGS__); \
                                        } \
                                    } while (0)

#define APP_READ(read_data)         SEGGER_RTT_Read(SEGGER_INDEX, (read_data), sizeof(read_data))
#define APP_CHECK_DATA              SEGGER_RTT_HasKey()

#else

#define APP_PRINT(...)              printf(__VA_ARGS__)
#define APP_ERR_PRINT(...)          do { \
                                        printf("[ERR] In Function: %s(), ", __func__); \
                                        printf(__VA_ARGS__); \
                                    } while (0)
#define APP_READ(read_data)         ((void) (read_data), 0U)
#define APP_CHECK_DATA              (0U)

#endif /* APP_USE_SEGGER_RTT */

/**
 * @brief Traps execution on unrecoverable error (halts in debugger if attached).
 */
#ifndef APP_ERR_TRAP
#if defined(__ARM_ARCH)
#define APP_ERR_TRAP(err)           do { \
                                        if (0 != (err)) \
                                        { \
                                            __asm("BKPT #0\n"); \
                                        } \
                                    } while (0)
#else
#define APP_ERR_TRAP(err)           do { \
                                        if (0 != (err)) \
                                        { \
                                            for (;;) { } \
                                        } \
                                    } while (0)
#endif
#endif

/*******************************************************************************************************************//**
 * @} (end defgroup PLATFORM_COMMON_UTILS)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* COMMON_UTILS_H_ */
