/*******************************************************************************************************************//**
 * @file r_app_display.c
 * @brief Implementation of the R_APP_DISPLAY Display & Touch application controller.
 * NOTE: standalone app-layer wrapper - not called by the APP runtime or demos in this tree (they use R_DISPLAY_SVC/LVGL directly); linker GC'd in APP builds. Kept for bring-up/unit reuse.
 *
 * @req RDISP-CR-030, RDISP-CR-031, RDISP-CR-032, RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include <string.h>
#include "r_app_display.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_APP_DISPLAY_BANNER_HEIGHT    (28U)
#define R_APP_DISPLAY_BANNER_TEXT_X    (8U)
#define R_APP_DISPLAY_BANNER_TEXT_Y    (6U)
#define R_APP_DISPLAY_BANNER_TEXT_SIZE (2U)
#define R_APP_DISPLAY_BTN_TEXT_PAD_X   (6U)
#define R_APP_DISPLAY_BTN_TEXT_PAD_Y   (6U)

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/
typedef struct st_r_app_display_rt
{
    r_app_display_state_t       state;
    r_app_display_cfg_t         cfg;
    r_display_svc_touch_state_t last_touch;
    uint32_t                    touch_count;
    uint32_t                    ticks_run;
} r_app_display_rt_t;

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint32_t r_app_display_sat_add(uint32_t value, uint32_t increment);
static void     r_app_display_reset_runtime(void);
static bool     r_app_display_rotation_is_valid(uint8_t rotation);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static r_app_display_rt_t g_r_app_display = {0};

/*******************************************************************************************************************//**
 * @addtogroup R_APP_DISPLAY
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_APP_DISPLAY and underlying R_DISPLAY_SVC with optional custom rotation and color.
 * @req RDISP-CR-031, RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_Init(r_app_display_cfg_t const * const p_cfg)
{
    fsp_err_t           err;
    r_app_display_cfg_t eff_cfg;

    if (R_APP_DISPLAY_STATE_UNINITIALIZED != g_r_app_display.state)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    if (NULL == p_cfg)
    {
        eff_cfg.rotation = R_DISPLAY_SVC_DEFAULT_ROTATION;
        eff_cfg.bg_color = R_DISPLAY_SVC_DEFAULT_BG_COLOR;
    }
    else
    {
        if (!r_app_display_rotation_is_valid(p_cfg->rotation))
        {
            return FSP_ERR_INVALID_ARGUMENT;
        }

        eff_cfg = *p_cfg;
    }

    err = R_DISPLAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    if (eff_cfg.rotation != R_DISPLAY_SVC_DEFAULT_ROTATION)
    {
        err = R_DISPLAY_SVC_SetRotation(eff_cfg.rotation);
        if (FSP_SUCCESS != err)
        {
            (void) R_DISPLAY_SVC_Close();
            return err;
        }
    }

    if (eff_cfg.bg_color != R_DISPLAY_SVC_DEFAULT_BG_COLOR)
    {
        err = R_DISPLAY_SVC_Clear(eff_cfg.bg_color);
        if (FSP_SUCCESS != err)
        {
            (void) R_DISPLAY_SVC_Close();
            return err;
        }
    }

    r_app_display_reset_runtime();
    g_r_app_display.cfg   = eff_cfg;
    g_r_app_display.state = R_APP_DISPLAY_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_APP_DISPLAY and underlying R_DISPLAY_SVC.
 * @req RDISP-CR-031
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_Close(void)
{
    fsp_err_t err;

    if (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err = R_DISPLAY_SVC_Close();
    r_app_display_reset_runtime();

    return err;
}

/*******************************************************************************************************************//**
 * @brief Steps periodic touch polling and reports debounced touch events and controller health.
 * @req RDISP-CR-032, RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_Process(uint32_t elapsed_ms, r_app_display_status_t * const p_status)
{
    fsp_err_t                   err = FSP_SUCCESS;
    r_display_svc_touch_state_t touch_state;

    if (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_status))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    if (R_APP_DISPLAY_STATE_READY == g_r_app_display.state)
    {
        err = R_DISPLAY_SVC_TouchProcess(elapsed_ms, &touch_state);

        if (FSP_SUCCESS == err)
        {
            g_r_app_display.last_touch = touch_state;
            g_r_app_display.ticks_run  = r_app_display_sat_add(g_r_app_display.ticks_run, 1U);

            if (R_DISPLAY_SVC_TOUCH_PRESSED == touch_state.event)
            {
                g_r_app_display.touch_count = r_app_display_sat_add(g_r_app_display.touch_count, 1U);
            }
        }
        else
        {
            g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
        }
    }

    p_status->state       = g_r_app_display.state;
    p_status->touch       = g_r_app_display.last_touch;
    p_status->touch_count = g_r_app_display.touch_count;
    p_status->ticks_run   = g_r_app_display.ticks_run;

    return err;
}

/*******************************************************************************************************************//**
 * @brief Recovers from FAULT state by closing and re-initializing R_DISPLAY_SVC with saved config.
 * @req RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_Recover(void)
{
    fsp_err_t           err;
    r_app_display_cfg_t saved_cfg;

    if (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state)
    {
        return FSP_ERR_NOT_OPEN;
    }

    saved_cfg = g_r_app_display.cfg;

    if (R_DISPLAY_SVC_IsReady())
    {
        (void) R_DISPLAY_SVC_Close();
    }

    err = R_DISPLAY_SVC_Init();
    if (FSP_SUCCESS != err)
    {
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
        return err;
    }

    err = R_DISPLAY_SVC_SetRotation(saved_cfg.rotation);
    if (FSP_SUCCESS != err)
    {
        (void) R_DISPLAY_SVC_Close();
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
        return err;
    }

    err = R_DISPLAY_SVC_Clear(saved_cfg.bg_color);
    if (FSP_SUCCESS != err)
    {
        (void) R_DISPLAY_SVC_Close();
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
        return err;
    }

    memset(&g_r_app_display.last_touch, 0, sizeof(g_r_app_display.last_touch));
    g_r_app_display.state = R_APP_DISPLAY_STATE_READY;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Clears display screen and escalates to FAULT on hardware SPI error.
 * @req RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_Clear(uint16_t color)
{
    fsp_err_t err;

    if (R_APP_DISPLAY_STATE_READY != g_r_app_display.state)
    {
        return (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    err = R_DISPLAY_SVC_Clear(color);
    if (FSP_SUCCESS != err)
    {
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Renders a top header banner bar with title text.
 * @req RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_ShowBanner(char const * const p_title, uint16_t fg_color, uint16_t bg_color)
{
    fsp_err_t            err;
    uint16_t             w = 0U;
    uint16_t             h = 0U;
    r_display_svc_rect_t bar;

    if (R_APP_DISPLAY_STATE_READY != g_r_app_display.state)
    {
        return (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    if (NULL == p_title)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_DISPLAY_SVC_GetDimensions(&w, &h);
    if (FSP_SUCCESS != err) { return err; }

    bar.x      = 0U;
    bar.y      = 0U;
    bar.width  = w;
    bar.height = (h >= R_APP_DISPLAY_BANNER_HEIGHT) ? R_APP_DISPLAY_BANNER_HEIGHT : h;

    err = R_DISPLAY_SVC_DrawRect(&bar, bg_color, true);
    if (FSP_SUCCESS != err)
    {
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
        return err;
    }

    err = R_DISPLAY_SVC_DrawText(p_title,
                                 R_APP_DISPLAY_BANNER_TEXT_X,
                                 R_APP_DISPLAY_BANNER_TEXT_Y,
                                 fg_color,
                                 R_APP_DISPLAY_BANNER_TEXT_SIZE,
                                 bg_color);
    if (FSP_SUCCESS != err)
    {
        g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
    }

    return err;
}

/*******************************************************************************************************************//**
 * @brief Renders a bordered UI button with optional text label inside p_rect.
 * @req RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/
fsp_err_t R_APP_Display_DrawButton(r_display_svc_rect_t const * const p_rect,
                                   char const * const p_label,
                                   uint16_t fill_color,
                                   uint16_t border_color,
                                   uint16_t text_color)
{
    fsp_err_t err;

    if (R_APP_DISPLAY_STATE_READY != g_r_app_display.state)
    {
        return (R_APP_DISPLAY_STATE_UNINITIALIZED == g_r_app_display.state) ? FSP_ERR_NOT_OPEN : FSP_ERR_ABORTED;
    }

    if ((NULL == p_rect) || (0U == p_rect->width) || (0U == p_rect->height))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_DISPLAY_SVC_DrawRect(p_rect, fill_color, true);
    if (FSP_SUCCESS != err) { g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT; return err; }

    err = R_DISPLAY_SVC_DrawRect(p_rect, border_color, false);
    if (FSP_SUCCESS != err) { g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT; return err; }

    if (NULL != p_label)
    {
        err = R_DISPLAY_SVC_DrawText(p_label,
                                     (uint16_t) (p_rect->x + R_APP_DISPLAY_BTN_TEXT_PAD_X),
                                     (uint16_t) (p_rect->y + R_APP_DISPLAY_BTN_TEXT_PAD_Y),
                                     text_color,
                                     1U,
                                     fill_color);
        if (FSP_SUCCESS != err)
        {
            g_r_app_display.state = R_APP_DISPLAY_STATE_FAULT;
            return err;
        }
    }

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Returns true if a debounced touch-down edge occurred inside p_rect on this cycle.
 * @req RDISP-CR-033, RDISP-CR-034
 **********************************************************************************************************************/
