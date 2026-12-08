/*******************************************************************************************************************//**
 * @file r_usb_desc.h
 * @brief Declares USB 2.0 CDC-ACM (PCDC) descriptor tables for RA6M5 USBFS (Port 0) and USBHS (Port 1).
 *
 * @details
 * Usage in Renesas FSP Configurator (e2 studio):
 * - Stack g_basic0 (USB_IP0 / Full-Speed): set "USB Descriptor" = g_usb_fs_descriptor
 * - Stack g_basic1 (USB_IP1 / High-Speed): set "USB Descriptor" = g_usb_hs_descriptor
 *
 * @req RUSB-CR-001
 **********************************************************************************************************************/

#ifndef R_USB_DESC_H_
#define R_USB_DESC_H_

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include "r_usb_basic.h"

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************************************************//**
 * @addtogroup R_USB_CDC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/** [RUSB-CR-001] USB Device VID, Dual-Port PIDs, and BCD device release version. */
#define R_USB_DESC_VENDOR_ID        (0x045BU) /**< Renesas evaluation VID (replace for production). */
#define R_USB_DESC_PID_FS           (0x5310U) /**< Port 0: USBFS Virtual COM Port (COM0). */
#define R_USB_DESC_PID_HS           (0x5311U) /**< Port 1: USBHS Virtual COM Port (COM1). */
#define R_USB_DESC_BCD_DEVICE       (0x0100U) /**< Firmware device release 1.00. */

/***********************************************************************************************************************
 * Public descriptor instances (non-const to match FSP-generated hal_data.c extern declarations)
 **********************************************************************************************************************/

extern usb_descriptor_t g_usb_fs_descriptor;
extern usb_descriptor_t g_usb_hs_descriptor;

/*******************************************************************************************************************//**
 * @} (end addtogroup R_USB_CDC)
 **********************************************************************************************************************/

#ifdef __cplusplus
}
#endif

#endif /* R_USB_DESC_H_ */
