/*******************************************************************************************************************//**
 * @file r_app_config.h
 * @brief Build-time selection of the standalone driver demo (one driver per build).
 *
 * @details
 * Change APP_DEMO_SELECT to one of the APP_DEMO_* values below, then rebuild and flash.
 * Only the selected R_DEMO_*_Run() function is called from R_APP_Main(); the other demos are not run.
 * The helper script scripts/demo.ps1 updates this line and runs make (and optionally J-Link flash).
 **********************************************************************************************************************/

#ifndef R_APP_CONFIG_H_
#define R_APP_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

/* ===================================================================================================================
 * Demo selection (define exactly one value on APP_DEMO_SELECT)
 * =================================================================================================================== */
#define APP_DEMO_BUTTON      1   /**< 7 push buttons (R_BTN / R_BTN_SVC)            */
#define APP_DEMO_RELAY       2   /**< 8 relay outputs (R_RELAY / R_RELAY_SVC)       */
#define APP_DEMO_IOPIN       3   /**< 12 opto inputs (R_IOPIN / R_IOPIN_SVC)        */
#define APP_DEMO_DISPLAY     4   /**< ILI9341 LCD + GFX + XPT2046 touch             */
#define APP_DEMO_RTC         5   /**< DS1307 RTC over IIC0 (P400/P401) (R_RTC / R_RTC_SVC)      */
#define APP_DEMO_RS485       6   /**< RS485 half-duplex (R_RS485 / R_RS485_SVC)    */
#define APP_DEMO_CAMERA      7   /**< HuskyLens AI camera (R_HUSKY / R_HUSKY_SVC)  */
#define APP_DEMO_WIFI        8   /**< CJM410 WiFi AT engine (R_CJM410 / service)    */
#define APP_DEMO_USB         9   /**< USB CDC-ACM driver (R_USB_CDC_*)              */
#define APP_DEMO_UI          10  /**< LVGL 8.3 + EEZ Studio UI (uses display)       */
#define APP_DEMO_LCDTEST     11  /**< Bit-bang ILI9341 pin-mapping test             */
#define APP_DEMO_APP         12  /**< Smart AI Relay app: LVGL UI + runtime + services */

/* >>> EDIT THIS ONE LINE TO PICK THE DRIVER DEMO <<< */
#ifndef APP_DEMO_SELECT
#define APP_DEMO_SELECT      APP_DEMO_APP
#endif

/* ===================================================================================================================
 * Input mode: how the operator drives the Smart AI Relay UI (product APP_DEMO_APP; also gates the LVGL port).
 *   APP_INPUT_MODE_BOTH     - 7 hardware keys + touch screen (default, both paths fully active)
 *   APP_INPUT_MODE_BUTTONS  - hardware keys only: touch panel is never polled, calibration start is refused
 *   APP_INPUT_MODE_TOUCH    - touch screen only: button service is never opened polled, key cursor stays hidden
 * Both paths are complete implementations; this macro only selects which one(s) are live in the build.
 * =================================================================================================================== */
#define APP_INPUT_MODE_BOTH        (0)
#define APP_INPUT_MODE_BUTTONS     (1)
#define APP_INPUT_MODE_TOUCH       (2)

/* >>> EDIT THIS ONE LINE TO PICK THE INPUT MODE <<< */
#define APP_INPUT_MODE_SELECT      APP_INPUT_MODE_BOTH

/** Derived enables (1 = path live). Consumed by r_app_runtime.c, r_ui_adapter.c and lvgl_port.c. */
#define APP_INPUT_BTN_ENABLED      (APP_INPUT_MODE_SELECT != APP_INPUT_MODE_TOUCH)
#define APP_INPUT_TOUCH_ENABLED    (APP_INPUT_MODE_SELECT != APP_INPUT_MODE_BUTTONS)