bool R_APP_Display_IsButtonTouched(r_display_svc_rect_t const * const p_rect,
                                   r_app_display_status_t const * const p_status)
{
    if ((NULL == p_rect) || (NULL == p_status))
    {
        return false;
    }

    if ((R_DISPLAY_SVC_TOUCH_PRESSED != p_status->touch.event) || (!p_status->touch.coords_valid))
    {
        return false;
    }

    return R_DISPLAY_SVC_RectContains(p_rect, p_status->touch.x, p_status->touch.y);
}

/*******************************************************************************************************************//**
 * @brief Returns current health state of R_APP_DISPLAY.
 * @req RDISP-CR-031, RDISP-CR-034
 **********************************************************************************************************************/
r_app_display_state_t R_APP_Display_GetState(void)
{
    return g_r_app_display.state;
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

static uint32_t r_app_display_sat_add(uint32_t value, uint32_t increment)
{
    if (increment > (UINT32_MAX - value))
    {
        return UINT32_MAX;
    }

    return (value + increment);
}

static void r_app_display_reset_runtime(void)
{
    memset(&g_r_app_display, 0, sizeof(g_r_app_display));
    g_r_app_display.state = R_APP_DISPLAY_STATE_UNINITIALIZED;
}

static bool r_app_display_rotation_is_valid(uint8_t rotation)
{
    return (rotation <= R_ILI9341_ROT_HORIZONTAL_2);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_APP_DISPLAY)
 **********************************************************************************************************************/
