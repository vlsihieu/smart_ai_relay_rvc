/*******************************************************************************************************************//**
 * @file r_usb_desc.c
 * @brief Implements USB 2.0 CDC-ACM (PCDC) descriptors for RA6M5 USBFS (Port 0) and USBHS (Port 1).
 *
 * @details
 * Endpoint layout aligned with Renesas FSP r_usb_pcdc default pipe mapping:
 * - Interface 0 (CDC Control): EP3 IN  (0x83), Interrupt, 16 bytes (Pipe 6)
 * - Interface 1 (CDC Data)   : EP1 IN  (0x81), Bulk, 64 B (FS) / 512 B (HS) (Pipe 1)
 *                              EP2 OUT (0x02), Bulk, 64 B (FS) / 512 B (HS) (Pipe 2)
 *
 * @req RUSB-CR-001
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include "r_usb_desc.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_USB_DESC_LO(x)               ((uint8_t) ((x) & 0xFFU))
#define R_USB_DESC_HI(x)               ((uint8_t) (((x) >> 8U) & 0xFFU))

#define R_USB_DEV_DESC_LEN             (18U)
#define R_USB_QUALIFIER_DESC_LEN       (10U)
#define R_USB_CDC_CFG_TOTAL_LEN        (67U)
#define R_USB_STRING_TABLE_COUNT       (7U)

#define R_USB_DESC_TYPE_DEVICE         (0x01U)
#define R_USB_DESC_TYPE_CONFIGURATION  (0x02U)
#define R_USB_DESC_TYPE_STRING         (0x03U)
#define R_USB_DESC_TYPE_INTERFACE      (0x04U)
#define R_USB_DESC_TYPE_ENDPOINT       (0x05U)
#define R_USB_DESC_TYPE_QUALIFIER      (0x06U)
#define R_USB_DESC_TYPE_CS_INTERFACE   (0x24U)

#define R_USB_CDC_EP_INT_IN            (0x83U)
#define R_USB_CDC_EP_BULK_IN           (0x81U)
#define R_USB_CDC_EP_BULK_OUT          (0x02U)

/* Self-powered (0xC0), MaxPower = 100 mA (0x32 * 2 mA). */
#define R_USB_CFG_BM_ATTRIBUTES        (0xC0U)
#define R_USB_CFG_MAX_POWER            (0x32U)

/***********************************************************************************************************************
 * Shared String Descriptors (UTF-16LE)
 **********************************************************************************************************************/

/* String 0: Language ID (English US = 0x0409). */
static uint8_t g_r_usb_str_lang_id[] =
{
    4U, R_USB_DESC_TYPE_STRING,
    0x09U, 0x04U
};

/* String 1: Manufacturer ("SmartRelay"). */
static uint8_t g_r_usb_str_manufacturer[] =
{
    22U, R_USB_DESC_TYPE_STRING,
    'S', 0U, 'm', 0U, 'a', 0U, 'r', 0U, 't', 0U,
    'R', 0U, 'e', 0U, 'l', 0U, 'a', 0U, 'y', 0U
};

/* String 4: Configuration ("CDC-ACM Config"). */
static uint8_t g_r_usb_str_config[] =
{
    30U, R_USB_DESC_TYPE_STRING,
    'C', 0U, 'D', 0U, 'C', 0U, '-', 0U, 'A', 0U, 'C', 0U, 'M', 0U,
    ' ', 0U, 'C', 0U, 'o', 0U, 'n', 0U, 'f', 0U, 'i', 0U, 'g', 0U
};

/* String 5: Interface 0 ("CDC Control"). */
static uint8_t g_r_usb_str_if0[] =
{
    24U, R_USB_DESC_TYPE_STRING,
    'C', 0U, 'D', 0U, 'C', 0U, ' ', 0U,
    'C', 0U, 'o', 0U, 'n', 0U, 't', 0U, 'r', 0U, 'o', 0U, 'l', 0U
};

