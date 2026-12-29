/*******************************************************************************************************************//**
 * @file r_ui_icons.h
 * @brief Pre-rendered RGB565 icon bitmaps (16x16 and 24x24) for the Smart AI Relay TFT UI.
 *
 * @details
 *  - All bitmaps are stored as big-endian RGB565 bytes (panel wire order) to match LV_COLOR_16_SWAP=1.
 *  - Chroma-key pixels use RGB565 0x07E0 (bytes 0x07, 0xE0), i.e. LV_COLOR_CHROMA_KEY under SWAP=1.
 *  - The adapter turns each descriptor into an LV_IMG_CF_TRUE_COLOR_CHROMA_KEYED lv_img and overlays it on
 *    EEZ widgets (replacing placeholder text glyphs) without modifying generated screens.c/screens.h.
 **********************************************************************************************************************/

#ifndef R_UI_ICONS_H_
#define R_UI_ICONS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Pre-rendered icon identifiers. */
typedef enum e_r_ui_icon
{
    R_UI_ICON_HOME_16 = 0,
    R_UI_ICON_WIFI_16,
    R_UI_ICON_AI_16,
    R_UI_ICON_RELAY_16,
    R_UI_ICON_ALERT_16,
    R_UI_ICON_PULSE_16,
    R_UI_ICON_SETTINGS_16,
    R_UI_ICON_CHECK_16,
    R_UI_ICON_HOME_24,
    R_UI_ICON_PROGRAM_24,
    R_UI_ICON_AI_24,
    R_UI_ICON_RELAY_24,
    R_UI_ICON_STATUS_24,
    R_UI_ICON_USER_24,
    R_UI_ICON_COUNT
} r_ui_icon_t;

/** Read-only bitmap descriptor returned by R_UI_Icons_Get(). */
typedef struct st_r_ui_icon_desc
{
    uint8_t const * pixels_be; /**< width * height * 2 bytes, big-endian RGB565, chroma-key 0x07E0. */
    uint16_t        width;
    uint16_t        height;
} r_ui_icon_desc_t;

/** Returns the bitmap descriptor for icon, or NULL when icon is out of range. */
r_ui_icon_desc_t const * R_UI_Icons_Get(r_ui_icon_t icon);

#ifdef __cplusplus
}
#endif

#endif /* R_UI_ICONS_H_ */