/* ===================================================================================================================
 * TFT panel selection (driver: src/drivers/ili9341/r_ili9341.h, consumed via R_LCD_CONTROLLER).
 * Pick the preset matching YOUR module; the driver auto-detect (R_LCD_AUTO_DETECT=1) can still refine
 * ILI9341/ILI9488/ST7796 from the ID registers, ST7789/ILI9486/HX8357D are selected by this macro only.
 * Unknown 3.2" module? Flash APP_DEMO_LCDTEST first: its probe cycles all 6 controllers (solid color =
 * match: RED ILI9341, GREEN ST7789, BLUE ST7796, YELLOW ILI9488, MAGENTA ILI9486, CYAN HX8357), then set
 * the matching preset here. Values map 1:1 to R_LCD_CTRL_* in the driver.
 * =================================================================================================================== */
#define R_LCD_PANEL_ILI9341_28     (0U)  /**< 2.8" 320x240 RGB565 (default Smart Relay board) */
#define R_LCD_PANEL_ST7789_24      (1U)  /**< 2.4"/2.0" 240x320 RGB565 (ST7789) */
#define R_LCD_PANEL_ILI9488_35     (2U)  /**< 3.5" 480x320 RGB666 (ILI9488) */
#define R_LCD_PANEL_ST7796_35      (3U)  /**< 3.5" 480x320 RGB565 (ST7796S) */
#define R_LCD_PANEL_ILI9486_35     (4U)  /**< 3.5" 480x320 RGB565 (ILI9486) */
#define R_LCD_PANEL_HX8357D_35     (5U)  /**< 3.5" 480x320 RGB565 (HX8357D) */

/* >>> EDIT THIS ONE LINE TO PICK YOUR TFT PANEL <<< */
#define R_LCD_PANEL_SELECT         R_LCD_PANEL_ILI9341_28

/* ===================================================================================================================
 * AI camera defaults (HuskyLens). Default algorithm applied at boot/connect; the UI can switch it at runtime
 * (AI Detail, session only). Values match r_husky_algorithm_t: 0 face recognition, 1 object tracking,
 * 2 object recognition, 3 line tracking, 4 color recognition, 5 tag recognition, 6 object classification.
 * For product counting on a conveyor, set 2 (object recognition) or 1 (object tracking) here and learn the
 * products as IDs; cumulative count then feeds AI rules with the AI_COUNT target.
 * =================================================================================================================== */
#define R_APP_AI_DEFAULT_ALGORITHM (2U)  /* Object Recognition: learn the medicine bottle as ID 1 */

/* ===================================================================================================================
 * RTOS selection
 *  0 = bare-metal cooperative 5 ms loop (default, current behavior)
 *  1 = FreeRTOS tasks (requires FreeRTOS kernel + RA6M5 port to be present/enabled in the project)
 * =================================================================================================================== */
#ifndef R_APP_USE_FREERTOS
#define R_APP_USE_FREERTOS         (1)
#endif

/* ===================================================================================================================
 * Per-demo options
 * =================================================================================================================== */

/* IOPIN demo: 0 = stop with an OPEN-001 warning when X1_Pin..X12_Pin are absent from the FSP pin config;
 *             1 = run anyway using the driver's fallback pins (they collide with IIC1/OSPI0/LED1 - bench only). */
#define R_DEMO_IOPIN_FORCE_FALLBACK     (0)

/* RTC demo: date/time written to the DS1307 when the chip reports halted/power-lost.
 * day_of_week follows the DS1307 convention: 1 = Sunday .. 7 = Saturday. */
#define R_DEMO_RTC_DEFAULT_YEAR         (2026U)
#define R_DEMO_RTC_DEFAULT_MONTH        (1U)
#define R_DEMO_RTC_DEFAULT_DAY          (1U)
#define R_DEMO_RTC_DEFAULT_DOW          (5U)   /* 2026-01-01 = Thursday */
#define R_DEMO_RTC_DEFAULT_HOUR         (0U)
#define R_DEMO_RTC_DEFAULT_MINUTE       (0U)
#define R_DEMO_RTC_DEFAULT_SECOND       (0U)

/* WiFi CJM410 demo: SoftAP + TCP server provisioning. Password must be at least 8 characters for WPA2. */
#define R_DEMO_WIFI_AP_SSID             "RA6M5-DEMO"
#define R_DEMO_WIFI_AP_PASSWORD         "1234567890"
#define R_DEMO_WIFI_TCP_PORT            (5000U)

#ifdef __cplusplus
}
#endif

#endif /* R_APP_CONFIG_H_ */