/* String 6: Interface 1 ("CDC Data"). */
static uint8_t g_r_usb_str_if1[] =
{
    18U, R_USB_DESC_TYPE_STRING,
    'C', 0U, 'D', 0U, 'C', 0U, ' ', 0U,
    'D', 0U, 'a', 0U, 't', 0U, 'a', 0U
};

/***********************************************************************************************************************
 * Port 0 (USBFS - USB_IP0) Descriptor Set
 **********************************************************************************************************************/

static uint8_t g_r_usb_fs_device_desc[R_USB_DEV_DESC_LEN] =
{
    R_USB_DEV_DESC_LEN,
    R_USB_DESC_TYPE_DEVICE,
    0x00U, 0x02U,                               /* bcdUSB 2.00 */
    0x02U, 0x00U, 0x00U,                        /* Class=CDC, SubClass=0, Protocol=0 */
    64U,                                        /* bMaxPacketSize0 */
    R_USB_DESC_LO(R_USB_DESC_VENDOR_ID),
    R_USB_DESC_HI(R_USB_DESC_VENDOR_ID),
    R_USB_DESC_LO(R_USB_DESC_PID_FS),
    R_USB_DESC_HI(R_USB_DESC_PID_FS),
    R_USB_DESC_LO(R_USB_DESC_BCD_DEVICE),
    R_USB_DESC_HI(R_USB_DESC_BCD_DEVICE),
    1U, 2U, 3U,                                 /* iManufacturer, iProduct, iSerialNumber */
    1U                                          /* bNumConfigurations */
};

static uint8_t g_r_usb_fs_config_desc[R_USB_CDC_CFG_TOTAL_LEN] =
{
    /* Configuration Descriptor (9 B). */
    9U, R_USB_DESC_TYPE_CONFIGURATION,
    R_USB_DESC_LO(R_USB_CDC_CFG_TOTAL_LEN), R_USB_DESC_HI(R_USB_CDC_CFG_TOTAL_LEN),
    2U, 1U, 4U, R_USB_CFG_BM_ATTRIBUTES, R_USB_CFG_MAX_POWER,

    /* Interface 0: CDC Communication Class (9 B). */
    9U, R_USB_DESC_TYPE_INTERFACE, 0U, 0U, 1U, 0x02U, 0x02U, 0x01U, 5U,

    /* CDC Functional Descriptors (5 + 4 + 5 + 5 = 19 B), in FSP template order:
     * Header -> ACM -> Union -> Call Management (bmCapabilities 0x03 = handles its own call management). */
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x00U, 0x10U, 0x01U, /* Header (CDC 1.10) */
    4U, R_USB_DESC_TYPE_CS_INTERFACE, 0x02U, 0x02U,        /* ACM: Line Coding + Control Line State */
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x06U, 0U, 1U,       /* Union: Ctrl=0, Data=1 */
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x01U, 0x03U, 1U,    /* Call Management */

    /* Endpoint 3 IN: Interrupt 16 B, 16 ms (7 B). */
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_INT_IN, 0x03U, 16U, 0U, 16U,

    /* Interface 1: CDC Data Class (9 B). */
    9U, R_USB_DESC_TYPE_INTERFACE, 1U, 0U, 2U, 0x0AU, 0x00U, 0x00U, 6U,

    /* Endpoint 1 IN & Endpoint 2 OUT: Bulk 64 B (7 + 7 = 14 B). */
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_IN,  0x02U, 64U, 0U, 0U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_OUT, 0x02U, 64U, 0U, 0U
};

/* String 2 (FS): Product ("RA6M5 USB-FS COM0"). */
static uint8_t g_r_usb_fs_str_product[] =
{
    36U, R_USB_DESC_TYPE_STRING,
    'R', 0U, 'A', 0U, '6', 0U, 'M', 0U, '5', 0U, ' ', 0U,
    'U', 0U, 'S', 0U, 'B', 0U, '-', 0U, 'F', 0U, 'S', 0U, ' ', 0U,
    'C', 0U, 'O', 0U, 'M', 0U, '0', 0U
};

