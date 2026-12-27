/*******************************************************************************************************************//**
 * @file r_cjm410_service_cfg.h
 * @brief Smart Relay v2 board & FSP UART configuration for the R_CJM410_SVC Wi-Fi service layer.
 *
 * @req RCJM410-CR-017
 **********************************************************************************************************************/

#ifndef R_CJM410_SERVICE_CFG_H_
#define R_CJM410_SERVICE_CFG_H_

#include "hal_data.h"
#include "bsp_pin_cfg.h"
#include "r_cjm410.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * [RCJM410-CR-017] FSP SCI UART control block and config bound to CJM410 HSUART (JP6.4 RXD / JP6.6 TXD).
 *
 * Note: g_uart_cjm410_cfg_extend.flow_control is generated as SCI_UART_FLOW_CONTROL_RTS, but this board
 * routes only RXD/TXD to the module (no RTS/CTS pins), so hardware flow control is not actually active and
 * the module's RTS/CTS modem feature must stay disabled. Bursts larger than RX_RING_SIZE rely on the module
 * pacing its output; keep CJM410 command/response traffic small or increase the ring if frames are dropped.
 */
#ifndef R_CJM410_SVC_UART_CTRL
#define R_CJM410_SVC_UART_CTRL          g_uart_cjm410_ctrl
#endif

#ifndef R_CJM410_SVC_UART_CFG
#define R_CJM410_SVC_UART_CFG           g_uart_cjm410_cfg
#endif

/**
 * [RCJM410-CR-017] Optional CHIP_PWD_L active-low hardware reset GPIO control.
 * Set to 1U and define R_CJM410_SVC_RESET_PIN if CHIP_PWD_L is wired to an RA6M5 IOPORT pin.
 */
#ifndef R_CJM410_SVC_USE_HW_RESET
#define R_CJM410_SVC_USE_HW_RESET       (0U)
#endif

#if (1U == R_CJM410_SVC_USE_HW_RESET)
#ifndef R_CJM410_SVC_RESET_PIN
#define R_CJM410_SVC_RESET_PIN          (WIFI_RESET_Pin)
#endif
#define R_CJM410_SVC_RESET_ASSERT_LVL   (BSP_IO_LEVEL_LOW)
#define R_CJM410_SVC_RESET_RELEASE_LVL  (BSP_IO_LEVEL_HIGH)
#endif

/** [RCJM410-CR-017] Default SoftAP + TCP server provisioning parameters (AN-CJM410_S2WiFi_v1.4). */
#define R_CJM410_SVC_DEFAULT_AP_SSID    "CJN-WiFi"
#define R_CJM410_SVC_DEFAULT_AP_PASS    "1234567890"
#define R_CJM410_SVC_DEFAULT_AP_CHANNEL (6U)
#define R_CJM410_SVC_DEFAULT_AP_MAX_STA (5U)
#define R_CJM410_SVC_DEFAULT_TCP_PORT   (5000U)

/** [RCJM410-CR-017] Interrupt-safe RX ring & transparent CR/LF line buffer capacities (bytes). */
#define R_CJM410_SVC_RX_RING_SIZE       (1024U)
#define R_CJM410_SVC_LINE_BUF_SIZE      (600U)
#define R_CJM410_SVC_TX_TIMEOUT_MS      (250U)
#define R_CJM410_SVC_POLL_PERIOD_MS     (5U)

#ifdef __cplusplus
}
#endif

#endif /* R_CJM410_SERVICE_CFG_H_ */