/* String 3 (FS): Serial ("SR-RA6M5-FS01"). */
static uint8_t g_r_usb_fs_str_serial[] =
{
    28U, R_USB_DESC_TYPE_STRING,
    'S', 0U, 'R', 0U, '-', 0U, 'R', 0U, 'A', 0U, '6', 0U, 'M', 0U, '5', 0U,
    '-', 0U, 'F', 0U, 'S', 0U, '0', 0U, '1', 0U
};

static uint8_t * g_r_usb_fs_string_table[R_USB_STRING_TABLE_COUNT] =
{
    g_r_usb_str_lang_id,
    g_r_usb_str_manufacturer,
    g_r_usb_fs_str_product,
    g_r_usb_fs_str_serial,
    g_r_usb_str_config,
    g_r_usb_str_if0,
    g_r_usb_str_if1
};

/** [RUSB-CR-001] Public FSP USBFS descriptor table. */
usb_descriptor_t g_usb_fs_descriptor =
{
    .p_device    = g_r_usb_fs_device_desc,
    .p_config_f  = g_r_usb_fs_config_desc,
    .p_config_h  = NULL,
    .p_qualifier = NULL,
    .p_string    = g_r_usb_fs_string_table,
    .num_string  = R_USB_STRING_TABLE_COUNT
};

/***********************************************************************************************************************
 * Port 1 (USBHS - USB_IP1) Descriptor Set (Dual-Speed: Full-Speed + High-Speed + Device Qualifier)
 **********************************************************************************************************************/

static uint8_t g_r_usb_hs_device_desc[R_USB_DEV_DESC_LEN] =
{
    R_USB_DEV_DESC_LEN,
    R_USB_DESC_TYPE_DEVICE,
    0x00U, 0x02U,                               /* bcdUSB 2.00 */
    0x02U, 0x00U, 0x00U,                        /* Class=CDC */
    64U,                                        /* bMaxPacketSize0 */
    R_USB_DESC_LO(R_USB_DESC_VENDOR_ID),
    R_USB_DESC_HI(R_USB_DESC_VENDOR_ID),
    R_USB_DESC_LO(R_USB_DESC_PID_HS),
    R_USB_DESC_HI(R_USB_DESC_PID_HS),
    R_USB_DESC_LO(R_USB_DESC_BCD_DEVICE),
    R_USB_DESC_HI(R_USB_DESC_BCD_DEVICE),
    1U, 2U, 3U,
    1U
};

static uint8_t g_r_usb_hs_qualifier_desc[R_USB_QUALIFIER_DESC_LEN] =
{
    R_USB_QUALIFIER_DESC_LEN,
    R_USB_DESC_TYPE_QUALIFIER,
    0x00U, 0x02U,
    0x02U, 0x00U, 0x00U,
    64U,
    1U,
    0U
};

/* Full-Speed fallback configuration for USBHS port (Bulk MPS = 64 B). */
static uint8_t g_r_usb_hs_config_fs_desc[R_USB_CDC_CFG_TOTAL_LEN] =
{
    9U, R_USB_DESC_TYPE_CONFIGURATION,
    R_USB_DESC_LO(R_USB_CDC_CFG_TOTAL_LEN), R_USB_DESC_HI(R_USB_CDC_CFG_TOTAL_LEN),
    2U, 1U, 4U, R_USB_CFG_BM_ATTRIBUTES, R_USB_CFG_MAX_POWER,

    9U, R_USB_DESC_TYPE_INTERFACE, 0U, 0U, 1U, 0x02U, 0x02U, 0x01U, 5U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x00U, 0x10U, 0x01U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x01U, 0x00U, 1U,
    4U, R_USB_DESC_TYPE_CS_INTERFACE, 0x02U, 0x02U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x06U, 0U, 1U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_INT_IN, 0x03U, 16U, 0U, 16U,

    9U, R_USB_DESC_TYPE_INTERFACE, 1U, 0U, 2U, 0x0AU, 0x00U, 0x00U, 6U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_IN,  0x02U, 64U, 0U, 0U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_OUT, 0x02U, 64U, 0U, 0U
};

/* High-Speed configuration for USBHS port (Bulk MPS = 512 B). */
static uint8_t g_r_usb_hs_config_hs_desc[R_USB_CDC_CFG_TOTAL_LEN] =
{
    9U, R_USB_DESC_TYPE_CONFIGURATION,
    R_USB_DESC_LO(R_USB_CDC_CFG_TOTAL_LEN), R_USB_DESC_HI(R_USB_CDC_CFG_TOTAL_LEN),
    2U, 1U, 4U, R_USB_CFG_BM_ATTRIBUTES, R_USB_CFG_MAX_POWER,

    9U, R_USB_DESC_TYPE_INTERFACE, 0U, 0U, 1U, 0x02U, 0x02U, 0x01U, 5U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x00U, 0x10U, 0x01U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x01U, 0x00U, 1U,
    4U, R_USB_DESC_TYPE_CS_INTERFACE, 0x02U, 0x02U,
    5U, R_USB_DESC_TYPE_CS_INTERFACE, 0x06U, 0U, 1U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_INT_IN, 0x03U, 16U, 0U, 8U, /* 2^(8-1)*125us = 16 ms */

    9U, R_USB_DESC_TYPE_INTERFACE, 1U, 0U, 2U, 0x0AU, 0x00U, 0x00U, 6U,
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_IN,  0x02U, 0x00U, 0x02U, 0U, /* 512 B */
    7U, R_USB_DESC_TYPE_ENDPOINT, R_USB_CDC_EP_BULK_OUT, 0x02U, 0x00U, 0x02U, 0U  /* 512 B */
};

/* String 2 (HS): Product ("RA6M5 USB-HS COM1"). */
static uint8_t g_r_usb_hs_str_product[] =
{
    36U, R_USB_DESC_TYPE_STRING,
    'R', 0U, 'A', 0U, '6', 0U, 'M', 0U, '5', 0U, ' ', 0U,
    'U', 0U, 'S', 0U, 'B', 0U, '-', 0U, 'H', 0U, 'S', 0U, ' ', 0U,
    'C', 0U, 'O', 0U, 'M', 0U, '1', 0U
};

/* String 3 (HS): Serial ("SR-RA6M5-HS02"). */
static uint8_t g_r_usb_hs_str_serial[] =
{
    28U, R_USB_DESC_TYPE_STRING,
    'S', 0U, 'R', 0U, '-', 0U, 'R', 0U, 'A', 0U, '6', 0U, 'M', 0U, '5', 0U,
    '-', 0U, 'H', 0U, 'S', 0U, '0', 0U, '2', 0U
};

static uint8_t * g_r_usb_hs_string_table[R_USB_STRING_TABLE_COUNT] =
{
    g_r_usb_str_lang_id,
    g_r_usb_str_manufacturer,
    g_r_usb_hs_str_product,
    g_r_usb_hs_str_serial,
    g_r_usb_str_config,
    g_r_usb_str_if0,
    g_r_usb_str_if1
};

/** [RUSB-CR-001] Public FSP USBHS dual-speed descriptor table. */
usb_descriptor_t g_usb_hs_descriptor =
{
    .p_device    = g_r_usb_hs_device_desc,
    .p_config_f  = g_r_usb_hs_config_fs_desc,
    .p_config_h  = g_r_usb_hs_config_hs_desc,
    .p_qualifier = g_r_usb_hs_qualifier_desc,
    .p_string    = g_r_usb_hs_string_table,
    .num_string  = R_USB_STRING_TABLE_COUNT
};
