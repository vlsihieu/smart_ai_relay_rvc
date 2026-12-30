/*******************************************************************************************************************//**
 * @file r_ui_adapter.c
 * @brief Connects the EEZ/LVGL screens (src/ui/core) to the Smart AI Relay runtime snapshot and drives navigation.
 *
 * @details
 *  - The EEZ-generated screens.c is never edited: every binding goes through the global `objects` struct.
 *  - Refresh (every 200 ms from the runtime) updates the status bar of all 15 screens and the data labels of the
 *    active screen only; unchanged texts/colours are not rewritten.
 *  - Touch: tiles, list rows, relay cards, switches, the schedule card and the soft/hint labels are made clickable
 *    here and only post runtime commands (R_APP_Runtime_PostCommand) or navigate (ui_goto).
 *  - Hardware keys: R_UI_Adapter_ProcessInput() consumes the button actions collected by the runtime every 5 ms
 *    (UP/DOWN/LEFT/RIGHT move the focus, SELECT activates, BACK = soft action, FRONT = home / main menu).
 *  - Transient feedback: while snapshot.toast_ms > 0 the hint label of the active screen shows snapshot.toast.
 *  - Several screens reuse their widgets in place: Diagnostics (main <-> error history pages), Settings
 *    (list <-> Date & Time editor <-> Device Information). Relay Schedule is a small weekly-schedule editor.
 **********************************************************************************************************************/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "r_ui_adapter.h"
#include "r_app_runtime.h"
#include "r_app_engine.h"
#include "r_app_model.h"
#include "r_app_storage.h"
#include "r_app_config.h"
#include "r_btn_service.h"
#include "r_ui_icons.h"
#include "r_display_service.h"
#include "common_utils.h"

/* ui.h pulls in the LVGL headers; keep this strict project's warning set applicable to our own code only. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "ui.h"
#pragma GCC diagnostic pop

/* Traditional Chinese (Taiwan) subset fonts generated from Microsoft JhengHei with lv_font_conv
 * (src/ui/core/src/lv_font_tc_{10,12,14}.c); selected per-label by ui_set_text() when the
 * displayed text contains CJK characters. */
LV_FONT_DECLARE(lv_font_tc_10);
LV_FONT_DECLARE(lv_font_tc_12);
LV_FONT_DECLARE(lv_font_tc_14);

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

/* Siemens-style light palette (2026-12-24): white surfaces, petrol-blue primary, ONE muted color per
 * meaning (green=OK/running, red=fault, amber=pending) and gray for everything secondary. The historical
 * macro names are kept (UI_COLOR_WHITE is now the dark primary TEXT color on light backgrounds). */
#define UI_COLOR_GREEN          (0x1E7A46U) /**< Connected / running / ready (muted, semantic only). */
#define UI_COLOR_RED            (0xB3261EU) /**< Disconnected / warning / error. */
#define UI_COLOR_AMBER          (0x9A6B00U) /**< Connecting / stopped / pending confirmation (readable on white). */
#define UI_COLOR_SLATE          (0x52656FU) /**< Secondary text / values. */
#define UI_COLOR_GRAY           (0x8496A0U) /**< Disabled / not configured. */
#define UI_COLOR_DIM            (0xB7C5CCU) /**< Inactive status bar icon / unavailable action. */
#define UI_COLOR_WHITE          (0x16303AU) /**< Primary text (dark blue-slate on light theme). */
#define UI_COLOR_FOOTER         (0x00505EU) /**< Footer soft-key text (deep petrol). */
#define UI_COLOR_HINT           (0x007A87U) /**< Hint text / focus border (Siemens petrol blue). */
#define UI_COLOR_TOAST          (0x00505EU) /**< Transient toast text (replaces the hint for 2 s, deep petrol). */
#define UI_COLOR_TITLE          (0x00505EU) /**< Page titles (deep petrol, like the Siemens wordmark). */
#define UI_COLOR_CARD_BG        (0xFFFFFFU) /**< Idle row / card background (white). */
#define UI_COLOR_CARD_BORDER    (0xB9CDD6U) /**< Idle row / card border (pale blue-gray). */
#define UI_COLOR_SEL_BG         (0xD8E9EEU) /**< Focused row background (light petrol tint). */
#define UI_COLOR_TILE_BG        (0xFFFFFFU) /**< Idle main-menu tile background (white). */
#define UI_COLOR_RELAY_ON_BG    (0xE2EFE6U) /**< Relay card background while the relay is ON (pale green tint). */
#define UI_COLOR_SCREEN_BG      (0xE7EEF1U) /**< Screen root background (light blue-gray). */
#define UI_COLOR_FOOTER_BG      (0xDCE7ECU) /**< Footer bar background (slightly deeper tint than screen). */

/* FontAwesome glyphs used by the EEZ screens: U+F053 (chevron-left) on soft keys, U+F054 (chevron-right) on hints. */
#define UI_GLYPH_LEFT           "<"
#define UI_GLYPH_RIGHT          ">"

#define UI_SCREEN_COUNT         ((uint32_t) _SCREEN_ID_LAST)
#define UI_QR_PIN_LIFETIME_MS   (300000U)   /**< QR access PIN is regenerated every 5 minutes. */
#define UI_CONFIRM_TIMEOUT_MS   (3000U)     /**< "Tap again to confirm" window for Restart / Factory Reset. */
#define UI_LIST_VISIBLE_ROWS    (5U)        /**< Settings rows that fit in the 156 px list viewport. */
#define UI_RD_ROW_COUNT         (9U)        /**< Rows on the dynamic Relay Details screen. */
#define UI_RD_PULSE_PRESET_COUNT (5U)       /**< Pulse duration presets cycled with LEFT/RIGHT. */
#define UI_AR_VISIBLE_ROWS      (6U)        /**< Rule rows visible on the dynamic AI Rules screen. */
#define UI_AR_PULSE_PRESET_COUNT (6U)       /**< Pulse duration presets cycled in AI rule edit mode. */
#define UI_AR_AND_BASE          (9U)        /**< First AND X input editor field index. */
#define UI_AR_AND_COUNT         (R_APP_RULE_INPUT_COUNT) /**< 12 AND mask bit fields. */
#define UI_AR_FIELD_COUNT       (UI_AR_AND_BASE + UI_AR_AND_COUNT) /**< 21 editable fields (scroll window 6). */
#define UI_ST_ROW_COUNT         (6U)        /**< Rows on the dynamic Program/Storage screen. */
#define UI_SET_DISPLAY_ROWS     (5U)        /**< Rows on the Settings > Display/Touch sub-view. */
#define UI_CAL_TARGET_COUNT     (4U)        /**< 4-corner affine touch calibration points. */
#define UI_CAL_TIMER_MS         (10U)       /**< Raw touch poll period during calibration. */
#define UI_CAL_MIN_SAMPLES      (1U)        /**< Raw bursts required before a target touch is accepted. */
#define UI_CAL_MAX_SAMPLES      (12U)       /**< Samples averaged per target touch. */

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

typedef struct st_ui_statusbar
{
    lv_obj_t * relay_cnt;
    lv_obj_t * wifi;
    lv_obj_t * ai_led;
    lv_obj_t * clock;
} ui_statusbar_t;

typedef enum e_ui_set_view
{
    UI_SET_LIST = 0,   /**< 10-item settings list. */
    UI_SET_DATETIME,   /**< In-place date & time editor. */
    UI_SET_DEVINFO,    /**< In-place device information view. */
    UI_SET_DISPLAY,    /**< In-place Display / Touch calibration and diagnostics view. */
    UI_SET_WIFI,       /**< In-place Wi-Fi state + SoftAP/WPS actions view. */
    UI_SET_NAMEEDIT    /**< In-place device/relay name editor (shared by DevInfo and Relay Details). */
} ui_set_view_t;

typedef enum e_ui_cal_mode
{
    UI_CAL_TARGET = 0, /**< Waiting for a touch on the highlighted corner target. */
    UI_CAL_TEST        /**< Calibration applied; touches move the test dot. */
} ui_cal_mode_t;

typedef enum e_ui_diag_view
{
    UI_DIAG_MAIN = 0,  /**< Run System Check / View Error History / Clear History. */
    UI_DIAG_HISTORY    /**< Paged error log (3 rows per page, tap row = acknowledge). */
} ui_diag_view_t;

typedef enum e_ui_confirm
{
    UI_CONFIRM_NONE = 0,
    UI_CONFIRM_RESTART,
    UI_CONFIRM_FACTORY
} ui_confirm_t;

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/

static ui_statusbar_t    s_sb[UI_SCREEN_COUNT];
static bool              s_initialized;
static uint8_t           s_lang;       /**< Active UI language (R_APP_LANG_EN / R_APP_LANG_TW). */
static bool              s_lang_pending; /**< Language toggle posted; snapshot sync waits until the runtime applies it. */
static enum ScreensEnum  s_screen = SCREEN_ID_HOME;
static bool              s_hw_focus;      /**< True after the last input was an arrow key (shows the focus cursor). */
static uint8_t           s_sel;           /**< Generic cursor: programs, action lists, diagnostics, settings, date/time. */
static uint8_t           s_menu_sel;      /**< Main menu tile cursor (0..5). */
static uint8_t           s_relay_sel;     /**< Relay Control card cursor (0..7). */
static uint8_t           s_sched_relay;   /**< Relay Schedule editor: relay 0..7. */
static uint8_t           s_sched_slot;    /**< Relay Schedule editor: slot 0..2. */
static uint8_t           s_sched_row;     /**< Relay Schedule editor: row 0..4. */
static uint8_t           s_sched_day;     /**< Relay Schedule editor: day cursor 0..6. */
static uint8_t           s_sched_field;   /**< Relay Schedule editor: time field 0=ON h, 1=ON m, 2=OFF h, 3=OFF m. */
static bool              s_sw_syncing;    /**< Guard: refresh is writing the relay switches, ignore value events. */
static ui_set_view_t     s_set_view;
static uint8_t           s_set_ret;       /**< Settings list row to restore when leaving a sub-view. */
static ui_confirm_t      s_confirm;
static uint32_t          s_confirm_until;
static uint16_t          s_dt_year;
static uint8_t           s_dt_month;
static uint8_t           s_dt_day;
static uint8_t           s_dt_hour;
static uint8_t           s_dt_minute;
static uint8_t           s_name_target;    /**< Name editor target: 0 = device name, 1 = relay name. */
static uint8_t           s_name_ch;        /**< Relay channel whose name is being edited (relay target only). */
static bool              s_name_from_rd;   /**< Name editor was opened from Relay Details (return there on close). */
static char              s_name_buf[R_APP_NAME_LEN]; /**< Editable copy of the name being edited. */
static uint8_t           s_name_len;       /**< Current edited name length (excluding NUL). */
static uint8_t           s_name_pos;       /**< Cursor position 0..s_name_len (== len is the append slot). */
static bool              s_qr_kick;        /**< Wi-Fi SoftAP auto-start already requested for this QR entry. */
static bool              s_ai_forget_armed;   /**< AI Forget double-tap confirmation armed. */
static uint32_t          s_ai_forget_until;   /**< LVGL tick until the AI Forget confirmation stays valid. */
static ui_diag_view_t    s_diag_view;
static uint8_t           s_diag_page;
static uint32_t          s_qr_pin;
static lv_obj_t *        s_qr_widget;      /**< Scannable QR code on the QR screen (created in Adapter_Init). */
static char              s_qr_content[48]; /**< Last text encoded into s_qr_widget (update only on change). */
static uint32_t          s_qr_deadline;
static uint32_t          s_rng_state;

/* Dynamic Relay Details screen (built with LVGL directly; EEZ screens.c is not modified). */
static lv_obj_t *        s_rd_screen;
static lv_obj_t *        s_rd_relay_cnt;
static lv_obj_t *        s_rd_wifi;
static lv_obj_t *        s_rd_ai_led;
static lv_obj_t *        s_rd_clock;
static lv_obj_t *        s_rd_ptitle;
static lv_obj_t *        s_rd_pbadge;
static lv_obj_t *        s_rd_soft;
static lv_obj_t *        s_rd_hint;
static lv_obj_t *        s_rd_rows[UI_RD_ROW_COUNT];
static lv_obj_t *        s_rd_la[UI_RD_ROW_COUNT];
static lv_obj_t *        s_rd_lb[UI_RD_ROW_COUNT];
static bool              s_rd_active;     /**< True while the dynamic Relay Details screen is displayed. */
static uint8_t           s_rd_channel;    /**< Relay 0..7 shown on Relay Details. */
static uint8_t           s_rd_sel;        /**< Selected row 0..8 on Relay Details. */

static uint32_t const    s_rd_pulse_presets[UI_RD_PULSE_PRESET_COUNT] =
{
    500U, 1000U, 2000U, 5000U, 10000U
};

/* Dynamic AI Rules screen (17th screen; list + in-place rule editor, outside EEZ screens.c). */
static lv_obj_t *        s_ar_screen;
static lv_obj_t *        s_ar_relay_cnt;
static lv_obj_t *        s_ar_wifi;
static lv_obj_t *        s_ar_ai_led;
static lv_obj_t *        s_ar_clock;
static lv_obj_t *        s_ar_ptitle;
static lv_obj_t *        s_ar_pbadge;
static lv_obj_t *        s_ar_info;
static lv_obj_t *        s_ar_soft;
static lv_obj_t *        s_ar_hint;
static lv_obj_t *        s_ar_rows[UI_AR_VISIBLE_ROWS];
static lv_obj_t *        s_ar_la[UI_AR_VISIBLE_ROWS];
static lv_obj_t *        s_ar_lb[UI_AR_VISIBLE_ROWS];
static bool              s_ar_active;     /**< True while the dynamic AI Rules screen is displayed. */
static bool              s_ar_edit;       /**< False = rule list, true = selected rule editor. */
static uint8_t           s_ar_sel;        /**< Selected rule index 0..R_APP_MAX_AI_RULES-1. */
static uint8_t           s_ar_top;        /**< First visible rule row in the list. */
static uint8_t           s_ar_field;      /**< Selected field index 0..UI_AR_FIELD_COUNT-1 in edit mode. */

/* Programmatic PID panel on the AI Detail screen (phase 1: PID rule 1 only; LVGL objects outside EEZ screens.c). */
static lv_obj_t *        s_pid_panel;
static lv_obj_t *        s_pid_status;
static lv_obj_t *        s_pid_btn_en;
static lv_obj_t *        s_pid_btn_mode;
static lv_obj_t *        s_pid_btn_rule;
static lv_obj_t *        s_pid_btn_field;
static lv_obj_t *        s_pid_btn_relay;
static lv_obj_t *        s_pid_btn_out;
static uint8_t           s_pid_sel;
static uint8_t           s_pid_field;

static uint32_t const    s_ar_pulse_presets[UI_AR_PULSE_PRESET_COUNT] =
{
    500U, 1000U, 2000U, 3000U, 5000U, 10000U
};

/* Dynamic Program/Storage screen (dedicated D1-UI-003 screen; LVGL only, outside EEZ screens.c). */
static lv_obj_t *        s_st_screen;
static lv_obj_t *        s_st_relay_cnt;
static lv_obj_t *        s_st_wifi;
static lv_obj_t *        s_st_ai_led;
static lv_obj_t *        s_st_clock;
static lv_obj_t *        s_st_ptitle;
static lv_obj_t *        s_st_pbadge;
static lv_obj_t *        s_st_info;
static lv_obj_t *        s_st_soft;
static lv_obj_t *        s_st_hint;
static lv_obj_t *        s_st_rows[UI_ST_ROW_COUNT];
static lv_obj_t *        s_st_la[UI_ST_ROW_COUNT];
static lv_obj_t *        s_st_lb[UI_ST_ROW_COUNT];
static bool              s_st_active;     /**< True while the dynamic Program/Storage screen is displayed. */
static uint8_t           s_st_sel;        /**< Selected row 0..UI_ST_ROW_COUNT-1. */

/* Touch calibration / verification overlay (opened from Settings > Display/Touch). */
static lv_obj_t *        s_cal_screen;
static lv_obj_t *        s_cal_target;
static lv_obj_t *        s_cal_dot;
static lv_obj_t *        s_cal_info;
static lv_obj_t *        s_cal_live;
static lv_obj_t *        s_cal_btn;
static lv_obj_t *        s_cal_btn_lbl;
static lv_timer_t *      s_cal_timer;
static bool              s_cal_active;
static ui_cal_mode_t     s_cal_mode;
static uint8_t           s_cal_step;
static bool              s_cal_holding;
static uint8_t           s_cal_sample_n;
static uint32_t          s_cal_sum_x;
static uint32_t          s_cal_sum_y;
static uint16_t          s_cal_raw[UI_CAL_TARGET_COUNT][2];

static uint16_t const    s_cal_target_x[UI_CAL_TARGET_COUNT] = { 16U, 303U, 16U, 303U };
static uint16_t const    s_cal_target_y[UI_CAL_TARGET_COUNT] = { 16U, 16U, 223U, 223U };

/* Pre-rendered icon descriptors (created once, shared by every overlay lv_img object). */
static lv_img_dsc_t      s_ui_icon_dsc[R_UI_ICON_COUNT];
static bool              s_ui_icon_dsc_ready;

static char const        s_day_letters[7] = { 'M', 'T', 'W', 'T', 'F', 'S', 'S' };

static void ui_goto(enum ScreensEnum id);
static void ui_open_relay_details(uint8_t ch);
static void ui_open_ai_rules(void);
static void ui_ar_activate(void);
static void ui_ar_back(void);
static void ui_open_storage(void);
static void ui_st_back(void);
static void ui_st_activate(void);
static void ui_display_activate(uint8_t idx);
static void ui_open_relay_details(uint8_t ch);
static void ui_cal_start(void);
static void ui_cal_stop(void);
static void ui_cal_done_or_cancel(void);
static void ui_cal_create(void);
static void ui_cal_timer_cb(lv_timer_t * timer);

/***********************************************************************************************************************
 * Private functions: LVGL helpers
 **********************************************************************************************************************/

#include "r_ui_i18n.inc"

/* Pattern rules for snprintf()-composed strings (values embedded between fixed English fragments).
 * Applied after the exact-match dictionary, in table order; each rule fires at most once per call. */
#define UI_TR_PREFIX   (0U)
#define UI_TR_CONTAINS (1U)
#define UI_TR_SUFFIX   (2U)
#define UI_TR_BUF_SIZE (160U)

static const struct
{
    uint8_t      kind;
    char const * from;
    char const * to;
} s_ui_i18n_patterns[] =
{
    { UI_TR_PREFIX, "Program: ", "程式：" },
    { UI_TR_PREFIX, "Started: ", "已啟動：" },
    { UI_TR_PREFIX, "Stopped: ", "已停止：" },
    { UI_TR_PREFIX, "Enabled: ", "已啟用：" },
    { UI_TR_PREFIX, "Disabled: ", "已停用：" },
    { UI_TR_PREFIX, "AI model: ", "AI 模型：" },
    { UI_TR_PREFIX, "Model: ", "模型：" },
    { UI_TR_PREFIX, "Test: ", "測試：" },
    { UI_TR_PREFIX, "Schedule: ", "排程：" },
    { UI_TR_PREFIX, "AI Rule: ", "AI 規則：" },
    { UI_TR_PREFIX, "Rule ", "規則 " },
    { UI_TR_PREFIX, "Input ", "輸入 " },
    { UI_TR_PREFIX, "Counter ", "計數器 " },
    { UI_TR_PREFIX, "Pulsing ", "脈衝中 " },
    { UI_TR_PREFIX, "Pulse ", "脈衝 " },
    { UI_TR_PREFIX, "Today ", "今日 " },
    { UI_TR_PREFIX, "Live: ", "即時：" },
    { UI_TR_PREFIX, "Page ", "頁 " },
    { UI_TR_PREFIX, "CNT ", "計數 " },
    { UI_TR_PREFIX, "TMR ", "定時 " },
    { UI_TR_PREFIX, "Targets: ", "目標：" },
    { UI_TR_PREFIX, "System check: ", "系統檢查：" },
    { UI_TR_CONTAINS, " rules ", " 規則 " },
    { UI_TR_CONTAINS, " Pulse ", " 脈衝 " },
    { UI_TR_CONTAINS, " pulse ", " 脈衝 " },
    { UI_TR_CONTAINS, " safe state: ", " 安全狀態：" },
    { UI_TR_CONTAINS, ": pulse ", "：脈衝 " },
    { UI_TR_CONTAINS, "  Unknown: ", "  未知：" },
    { UI_TR_CONTAINS, " ON \xE2\x80\xA2 ", " 開啟 \xE2\x80\xA2 " },
    { UI_TR_SUFFIX, " DISCONNECTED", " 未連線" },
    { UI_TR_SUFFIX, " CONNECTED", " 已連線" },
    { UI_TR_SUFFIX, " ENABLED", " 已啟用" },
    { UI_TR_SUFFIX, " DISABLED", " 已停用" },
    { UI_TR_SUFFIX, " RUNNING", " 執行中" },
    { UI_TR_SUFFIX, " STOPPED", " 已停止" },
    { UI_TR_SUFFIX, " READY", " 就緒" },
    { UI_TR_SUFFIX, " OFFLINE", " 離線" },
    { UI_TR_SUFFIX, " ONLINE", " 線上" },
    { UI_TR_SUFFIX, " ON", " 開啟" },
    { UI_TR_SUFFIX, " OFF", " 關閉" },
    { UI_TR_SUFFIX, " rising", " 上升緣" },
    { UI_TR_SUFFIX, " falling", " 下降緣" },
    { UI_TR_SUFFIX, " edges", " 邊緣" },
    { UI_TR_SUFFIX, " Follow", " 跟隨" },
    { UI_TR_SUFFIX, " warn", " 警告" },
    { UI_TR_SUFFIX, " WARN", " 警告" },
    { UI_TR_SUFFIX, " issue(s)", " 個問題" },
    { UI_TR_SUFFIX, " (on connect)", "（連線時套用）" },
    { UI_TR_SUFFIX, "  ID map ready", "  ID 對應就緒" },
    { UI_TR_SUFFIX, " acknowledged", " 已確認" },
};

static char s_ui_tr_buf[UI_TR_BUF_SIZE];

static bool ui_tr_replace_at(char * buf, size_t ctl, size_t pos, size_t skip, char const * to, size_t * p_len)
{
    size_t const to_len = strlen(to);
    size_t       new_len;

    if ((pos + skip) > ctl)
    {
        return false;
    }
    new_len = (ctl - skip) + to_len;
    if (new_len >= UI_TR_BUF_SIZE)
    {
        return false;
    }
    (void) memmove(&buf[pos + to_len], &buf[pos + skip], (ctl - (pos + skip)) + 1U);
    (void) memcpy(&buf[pos], to, to_len);
    *p_len = new_len;

    return true;
}

/* Exact-match EN -> TW lookup (table above); on a miss, pattern rules translate the fixed fragments of
 * snprintf()-composed strings into s_ui_tr_buf. Returns txt unchanged in English mode or when nothing matches. */
static char const * ui_translate_text(char const * txt)
{
    unsigned i;

    if (R_APP_LANG_TW != s_lang)
    {
        return txt;
    }

    for (i = 0U; i < s_ui_i18n_count; i++)
    {
        if (0 == strcmp(txt, s_ui_i18n[i].en))
        {
            return s_ui_i18n[i].tw;
        }
    }

    {
        size_t len   = strlen(txt);
        bool   fired = false;

        if (len < UI_TR_BUF_SIZE)
        {
            unsigned const pat_count = (unsigned) (sizeof(s_ui_i18n_patterns) / sizeof(s_ui_i18n_patterns[0]));

            (void) memcpy(s_ui_tr_buf, txt, len + 1U);
            for (i = 0U; i < pat_count; i++)
            {
                size_t       from_len = strlen(s_ui_i18n_patterns[i].from);
                char const * hit      = NULL;
                size_t       pos      = 0U;
                bool         matched  = false;

                if (UI_TR_PREFIX == s_ui_i18n_patterns[i].kind)
                {
                    matched = (0 == strncmp(s_ui_tr_buf, s_ui_i18n_patterns[i].from, from_len));
                }
                else if (UI_TR_SUFFIX == s_ui_i18n_patterns[i].kind)
                {
                    matched = ((len >= from_len) &&
                               (0 == strcmp(&s_ui_tr_buf[len - from_len], s_ui_i18n_patterns[i].from)));
                    pos = (len >= from_len) ? (len - from_len) : 0U;
                }
                else
                {
                    hit     = strstr(s_ui_tr_buf, s_ui_i18n_patterns[i].from);
                    matched = (NULL != hit);
                    pos     = (NULL != hit) ? (size_t) (hit - s_ui_tr_buf) : 0U;
                }

                if (matched && ui_tr_replace_at(s_ui_tr_buf, len, pos, from_len, s_ui_i18n_patterns[i].to, &len))
                {
                    fired = true;
                }
            }

            if (fired)
            {
                return s_ui_tr_buf;
            }
        }
    }

    return txt;
}

/* True when the UTF-8 text contains a CJK ideograph (codepoint >= U+2E80). */
static bool ui_text_has_cjk(char const * txt)
{
    size_t const len = strlen(txt);
    size_t       i   = 0U;

    while (i < len)
    {
        uint8_t const b   = (uint8_t) txt[i];
        size_t        adv = 1U;

        if ((0xE0U <= b) && (b <= 0xEFU))
        {
            adv = 3U;
            if ((i + 2U) < len)
            {
                uint32_t const cp = (((uint32_t) (b & 0x0FU)) << 12) |
                                    (((uint32_t) (((uint8_t) txt[i + 1U]) & 0x3FU)) << 6) |
                                    ((uint32_t) (((uint8_t) txt[i + 2U]) & 0x3FU));
                if (cp >= 0x2E80U)
                {
                    return true;
                }
            }
        }
        else if (b >= 0xF0U)
        {
            adv = 4U;
        }
        else if (b >= 0xC0U)
        {
            adv = 2U;
        }

        i += adv;
    }

    return false;
}

/* Montserrat has no CJK glyphs; labels showing Traditional Chinese text use the subset TC font of the same
 * nominal size, and switch back to Montserrat for Latin-only text. Unmapped fonts (icons) are left alone. */
static lv_font_t const * ui_font_for_text(lv_font_t const * cur, char const * txt)
{
    bool const want_tc = ui_text_has_cjk(txt);

    if (cur == &lv_font_montserrat_10)
    {
        return want_tc ? &lv_font_tc_10 : cur;
    }
    if (cur == &lv_font_montserrat_12)
    {
        return want_tc ? &lv_font_tc_12 : cur;
    }
    if (cur == &lv_font_montserrat_14)
    {
        return want_tc ? &lv_font_tc_14 : cur;
    }
    if (cur == &lv_font_tc_10)
    {
        return want_tc ? cur : &lv_font_montserrat_10;
    }
    if (cur == &lv_font_tc_12)
    {
        return want_tc ? cur : &lv_font_montserrat_12;
    }
    if (cur == &lv_font_tc_14)
    {
        return want_tc ? cur : &lv_font_montserrat_14;
    }

    return cur;
}

/* lv_obj_get_style_text_font() returns an aggregate internally; the call site is ours, the warning is LVGL's. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waggregate-return"

static void ui_set_text(lv_obj_t * lbl, char const * txt)
{
    char const *        disp;
    char const *        current;
    lv_font_t const *   cur_font;
    lv_font_t const *   want_font;

    if ((NULL == lbl) || (NULL == txt))
    {
        return;
    }

    disp      = ui_translate_text(txt);
    cur_font  = lv_obj_get_style_text_font(lbl, LV_PART_MAIN);
    want_font = ui_font_for_text(cur_font, disp);
    if (want_font != cur_font)
    {
        lv_obj_set_style_text_font(lbl, want_font, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    current = lv_label_get_text(lbl);
    if ((NULL == current) || (0 != strcmp(current, disp)))
    {
        lv_label_set_text(lbl, disp);
    }
}

#pragma GCC diagnostic pop

/* lv_obj_get_style_*() / lv_color_hex() return lv_color_t by value; the aggregate-return warning is raised at our
 * call site even though the code belongs to LVGL. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waggregate-return"

static void ui_set_text_color(lv_obj_t * obj, uint32_t rgb)
{
    lv_color_t const color = lv_color_hex(rgb);

    if (NULL == obj)
    {
        return;
    }

    if (lv_obj_get_style_text_color(obj, LV_PART_MAIN).full != color.full)
    {
        lv_obj_set_style_text_color(obj, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

static void ui_set_bg_color(lv_obj_t * obj, uint32_t rgb)
{
    lv_color_t const color = lv_color_hex(rgb);

    if (NULL == obj)
    {
        return;
    }

    if (lv_obj_get_style_bg_color(obj, LV_PART_MAIN).full != color.full)
    {
        lv_obj_set_style_bg_color(obj, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

static void ui_set_border_color(lv_obj_t * obj, uint32_t rgb)
{
    lv_color_t const color = lv_color_hex(rgb);

    if (NULL == obj)
    {
        return;
    }

    if (lv_obj_get_style_border_color(obj, LV_PART_MAIN).full != color.full)
    {
        lv_obj_set_style_border_color(obj, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

#pragma GCC diagnostic pop

static void ui_set_hidden(lv_obj_t * obj, bool hidden)
{
    if (NULL == obj)
    {
        return;
    }

    if (hidden)
    {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void ui_bind_click(lv_obj_t * obj, lv_event_cb_t cb, uint32_t arg)
{
    if (NULL == obj)
    {
        return;
    }

    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    (void) lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, (void *) (uintptr_t) arg);
}

static uint32_t ui_event_arg(lv_event_t * e)
{
    return (uint32_t) (uintptr_t) lv_event_get_user_data(e);
}

/* True when the event was raised by the object itself and not bubbled up from a clickable child (e.g. a switch). */
static bool ui_event_on_self(lv_event_t * e)
{
    return (lv_event_get_target(e) == lv_event_get_current_target(e));
}

/***********************************************************************************************************************
 * Private functions: pre-rendered icon overlays (no screens.c edits)
 **********************************************************************************************************************/

static void ui_icon_dsc_init(void)
{
    uint32_t i;

    for (i = 0U; i < (uint32_t) R_UI_ICON_COUNT; i++)
    {
        r_ui_icon_desc_t const * desc = R_UI_Icons_Get((r_ui_icon_t) i);
        lv_img_dsc_t *           dsc  = &s_ui_icon_dsc[i];

        (void) memset(dsc, 0, sizeof(*dsc));
        if (NULL == desc)
        {
            continue;
        }

        dsc->header.always_zero = 0U;
        dsc->header.cf          = (uint32_t) LV_IMG_CF_TRUE_COLOR_CHROMA_KEYED;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
        dsc->header.w           = desc->width;
        dsc->header.h           = desc->height;
#pragma GCC diagnostic pop
        dsc->data_size          = (uint32_t) desc->width * (uint32_t) desc->height * 2U;
        dsc->data               = desc->pixels_be;
    }
    s_ui_icon_dsc_ready = true;
}

/* Creates a non-clickable lv_img icon as a child of parent at (x, y); clicks pass through to the EEZ widget. */
static lv_obj_t * ui_overlay_icon(lv_obj_t * parent, r_ui_icon_t icon, lv_coord_t x, lv_coord_t y)
{
    uint32_t  idx = (uint32_t) icon;
    lv_obj_t * img;

    if ((NULL == parent) || (idx >= (uint32_t) R_UI_ICON_COUNT))
    {
        return NULL;
    }

    if (!s_ui_icon_dsc_ready)
    {
        ui_icon_dsc_init();
    }
    if (NULL == s_ui_icon_dsc[idx].data)
    {
        return NULL;
    }

    img = lv_img_create(parent);
    if (NULL == img)
    {
        return NULL;
    }

    lv_img_set_src(img, &s_ui_icon_dsc[idx]);
    lv_obj_set_pos(img, x, y);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
    return img;
}

/* Replaces EEZ text-glyph/placeholder icons with pre-rendered RGB565 bitmaps without touching screens.c. */
static void ui_apply_icon_overlays(void)
{
    struct st_ui_home_btn_map
    {
        lv_obj_t * btn;
        lv_obj_t * glyph;
    };
    struct st_ui_tile_ico_map
    {
        lv_obj_t *            ico;
        lv_obj_t *            sym;
        r_ui_icon_t           icon;
    };
    struct st_ui_home_btn_map home_btns[] =
    {
        { objects.m_btn_home,             objects.m_btn_home_ic },
        { objects.home_btn_home,          objects.home_btn_home_ic },
        { objects.programs_btn_home,      objects.programs_btn_home_ic },
        { objects.program_detail_btn_home,objects.program_detail_btn_home_ic },
        { objects.program_actions_btn_home, objects.program_actions_btn_home_ic },
        { objects.ai_modules_btn_home,    objects.ai_modules_btn_home_ic },
        { objects.ai_detail_btn_home,     objects.ai_detail_btn_home_ic },
        { objects.ai_actions_btn_home,    objects.ai_actions_btn_home_ic },
        { objects.relay_btn_home,         objects.relay_btn_home_ic },
        { objects.relay_schedule_btn_home,objects.relay_schedule_btn_home_ic },
        { objects.status_system_btn_home, objects.status_system_btn_home_ic },
        { objects.status_network_btn_home,objects.status_network_btn_home_ic },
        { objects.status_diag_btn_home,   objects.status_diag_btn_home_ic },
        { objects.settings_btn_home,      objects.settings_btn_home_ic },
        { objects.qr_screen_btn_home,     objects.qr_screen_btn_home_ic }
    };
    struct st_ui_tile_ico_map tile_icos[] =
    {
        { objects.m_tile_home_ico,    objects.m_tile_home_sym,    R_UI_ICON_HOME_24 },
        { objects.m_tile_program_ico, objects.m_tile_program_sym, R_UI_ICON_PROGRAM_24 },
        { objects.m_tile_ai_ico,      objects.m_tile_ai_sym,      R_UI_ICON_AI_24 },
        { objects.m_tile_relay_ico,   objects.m_tile_relay_sym,   R_UI_ICON_RELAY_24 },
        { objects.m_tile_status_ico,  objects.m_tile_status_sym,  R_UI_ICON_STATUS_24 },
        { objects.m_tile_user_ico,    objects.m_tile_user_sym,    R_UI_ICON_USER_24 }
    };
    uint32_t i;

    for (i = 0U; i < (uint32_t) (sizeof(home_btns) / sizeof(home_btns[0])); i++)
    {
        ui_set_hidden(home_btns[i].glyph, true);
        (void) ui_overlay_icon(home_btns[i].btn, R_UI_ICON_HOME_16, 1, 1);
    }

    for (i = 0U; i < (uint32_t) (sizeof(tile_icos) / sizeof(tile_icos[0])); i++)
    {
        ui_set_hidden(tile_icos[i].sym, true);
        (void) ui_overlay_icon(tile_icos[i].ico, tile_icos[i].icon, 1, 1);
    }
}

static bool ui_touch_point(lv_point_t * p)
{
    lv_indev_t * act = lv_indev_get_act();

    if ((NULL == act) || (NULL == p))
    {
        return false;
    }

    lv_indev_get_point(act, p);
    return true;
}

/* Map a touch point to 0..(divisions-1) across the horizontal extent of an object. */
static bool ui_point_frac(lv_obj_t * obj, lv_point_t const * p, uint32_t divisions, uint32_t * out)
{
    lv_area_t area;
    int32_t   rel;
    int32_t   w;
    uint32_t  idx;

    if ((NULL == obj) || (NULL == p) || (NULL == out) || (0U == divisions))
    {
        return false;
    }

    lv_obj_get_coords(obj, &area);
    w   = (int32_t) lv_area_get_width(&area);
    rel = (int32_t) p->x - (int32_t) area.x1;
    if (w <= 0)
    {
        return false;
    }
    if (rel < 0)
    {
        rel = 0;
    }

    idx = ((uint32_t) rel * divisions) / (uint32_t) w;
    if (idx >= divisions)
    {
        idx = divisions - 1U;
    }
    *out = idx;
    return true;
}

/***********************************************************************************************************************
 * Private functions: string / value helpers
 **********************************************************************************************************************/

static void ui_copy(char * dst, size_t cap, char const * src)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == cap))
    {
        return;
    }

    if (NULL != src)
    {
        while (((i + 1U) < cap) && ('\0' != src[i]))
        {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static void ui_upper(char * dst, size_t cap, char const * src)
{
    size_t i = 0U;

    if ((NULL == dst) || (0U == cap))
    {
        return;
    }

    if (NULL != src)
    {
        while (((i + 1U) < cap) && ('\0' != src[i]))
        {
            char const c = src[i];

            dst[i] = ((c >= 'a') && (c <= 'z')) ? (char) ((c - 'a') + 'A') : c;
            i++;
        }
    }
    dst[i] = '\0';
}

static uint8_t ui_days_in_month(uint16_t year, uint8_t month)
{
    static uint8_t const dim[12] =
    {
        31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U
    };
    uint8_t d;

    if ((month < 1U) || (month > 12U))
    {
        return 31U;
    }

    d = dim[month - 1U];
    if ((2U == month) && (((0U == (year % 4U)) && (0U != (year % 100U))) || (0U == (year % 400U))))
    {
        d = 29U;
    }
    return d;
}

static void ui_uptime_text(char * buf, size_t cap, uint32_t uptime_s)
{
    uint32_t const d = uptime_s / 86400U;
    uint32_t const h = (uptime_s % 86400U) / 3600U;
    uint32_t const m = (uptime_s % 3600U) / 60U;

    (void) snprintf(buf, cap, "%ud %02uh %02um", (unsigned int) d, (unsigned int) h, (unsigned int) m);
}

static uint32_t ui_rng_next(void)
{
    uint32_t x = s_rng_state;

    x ^= (x << 13U);
    x ^= (x >> 17U);
    x ^= (x << 5U);
    s_rng_state = x;
    return x;
}

static void ui_qr_new_pin(void)
{
    uint32_t const r = ui_rng_next();

    s_qr_pin      = 1000U + (r % 9000U);
    s_qr_deadline = lv_tick_get() + UI_QR_PIN_LIFETIME_MS;
}

static uint32_t ui_relay_on_count(r_app_snapshot_t const * s)
{
    uint32_t i;
    uint32_t count = 0U;

    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        if (0U != (s->relay_mask & (uint8_t) (1U << i)))
        {
            count++;
        }
    }
    return count;
}

static r_ai_state_t ui_ai_aggregate(r_app_snapshot_t const * s)
{
    uint32_t i;
    uint32_t n = (uint32_t) s->ai_count;
    bool     connected  = false;
    bool     offline    = false;
    bool     connecting = false;

    if (n > R_APP_MAX_AI_MODULES)
    {
        n = R_APP_MAX_AI_MODULES;
    }

    for (i = 0U; i < n; i++)
    {
        switch (s->ai[i].state)
        {
            case AI_CONNECTED:
            {
                connected = true;
                break;
            }

            case AI_OFFLINE:
            {
                offline = true;
                break;
            }

            case AI_CONNECTING:
            {
                connecting = true;
                break;
            }

            case AI_NOT_CONFIGURED:
            default:
            {
                break;
            }
        }
    }

    if (connected)
    {
        return AI_CONNECTED;
    }
    if (offline)
    {
        return AI_OFFLINE;
    }
    if (connecting)
    {
        return AI_CONNECTING;
    }
    return AI_NOT_CONFIGURED;
}

static char const * ui_ai_state_text(r_ai_state_t state)
{
    switch (state)
    {
        case AI_CONNECTED: return "Connected";
        case AI_CONNECTING: return "Connecting...";
        case AI_OFFLINE: return "Disconnected";
        case AI_NOT_CONFIGURED:
        default: return "Not configured";
    }
}

static char const * ui_ai_state_badge(r_ai_state_t state)
{
    switch (state)
    {
        case AI_CONNECTED: return "CONNECTED";
        case AI_CONNECTING: return "CONNECTING...";
        case AI_OFFLINE: return "DISCONNECTED";
        case AI_NOT_CONFIGURED:
        default: return "NOT CONFIGURED";
    }
}

static char const * ui_net_state_badge(r_net_state_t state)
{
    switch (state)
    {
        case NET_CONNECTED: return "CONNECTED";
        case NET_CONNECTING: return "CONNECTING...";
        case NET_DISCONNECTED: return "DISCONNECTED";
        case NET_NOT_CONFIGURED:
        default: return "NOT CONFIGURED";
    }
}

static uint32_t ui_ai_state_color(r_ai_state_t state)
{
    switch (state)
    {
        case AI_CONNECTED: return UI_COLOR_GREEN;
        case AI_CONNECTING: return UI_COLOR_AMBER;
        case AI_OFFLINE: return UI_COLOR_RED;
        case AI_NOT_CONFIGURED:
        default: return UI_COLOR_GRAY;
    }
}

static uint32_t ui_net_state_color(r_net_state_t state)
{
    switch (state)
    {
        case NET_CONNECTED: return UI_COLOR_GREEN;
        case NET_CONNECTING: return UI_COLOR_AMBER;
        case NET_DISCONNECTED: return UI_COLOR_RED;
        case NET_NOT_CONFIGURED:
        default: return UI_COLOR_DIM;
    }
}

static char const * ui_pgm_state_text(r_pgm_state_t state)
{
    switch (state)
    {
        case PGM_READY: return "READY";
        case PGM_RUNNING: return "RUNNING";
        case PGM_STOPPED: return "STOPPED";
        case PGM_DISABLED: return "DISABLED";
        case PGM_ERROR: return "ERROR";
        case PGM_UNCONFIGURED:
        default: return "NOT CONFIGURED";
    }
}

static uint32_t ui_pgm_state_color(r_pgm_state_t state)
{
    switch (state)
    {
        case PGM_RUNNING: return UI_COLOR_GREEN;
        case PGM_READY: return UI_COLOR_WHITE;
        case PGM_STOPPED: return UI_COLOR_AMBER;
        case PGM_DISABLED: return UI_COLOR_GRAY;
        case PGM_ERROR: return UI_COLOR_RED;
        case PGM_UNCONFIGURED:
        default: return UI_COLOR_GRAY;
    }
}

static r_program_info_t const * ui_find_program(r_app_snapshot_t const * s, r_pgm_state_t want)
{
    uint32_t i;
    uint32_t n = (uint32_t) s->prog_count;

    if (n > R_APP_MAX_PROGRAMS)
    {
        n = R_APP_MAX_PROGRAMS;
    }

    for (i = 0U; i < n; i++)
    {
        if (s->prog[i].state == want)
        {
            return &s->prog[i];
        }
    }
    return NULL;
}

/* Priority for the Home summary: RUNNING > ERROR > STOPPED > READY > DISABLED. */
static r_program_info_t const * ui_pick_program(r_app_snapshot_t const * s)
{
    static r_pgm_state_t const order[] =
    {
        PGM_RUNNING, PGM_ERROR, PGM_STOPPED, PGM_READY, PGM_DISABLED
    };
    uint32_t i;

    for (i = 0U; i < (uint32_t) (sizeof(order) / sizeof(order[0])); i++)
    {
        r_program_info_t const * prog = ui_find_program(s, order[i]);

        if (NULL != prog)
        {
            return prog;
        }
    }
    return NULL;
}

static uint32_t ui_diag_pages(r_app_snapshot_t const * s)
{
    uint32_t const pages = (((uint32_t) s->error_count) + 2U) / 3U;

    return (pages > 0U) ? pages : 1U;
}

/* A focusable list row: blue border + darker blue fill when selected, idle card colours otherwise. */
static void ui_row_select(lv_obj_t * row, bool selected)
{
    ui_set_bg_color(row, selected ? UI_COLOR_SEL_BG : UI_COLOR_CARD_BG);
    ui_set_border_color(row, selected ? UI_COLOR_HINT : UI_COLOR_CARD_BORDER);
}

/* Footer hint label of the active screen: shows the runtime toast for 2 s, then the screen's default hint. */
static void ui_bind_hint(enum ScreensEnum scr, lv_obj_t * hint, r_app_snapshot_t const * s, char const * def)
{
    if ((s_screen == scr) && (s->toast_ms > 0U) && ('\0' != s->toast[0]))
    {
        ui_set_text(hint, s->toast);
        ui_set_text_color(hint, UI_COLOR_TOAST);
    }
    else
    {
        ui_set_text(hint, def);
        ui_set_text_color(hint, UI_COLOR_HINT);
    }
}

static void ui_sb_set(enum ScreensEnum screen,
                      lv_obj_t * relay_cnt,
                      lv_obj_t * wifi,
                      lv_obj_t * ai_led,
                      lv_obj_t * clock)
{
    uint32_t const index = (uint32_t) screen - 1U;

    if (index >= UI_SCREEN_COUNT)
    {
        return;
    }

    s_sb[index].relay_cnt = relay_cnt;
    s_sb[index].wifi      = wifi;
    s_sb[index].ai_led    = ai_led;
    s_sb[index].clock     = clock;
}

/***********************************************************************************************************************
 * Private functions: refresh - global / main menu / home
 **********************************************************************************************************************/

static void ui_statusbar_set(lv_obj_t * relay_cnt,
                             lv_obj_t * wifi,
                             lv_obj_t * ai_led,
                             lv_obj_t * clock,
                             char const * relay_text,
                             char const * clock_text,
                             uint32_t wifi_color,
                             uint32_t ai_color)
{
    ui_set_text(relay_cnt, relay_text);
    ui_set_text(clock, clock_text);
    ui_set_text_color(wifi, wifi_color);
    ui_set_bg_color(ai_led, ai_color);
}

/* Refresh only the visible screen's status bar: inactive EEZ screens are not touched, so LVGL never
 * invalidates hidden widgets and all redraws stay partial (dirty-region) to the current page. */
static void ui_refresh_statusbars(r_app_snapshot_t const * s)
{
    char     relay_text[12];
    char     clock_text[8];
    uint32_t wifi_color;
    uint32_t ai_color;

    (void) snprintf(relay_text, sizeof(relay_text), "R %u/8", (unsigned int) ui_relay_on_count(s));

    if (s->rtc_valid)
    {
        (void) snprintf(clock_text, sizeof(clock_text), "%02u:%02u", (unsigned int) s->hour, (unsigned int) s->minute);
    }
    else
    {
        (void) snprintf(clock_text, sizeof(clock_text), "%s", "--:--");
    }

    wifi_color = ui_net_state_color(s->wifi_state);
    ai_color   = ui_ai_state_color(ui_ai_aggregate(s));

    if (s_rd_active)
    {
        ui_statusbar_set(s_rd_relay_cnt, s_rd_wifi, s_rd_ai_led, s_rd_clock,
                         relay_text, clock_text, wifi_color, ai_color);
    }
    else if (s_ar_active)
    {
        ui_statusbar_set(s_ar_relay_cnt, s_ar_wifi, s_ar_ai_led, s_ar_clock,
                         relay_text, clock_text, wifi_color, ai_color);
    }
    else if (s_st_active)
    {
        ui_statusbar_set(s_st_relay_cnt, s_st_wifi, s_st_ai_led, s_st_clock,
                         relay_text, clock_text, wifi_color, ai_color);
    }
    else
    {
        uint32_t const idx = (((uint32_t) s_screen >= 1U) && ((uint32_t) s_screen <= UI_SCREEN_COUNT)) ?
                             ((uint32_t) s_screen - 1U) : 0U;

        ui_statusbar_set(s_sb[idx].relay_cnt, s_sb[idx].wifi, s_sb[idx].ai_led, s_sb[idx].clock,
                         relay_text, clock_text, wifi_color, ai_color);
    }
}

static void ui_refresh_main_menu(r_app_snapshot_t const * s)
{
    char        footer[48];
    char const * state_word;
    uint32_t    footer_color;
    lv_obj_t *  tiles[6];
    uint32_t    i;

    switch (s->sys_state)
    {
        case SYS_WARNING:
        {
            state_word   = "Warning";
            footer_color = UI_COLOR_RED;
            break;
        }

        case SYS_ERROR:
        {
            state_word   = "Error";
            footer_color = UI_COLOR_RED;
            break;
        }

        case SYS_READY:
        default:
        {
            state_word   = "Ready";
            footer_color = UI_COLOR_FOOTER;
            break;
        }
    }

    /* "SAR-000128 • Ready" (UTF-8 bullet, same glyph as the EEZ sample text). */
    (void) snprintf(footer, sizeof(footer), "%s \xE2\x80\xA2 %s", s->device_name, state_word);
    ui_set_text(objects.m_soft, footer);
    ui_set_text_color(objects.m_soft, footer_color);

    tiles[0] = objects.m_tile_home;
    tiles[1] = objects.m_tile_program;
    tiles[2] = objects.m_tile_ai;
    tiles[3] = objects.m_tile_relay;
    tiles[4] = objects.m_tile_status;
    tiles[5] = objects.m_tile_user;

    for (i = 0U; i < 6U; i++)
    {
        bool const focus = s_hw_focus && (i == (uint32_t) s_menu_sel);

        ui_set_bg_color(tiles[i], focus ? UI_COLOR_SEL_BG : UI_COLOR_TILE_BG);
        ui_set_border_color(tiles[i], focus ? UI_COLOR_HINT : UI_COLOR_CARD_BORDER);
    }

    ui_bind_hint(SCREEN_ID_MAIN_MENU, objects.m_hint, s, "Select a function");
}

static void ui_refresh_home(r_app_snapshot_t const * s)
{
    char const * title;
    char const * badge;
    uint32_t     badge_color;
    char         text[64];
    r_ai_state_t ai_state;
    r_program_info_t const * prog;

    if ((uint32_t) s_sel > 4U)
    {
        s_sel = 4U;
    }

    switch (s->sys_state)
    {
        case SYS_WARNING:
        {
            title       = "SYSTEM WARNING";
            badge       = "WARNING";
            badge_color = UI_COLOR_RED;
            break;
        }

        case SYS_ERROR:
        {
            title       = "SYSTEM ERROR";
            badge       = "ERROR";
            badge_color = UI_COLOR_RED;
            break;
        }

        case SYS_READY:
        default:
        {
            title       = "SYSTEM READY";
            badge       = "READY";
            badge_color = UI_COLOR_GREEN;
            break;
        }
    }

    ui_set_text(objects.home_ptitle, title);
    ui_set_text_color(objects.home_ptitle, (SYS_READY == s->sys_state) ? UI_COLOR_TITLE : UI_COLOR_RED);
    ui_set_text(objects.home_pbadge, badge);
    ui_set_text_color(objects.home_pbadge, badge_color);

    /* Row 0: Program. */
    prog = ui_pick_program(s);
    if (NULL == prog)
    {
        ui_set_text(objects.home_v0, "No program configured");
        ui_set_text_color(objects.home_v0, UI_COLOR_SLATE);
    }
    else
    {
        (void) snprintf(text, sizeof(text), "%s \xE2\x80\xA2 %s", prog->name, ui_pgm_state_text(prog->state));
        ui_set_text(objects.home_v0, text);
        ui_set_text_color(objects.home_v0, ui_pgm_state_color(prog->state));
    }

    /* Row 1: AI Module. */
    ai_state = ui_ai_aggregate(s);
    ui_set_text(objects.home_v1, ui_ai_state_text(ai_state));
    ui_set_text_color(objects.home_v1, ui_ai_state_color(ai_state));

    /* Row 2: Active Relays. */
    (void) snprintf(text, sizeof(text), "%u/8 ON", (unsigned int) ui_relay_on_count(s));
    ui_set_text(objects.home_v2, text);
    ui_set_text_color(objects.home_v2, UI_COLOR_WHITE);

    /* Row 3: Network. */
    switch (s->wifi_state)
    {
        case NET_CONNECTED:
        {
            ui_set_text(objects.home_v3, "Wi-Fi Connected");
            ui_set_text_color(objects.home_v3, UI_COLOR_GREEN);
            break;
        }

        case NET_CONNECTING:
        {
            ui_set_text(objects.home_v3, "Connecting...");
            ui_set_text_color(objects.home_v3, UI_COLOR_AMBER);
            break;
        }

        case NET_DISCONNECTED:
        {
            ui_set_text(objects.home_v3, "Wi-Fi Disconnected");
            ui_set_text_color(objects.home_v3, UI_COLOR_RED);
            break;
        }

        case NET_NOT_CONFIGURED:
        default:
        {
            ui_set_text(objects.home_v3, "Wi-Fi not configured");
            ui_set_text_color(objects.home_v3, UI_COLOR_GRAY);
            break;
        }
    }

    /* Row 4: Last Event. */
    if ('\0' != s->last_event[0])
    {
        if ('\0' != s->last_event_time[0])
        {
            (void) snprintf(text, sizeof(text), "%s %s", s->last_event, s->last_event_time);
        }
        else
        {
            (void) snprintf(text, sizeof(text), "%s", s->last_event);
        }

        ui_set_text(objects.home_v4, text);
        ui_set_text_color(objects.home_v4, UI_COLOR_WHITE);
    }
    else
    {
        ui_set_text(objects.home_v4, "No events yet");
        ui_set_text_color(objects.home_v4, UI_COLOR_SLATE);
    }

    /* Hardware-key cursor marker on the selected Home shortcut row (value colors stay untouched). */
    if (s_hw_focus)
    {
        lv_obj_t * row = objects.home_v0;

        switch ((uint32_t) s_sel)
        {
            case 0U:
                row = objects.home_v0;
                break;
            case 1U:
                row = objects.home_v1;
                break;
            case 2U:
                row = objects.home_v2;
                break;
            case 3U:
                row = objects.home_v3;
                break;
            default:
                row = objects.home_v4;
                break;
        }
        (void) snprintf(text, sizeof(text), "> %s", lv_label_get_text(row));
        ui_set_text(row, text);
    }

    ui_bind_hint(SCREEN_ID_HOME, objects.home_hint, s,
                 s_hw_focus ? "Open " UI_GLYPH_RIGHT : "Menu " UI_GLYPH_RIGHT);
}

/***********************************************************************************************************************
 * Private functions: refresh - programs and AI modules
 **********************************************************************************************************************/

static void ui_programs_rows(lv_obj_t * rows[4], lv_obj_t * la[4], lv_obj_t * lb[4])
{
    rows[0] = objects.programs_item0; la[0] = objects.programs_item0_a; lb[0] = objects.programs_item0_b;
    rows[1] = objects.programs_item1; la[1] = objects.programs_item1_a; lb[1] = objects.programs_item1_b;
    rows[2] = objects.programs_item2; la[2] = objects.programs_item2_a; lb[2] = objects.programs_item2_b;
    rows[3] = objects.programs_item3; la[3] = objects.programs_item3_a; lb[3] = objects.programs_item3_b;
}

/* Programs list window: the EEZ screen shows 4 rows, the cursor (s_sel) is absolute over all programs
 * (up to R_APP_MAX_PROGRAMS). The visible window always follows the cursor so the hardware keys can reach
 * every program, not only the first four. Used by the refresh and by the touch row handler. */
static uint32_t ui_prog_window(uint32_t total)
{
    uint32_t window;

    if (0U == total)
    {
        return 0U;
    }
    window = (((uint32_t) s_sel) / 4U) * 4U;
    if (window >= total)
    {
        window = (((total - 1U) / 4U) * 4U);
    }
    return window;
}

static void ui_refresh_programs(r_app_snapshot_t const * s)
{
    lv_obj_t * rows[4];
    lv_obj_t * la[4];
    lv_obj_t * lb[4];
    uint32_t   total = (uint32_t) s->prog_count;
    uint32_t   window;
    uint32_t   n;
    uint32_t   running = 0U;
    uint32_t   i;
    char       badge[12];

    ui_programs_rows(rows, la, lb);
    if (total > (uint32_t) R_APP_MAX_PROGRAMS)
    {
        total = (uint32_t) R_APP_MAX_PROGRAMS;
    }
    if ((total > 0U) && ((uint32_t) s_sel >= total))
    {
        s_sel = (uint8_t) (total - 1U);
    }
    window = ui_prog_window(total);
    n      = ((total - window) > 4U) ? 4U : (total - window);

    for (i = 0U; i < total; i++)
    {
        if (PGM_RUNNING == s->prog[i].state)
        {
            running++;
        }
    }

    (void) snprintf(badge, sizeof(badge), "%u/%u%s", (unsigned int) running, (unsigned int) total,
                    s->dirty_program ? " *" : "");
    ui_set_text(objects.programs_pbadge, badge);
    ui_set_text_color(objects.programs_pbadge, s->dirty_program ? UI_COLOR_AMBER : UI_COLOR_SLATE);

    if (0U == n)
    {
        ui_set_hidden(rows[0], false);
        ui_row_select(rows[0], false);
        ui_set_text(la[0], "No program configured");
        ui_set_text_color(la[0], UI_COLOR_SLATE);
        ui_set_text(lb[0], "");
        for (i = 1U; i < 4U; i++)
        {
            ui_set_hidden(rows[i], true);
        }
    }
    else
    {
        for (i = 0U; i < 4U; i++)
        {
            uint32_t const idx = window + i;

            if (i < n)
            {
                ui_set_hidden(rows[i], false);
                ui_row_select(rows[i], (idx == (uint32_t) s_sel));
                ui_set_text(la[i], s->prog[idx].name);
                ui_set_text_color(la[i], UI_COLOR_WHITE);
                ui_set_text(lb[i], ui_pgm_state_text(s->prog[idx].state));
                ui_set_text_color(lb[i], ui_pgm_state_color(s->prog[idx].state));
            }
            else
            {
                ui_set_hidden(rows[i], true);
            }
        }
    }

    ui_bind_hint(SCREEN_ID_PROGRAMS, objects.programs_hint, s, "Details " UI_GLYPH_RIGHT);
}

static void ui_refresh_program_detail(r_app_snapshot_t const * s)
{
    uint32_t n = (uint32_t) s->prog_count;
    uint32_t idx = (uint32_t) s->prog_selected;
    r_program_info_t const * prog;
    r_ai_state_t ai_state;
    char         up[24];
    char         relays[48];
    char         buff[64];
    size_t       pos = 0U;
    uint32_t     i;

    if (n > R_APP_MAX_PROGRAMS)
    {
        n = R_APP_MAX_PROGRAMS;
    }

    if (0U == n)
    {
        ui_set_text(objects.program_detail_ptitle, "NO PROGRAM");
        ui_set_text_color(objects.program_detail_ptitle, UI_COLOR_SLATE);
        ui_set_text(objects.program_detail_pbadge, "--");
        ui_set_text_color(objects.program_detail_pbadge, UI_COLOR_GRAY);
        ui_set_text(objects.program_detail_v0, "No program configured");
        ui_set_text_color(objects.program_detail_v0, UI_COLOR_SLATE);
        ui_set_text(objects.program_detail_v1, "--");
        ui_set_text_color(objects.program_detail_v1, UI_COLOR_SLATE);
        ui_set_text(objects.program_detail_v2, "--");
        ui_set_text_color(objects.program_detail_v2, UI_COLOR_SLATE);
        ui_set_text(objects.program_detail_k3, "Last Run");
        ui_set_text(objects.program_detail_v3, "--");
        ui_set_text_color(objects.program_detail_v3, UI_COLOR_SLATE);
        ui_bind_hint(SCREEN_ID_PROGRAM_DETAIL, objects.program_detail_hint, s, "Details " UI_GLYPH_RIGHT);
        return;
    }

    if (idx >= n)
    {
        idx = 0U;
    }
    prog = &s->prog[idx];

    ui_upper(up, sizeof(up), prog->name);
    ui_set_text(objects.program_detail_ptitle, up);
    ui_set_text_color(objects.program_detail_ptitle, UI_COLOR_WHITE);
    (void) snprintf(buff, sizeof(buff), "%s%s", ui_pgm_state_text(prog->state),
                    s->dirty_program ? " *" : "");
    ui_set_text(objects.program_detail_pbadge, buff);
    ui_set_text_color(objects.program_detail_pbadge,
                      s->dirty_program ? UI_COLOR_AMBER : ui_pgm_state_color(prog->state));

    /* Schedule. */
    ui_set_text(objects.program_detail_v0, prog->schedule_text);
    ui_set_text_color(objects.program_detail_v0, UI_COLOR_WHITE);

    /* AI dependency. */
    if (!prog->uses_ai)
    {
        ui_set_text(objects.program_detail_v1, "Not used");
        ui_set_text_color(objects.program_detail_v1, UI_COLOR_SLATE);
    }
    else
    {
        ai_state = ui_ai_aggregate(s);
        if (AI_CONNECTED == ai_state)
        {
            ui_set_text(objects.program_detail_v1, "Connected");
        }
        else if (AI_CONNECTING == ai_state)
        {
            ui_set_text(objects.program_detail_v1, "Connecting...");
        }
        else if (AI_OFFLINE == ai_state)
        {
            ui_set_text(objects.program_detail_v1, "Offline");
        }
        else
        {
            ui_set_text(objects.program_detail_v1, "Not configured");
        }
        ui_set_text_color(objects.program_detail_v1, ui_ai_state_color(ai_state));
    }

    /* Rules / relays. */
    relays[0] = '\0';
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        if (0U != (prog->relay_mask & (uint8_t) (1U << i)))
        {
            int const w = snprintf(&relays[pos], sizeof(relays) - pos, "%sR%u", (0U == pos) ? "" : ", ",
                                   (unsigned int) (i + 1U));

            if (w > 0)
            {
                pos += (size_t) w;
                if (pos >= sizeof(relays))
                {
                    pos = sizeof(relays) - 1U;
                    break;
                }
            }
        }
    }
    (void) snprintf(buff, sizeof(buff), "%u rules \xE2\x80\xA2 %s",
                    (unsigned int) prog->rule_count,
                    ('\0' != relays[0]) ? relays : "No relays");
    ui_set_text(objects.program_detail_v2, buff);
    ui_set_text_color(objects.program_detail_v2, UI_COLOR_WHITE);

    /* Last run or stop reason. */
    if ((PGM_STOPPED == prog->state) && ('\0' != prog->reason[0]))
    {
        ui_set_text(objects.program_detail_k3, "Stop Reason");
        ui_set_text(objects.program_detail_v3, prog->reason);
        ui_set_text_color(objects.program_detail_v3, UI_COLOR_AMBER);
    }
    else
    {
        ui_set_text(objects.program_detail_k3, "Last Run");
        ui_set_text(objects.program_detail_v3, ('\0' != prog->last_run_text[0]) ? prog->last_run_text : "Never");
        ui_set_text_color(objects.program_detail_v3, UI_COLOR_WHITE);
    }

    ui_bind_hint(SCREEN_ID_PROGRAM_DETAIL, objects.program_detail_hint, s, "Actions " UI_GLYPH_RIGHT);
}

static void ui_refresh_program_actions(r_app_snapshot_t const * s)
{
    lv_obj_t * rows[3];
    lv_obj_t * la[3];
    lv_obj_t * lb[3];
    r_program_info_t const * prog = NULL;
    bool valid = false;
    bool running = false;
    bool enabled = false;
    uint32_t sel = (s_sel < 3U) ? (uint32_t) s_sel : 0U;
    uint32_t i;
    char up[24];
    char const * active = "Enable / Disable Program";

    rows[0] = objects.program_actions_item0; la[0] = objects.program_actions_item0_a; lb[0] = objects.program_actions_item0_b;
    rows[1] = objects.program_actions_item1; la[1] = objects.program_actions_item1_a; lb[1] = objects.program_actions_item1_b;
    rows[2] = objects.program_actions_item2; la[2] = objects.program_actions_item2_a; lb[2] = objects.program_actions_item2_b;

    if ((0U < s->prog_count) && (s->prog_selected < s->prog_count))
    {
        prog    = &s->prog[s->prog_selected];
        valid   = true;
        running = (PGM_RUNNING == prog->state);
        enabled = prog->enabled;
    }

    if (valid)
    {
        ui_upper(up, sizeof(up), prog->name);
    }
    else
    {
        ui_copy(up, sizeof(up), "--");
    }
    ui_set_text(objects.program_actions_pbadge, up);
    ui_set_text_color(objects.program_actions_pbadge, valid ? UI_COLOR_WHITE : UI_COLOR_GRAY);

    for (i = 0U; i < 3U; i++)
    {
        ui_row_select(rows[i], (i == sel));
        ui_set_text_color(la[i], UI_COLOR_WHITE);
    }

    ui_set_text(la[0], "Start / Resume Program");
    if (valid && running)
    {
        ui_set_text(lb[0], "ACTIVE");
        ui_set_text_color(lb[0], UI_COLOR_SLATE);
    }
    else if (valid && enabled)
    {
        ui_set_text(lb[0], "OK");
        ui_set_text_color(lb[0], UI_COLOR_GREEN);
    }
    else
    {
        ui_set_text(lb[0], "--");
        ui_set_text_color(lb[0], UI_COLOR_DIM);
    }

    ui_set_text(la[1], "Stop Program");
    if (running)
    {
        ui_set_text(lb[1], "OK");
        ui_set_text_color(lb[1], UI_COLOR_AMBER);
    }
    else
    {
        ui_set_text(lb[1], "--");
        ui_set_text_color(lb[1], UI_COLOR_DIM);
    }

    if (valid)
    {
        active = enabled ? "Disable Program" : "Enable Program";
    }
    ui_set_text(la[2], active);
    ui_set_text(lb[2], "OK");
    ui_set_text_color(lb[2], UI_COLOR_WHITE);

    ui_bind_hint(SCREEN_ID_PROGRAM_ACTIONS, objects.program_actions_hint, s, "OK: Run");
}

static void ui_refresh_ai_modules(r_app_snapshot_t const * s)
{
    uint32_t n = (uint32_t) s->ai_count;
    uint32_t connected = 0U;
    uint32_t i;
    char     buff[56];
    char     badge[12];
    r_ai_info_t const * ai;

    if (n > R_APP_MAX_AI_MODULES)
    {
        n = R_APP_MAX_AI_MODULES;
    }
    for (i = 0U; i < n; i++)
    {
        if (AI_CONNECTED == s->ai[i].state)
        {
            connected++;
        }
    }
    (void) snprintf(badge, sizeof(badge), "%u/%u", (unsigned int) connected, (unsigned int) n);
    ui_set_text(objects.ai_modules_pbadge, badge);
    ui_set_text_color(objects.ai_modules_pbadge, UI_COLOR_SLATE);

    ui_set_hidden(objects.ai_modules_item0, false);
    ui_row_select(objects.ai_modules_item0, (0U == (uint32_t) s_sel));

    if (0U == n)
    {
        ui_set_text(objects.ai_modules_item0_a, "No AI module configured");
        ui_set_text_color(objects.ai_modules_item0_a, UI_COLOR_SLATE);
        ui_set_text(objects.ai_modules_item0_b, "");
    }
    else
    {
        ai = &s->ai[0];
        (void) snprintf(buff, sizeof(buff), "%s (%s)", ai->name, ai->module);
        ui_set_text(objects.ai_modules_item0_a, buff);
        ui_set_text_color(objects.ai_modules_item0_a, UI_COLOR_WHITE);
        ui_set_text(objects.ai_modules_item0_b, ui_ai_state_badge(ai->state));
        ui_set_text_color(objects.ai_modules_item0_b, ui_ai_state_color(ai->state));
    }

    ui_bind_hint(SCREEN_ID_AI_MODULES, objects.ai_modules_hint, s, "Details " UI_GLYPH_RIGHT);
}

static void ui_on_pid_btn(lv_event_t * e)
{
    uint32_t const        act = ui_event_arg(e);
    r_app_snapshot_t const * s;
    r_pid_rule_t const *     r;
    uint8_t const          sel = (s_pid_sel < R_APP_MAX_PID_RULES) ? s_pid_sel : 0U;
    int32_t                v;

    s = R_APP_Runtime_GetSnapshot();
    if (NULL == s)
    {
        return;
    }
    r = &s->pid_rule[sel];

    switch (act)
    {
        case 0U: /* EN toggle */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_ENABLED, r->enabled ? 0U : 1U));
            break;
        case 1U: /* AUTO */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_AUTOTUNE, (uint32_t) sel);
            break;
        case 2U: /* SP- */
            v = r->setpoint - 100;
            if (v < 0)
            {
                v = 0;
            }
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_SETPOINT, (uint32_t) v));
            break;
        case 3U: /* SP+ */
            v = r->setpoint + 100;
            if (v > 4000)
            {
                v = 4000;
            }
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_SETPOINT, (uint32_t) v));
            break;
        case 4U: /* MODE cycle P -> PI -> PID */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_MODE,
                                                          (uint32_t) (((uint32_t) r->mode + 1U) % 3U)));
            break;
        case 5U: /* REV toggle */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_REVERSE, r->reverse ? 0U : 1U));
            break;
        case 6U: /* RULE select toggle */
            s_pid_sel = (uint8_t) (((uint32_t) sel + 1U) % (uint32_t) R_APP_MAX_PID_RULES);
            break;
        case 7U: /* selected field down */
        case 8U: /* selected field up */
        {
            bool const    up       = (8U == act);
            float         gv       = 0.0f;
            uint32_t      gfield   = 0U;
            bool          is_gain  = true;
            union { float f; uint32_t u; } uv;

            switch (s_pid_field)
            {
                case 0U: /* KP */
                    gv = r->kp + (up ? 0.25f : -0.25f);
                    if (gv < 0.0f) { gv = 0.0f; }
                    if (gv > 100.0f) { gv = 100.0f; }
                    gfield = 0U;
                    break;
                case 1U: /* TI */
                    gv = r->ti_ms + (up ? 100.0f : -100.0f);
                    if (gv < 0.0f) { gv = 0.0f; }
                    if (gv > 600000.0f) { gv = 600000.0f; }
                    gfield = 1U;
                    break;
                case 2U: /* TD */
                    gv = r->td_ms + (up ? 10.0f : -10.0f);
                    if (gv < 0.0f) { gv = 0.0f; }
                    if (gv > 60000.0f) { gv = 60000.0f; }
                    gfield = 2U;
                    break;
                case 3U: /* HI */
                    v = r->relay_hi + (up ? 100 : -100);
                    if (v < 0) { v = 0; }
                    if (v > 4000) { v = 4000; }
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                                     R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_RELAY_HI, (uint32_t) v));
                    is_gain = false;
                    break;
                case 4U: /* LO */
                    v = r->relay_lo + (up ? 100 : -100);
                    if (v < 0) { v = 0; }
                    if (v > 4000) { v = 4000; }
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                                     R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_RELAY_LO, (uint32_t) v));
                    is_gain = false;
                    break;
                case 6U: /* SAMPLE_MS */
                    v = (int32_t) r->sample_ms + (up ? 10 : -10);
                    if (v < 10) { v = 10; }
                    if (v > 10000) { v = 10000; }
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                                     R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_SAMPLE_MS, (uint32_t) v));
                    is_gain = false;
                    break;
                case 7U: /* PERIOD_MS */
                    v = (int32_t) r->period_ms + (up ? 100 : -100);
                    if (v < 0) { v = 0; }
                    if (v > 600000) { v = 600000; }
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                                     R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_PERIOD_MS, (uint32_t) v));
                    is_gain = false;
                    break;
                default: /* MOUT */
                    v = r->manual_output + (up ? 100 : -100);
                    if (v < 0) { v = 0; }
                    if (v > 4000) { v = 4000; }
                    (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                                     R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_MANUAL_OUTPUT, (uint32_t) v));
                    is_gain = false;
                    break;
            }
            if (is_gain)
            {
                uv.f = gv;
                (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_GAIN_SELECT,
                                                 (uint32_t) sel | (gfield << 8U));
                (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_GAIN_VALUE, uv.u);
            }
            break;
        }
        case 9U: /* FIELD cycle KP -> TI -> TD -> HI -> LO -> MOUT */
            s_pid_field = (uint8_t) (((uint32_t) s_pid_field + 1U) % 8U);
            break;
        case 10U: /* RELAY cycle */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_RELAY,
                                                          (uint32_t) (((uint32_t) r->relay + 1U) % (uint32_t) R_APP_RELAY_COUNT)));
            break;
        case 11U: /* OUT cycle DUTY -> HYST -> MANUAL */
        {
            uint32_t const cur = r->manual ? 2U : (uint32_t) r->out_mode;
            uint32_t const nxt = (cur + 1U) % 3U;

            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_MANUAL, (2U == nxt) ? 1U : 0U));
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_PID_SET,
                                             R_APP_PID_PACK(sel, (uint32_t) R_APP_PID_FIELD_OUT_MODE, (1U == nxt) ? 1U : 0U));
            break;
        }
        default:
            break;
    }
    R_UI_Adapter_Refresh();
}

static lv_obj_t * ui_pid_make_button(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, char const * text, uint32_t act)
{
    lv_obj_t * btn = lv_btn_create(parent);
    lv_obj_t * lbl = lv_label_create(btn);

    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, 46, 16);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(lbl, text);
    lv_obj_center(lbl);
    ui_bind_click(btn, ui_on_pid_btn, act);
    return lbl;
}

static void ui_pid_panel_create(void)
{
    lv_obj_t * panel;

    if ((NULL != s_pid_panel) || (NULL == objects.ai_detail))
    {
        return;
    }

    panel = lv_obj_create(objects.ai_detail);
    lv_obj_set_pos(panel, 8, 164);
    lv_obj_set_size(panel, 304, 50);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x131c2e), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(panel, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x2a3446), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(panel, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(panel, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    s_pid_status = lv_label_create(panel);
    lv_obj_set_pos(s_pid_status, 8, 2);
    lv_obj_set_size(s_pid_status, 288, 12);
    lv_label_set_long_mode(s_pid_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_color(s_pid_status, lv_color_hex(0xe2e8f0), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(s_pid_status, &lv_font_montserrat_10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(s_pid_status, "PID --");

    s_pid_btn_en   = ui_pid_make_button(panel, 6, 16, "EN", 0U);
    (void) ui_pid_make_button(panel, 55, 16, "AUTO", 1U);
    (void) ui_pid_make_button(panel, 104, 16, "SP-", 2U);
    (void) ui_pid_make_button(panel, 153, 16, "SP+", 3U);
    s_pid_btn_mode = ui_pid_make_button(panel, 202, 16, "PID", 4U);
    (void) ui_pid_make_button(panel, 251, 16, "REV", 5U);

    s_pid_btn_rule  = ui_pid_make_button(panel, 6, 34, "PID1", 6U);
    (void) ui_pid_make_button(panel, 55, 34, "G-", 7U);
    (void) ui_pid_make_button(panel, 104, 34, "G+", 8U);
    s_pid_btn_field = ui_pid_make_button(panel, 153, 34, "KP", 9U);
    s_pid_btn_relay = ui_pid_make_button(panel, 202, 34, "R1", 10U);
    s_pid_btn_out   = ui_pid_make_button(panel, 251, 34, "DUTY", 11U);

    s_pid_panel = panel;
}

static void ui_refresh_pid_panel(r_app_snapshot_t const * s)
{
    uint8_t const        sel = (s_pid_sel < R_APP_MAX_PID_RULES) ? s_pid_sel : 0U;
    r_pid_rule_t const * r   = &s->pid_rule[sel];
    char const *         mode_txt;
    char const *         state_txt;
    char const *         field_txt;
    char const *         out_txt;
    uint32_t             pv = 0U;
    char                 buff[72];
    char                 rbuf[16];

    if (NULL == s_pid_panel)
    {
        ui_pid_panel_create();
    }
    if (NULL == s_pid_panel)
    {
        return;
    }

    /* Phase 1 PV mirror: same source/clamp as the engine (AI product count, 0..4000). */
    if (0U < s->ai_count)
    {
        pv = s->ai[0].product_count;
        if (pv > 4000U)
        {
            pv = 4000U;
        }
    }

    mode_txt  = (0U == r->mode) ? "P" : ((1U == r->mode) ? "PI" : "PID");
    state_txt = r->manual ? "MAN" : (r->autotune ? "AUTO" : (r->enabled ? "ON" : "OFF"));
    {
        static char const * const field_names[8] = {"KP", "TI", "TD", "HI", "LO", "MOUT", "SAMP", "PER"};

        field_txt = field_names[(s_pid_field < 8U) ? s_pid_field : 0U];
    }
    out_txt   = r->manual ? "MAN" : ((1U == r->out_mode) ? "HYST" : "DUTY");
    (void) snprintf(buff, sizeof(buff), "PID%u %s %s PV %u SP %d OUT %d %s",
                    (unsigned int) (sel + 1U), r->enabled ? "EN" : "--", state_txt, (unsigned int) pv,
                    (int) r->setpoint, (int) (r->output + 0.5f), mode_txt);
    ui_set_text(s_pid_status, buff);
    ui_set_text(s_pid_btn_en, r->enabled ? "EN ON" : "EN OFF");
    ui_set_text(s_pid_btn_mode, mode_txt);
    ui_set_text(s_pid_btn_rule, (1U == sel) ? "PID2" : "PID1");
    ui_set_text(s_pid_btn_field, field_txt);
    (void) snprintf(rbuf, sizeof(rbuf), "R%u", (unsigned int) (r->relay + 1U));
    ui_set_text(s_pid_btn_relay, rbuf);
    ui_set_text(s_pid_btn_out, out_txt);
}

static void ui_refresh_ai_detail(r_app_snapshot_t const * s)
{
    uint32_t idx = (uint32_t) s->ai_selected;
    r_ai_info_t const * ai;
    char up[24];
    char buff[56];

    if (0U == s->ai_count)
    {
        ui_set_text(objects.ai_detail_ptitle, "NO AI MODULE");
        ui_set_text_color(objects.ai_detail_ptitle, UI_COLOR_SLATE);
        ui_set_text(objects.ai_detail_pbadge, "--");
        ui_set_text_color(objects.ai_detail_pbadge, UI_COLOR_GRAY);
        ui_set_text(objects.ai_detail_v0, "--");
        ui_set_text(objects.ai_detail_v1, "--");
        ui_set_text(objects.ai_detail_v2, "No AI module configured");
        ui_set_text(objects.ai_detail_v3, "--");
        ui_set_text_color(objects.ai_detail_v0, UI_COLOR_SLATE);
        ui_set_text_color(objects.ai_detail_v1, UI_COLOR_SLATE);
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_SLATE);
        ui_set_text_color(objects.ai_detail_v3, UI_COLOR_SLATE);
        ui_bind_hint(SCREEN_ID_AI_DETAIL, objects.ai_detail_hint, s, "Actions " UI_GLYPH_RIGHT);
        return;
    }

    if (idx >= (uint32_t) s->ai_count)
    {
        idx = 0U;
    }
    ai = &s->ai[idx];

    ui_upper(up, sizeof(up), ai->name);
    ui_set_text(objects.ai_detail_ptitle, up);
    ui_set_text_color(objects.ai_detail_ptitle, UI_COLOR_WHITE);
    ui_set_text(objects.ai_detail_pbadge, ai->enabled ? ui_ai_state_badge(ai->state) : "DISABLED");
    ui_set_text_color(objects.ai_detail_pbadge, ai->enabled ? ui_ai_state_color(ai->state) : UI_COLOR_GRAY);

    /* Hardware / port. */
    (void) snprintf(buff, sizeof(buff), "%s \xE2\x80\xA2 %s", ai->module, ai->iface);
    ui_set_text(objects.ai_detail_v0, buff);
    ui_set_text_color(objects.ai_detail_v0, UI_COLOR_WHITE);

    /* Function / AI model (+ cumulative product count for the counting algorithms). */
    ui_set_text(objects.ai_detail_k1, "Model (tap)");
    if (ai->product_count > 0U)
    {
        (void) snprintf(buff, sizeof(buff), "%s (%lu)", ai->function, (unsigned long) ai->product_count);
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "%s (0)", ai->function);
    }
    ui_set_text(objects.ai_detail_v1, buff);
    ui_set_text_color(objects.ai_detail_v1, UI_COLOR_WHITE);

    /* Last result. */
    if (!ai->enabled)
    {
        ui_set_text(objects.ai_detail_v2, "Disabled");
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_GRAY);
    }
    else if (AI_CONNECTED == ai->state)
    {
        if ('\0' != ai->last_result[0])
        {
            if ('\0' != ai->last_detect[0])
            {
                (void) snprintf(buff, sizeof(buff), "%s (%s)", ai->last_result, ai->last_detect);
            }
            else
            {
                (void) snprintf(buff, sizeof(buff), "%s", ai->last_result);
            }
        }
        else
        {
            (void) snprintf(buff, sizeof(buff), "No data yet");
        }
        ui_set_text(objects.ai_detail_v2, buff);
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_WHITE);
    }
    else if (AI_CONNECTING == ai->state)
    {
        ui_set_text(objects.ai_detail_v2, "Waiting for response...");
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_AMBER);
    }
    else if (AI_OFFLINE == ai->state)
    {
        ui_set_text(objects.ai_detail_v2, ('\0' != ai->error[0]) ? ai->error : "No response");
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_RED);
    }
    else
    {
        ui_set_text(objects.ai_detail_v2, "Not configured");
        ui_set_text_color(objects.ai_detail_v2, UI_COLOR_GRAY);
    }

    /* Action relay: first currently-matched AI rule, otherwise first enabled rule. */
    if (ai->enabled && (AI_CONNECTED == ai->state))
    {
        uint32_t r = R_APP_MAX_AI_RULES;
        bool     matched = false;
        uint32_t k;

        for (k = 0U; k < R_APP_MAX_AI_RULES; k++)
        {
            if (0U != (s->ai_rule_active_mask & (uint8_t) (1U << k)))
            {
                r = k;
                matched = true;
                break;
            }
        }
        if (R_APP_MAX_AI_RULES == r)
        {
            for (k = 0U; k < R_APP_MAX_AI_RULES; k++)
            {
                if (s->ai_rule[k].enabled)
                {
                    r = k;
                    break;
                }
            }
        }
        if (r < R_APP_MAX_AI_RULES)
        {
            uint8_t const ch = s->ai_rule[r].relay % R_APP_RELAY_COUNT;
            bool const    on = (0U != (s->relay_mask & (uint8_t) (1U << ch)));

            (void) snprintf(buff, sizeof(buff), "Rule %u: R%u %s",
                            (unsigned int) (r + 1U),
                            (unsigned int) (ch + 1U),
                            on ? "ON" : "OFF");
            ui_set_text(objects.ai_detail_v3, buff);
            ui_set_text_color(objects.ai_detail_v3, (matched || on) ? UI_COLOR_GREEN : UI_COLOR_SLATE);
        }
        else
        {
            ui_set_text(objects.ai_detail_v3, "--");
            ui_set_text_color(objects.ai_detail_v3, UI_COLOR_GRAY);
        }
    }
    else
    {
        ui_set_text(objects.ai_detail_v3, "--");
        ui_set_text_color(objects.ai_detail_v3, UI_COLOR_GRAY);
    }

    ui_bind_hint(SCREEN_ID_AI_DETAIL, objects.ai_detail_hint, s, "Actions " UI_GLYPH_RIGHT);
    ui_refresh_pid_panel(s);
}

/* First visible AI Actions row: the EEZ screen has 4 rows for 6 actions, so the window follows s_sel. */
static uint32_t ui_ai_actions_top(void)
{
    uint32_t const sel = (uint32_t) s_sel;
    uint32_t       top = 0U;

    if (sel >= 2U)
    {
        top = sel - 2U;
        if (top > 2U)
        {
            top = 2U;
        }
    }

    return top;
}

static void ui_refresh_ai_actions(r_app_snapshot_t const * s)
{
    static char const * const labels[6] =
    {
        "Test Recognition", "View AI-Relay Rules", "Reconnect Module", "", "Learn Object", "Forget Learned"
    };
    lv_obj_t * rows[4];
    lv_obj_t * la[4];
    lv_obj_t * lb[4];
    char       buff[16];
    uint32_t   sel = (s_sel < 6U) ? (uint32_t) s_sel : 0U;
    uint32_t   top = ui_ai_actions_top();
    uint32_t   i;
    uint32_t   ai = ((uint32_t) s->ai_selected < (uint32_t) s->ai_count) ? (uint32_t) s->ai_selected : 0U;
    bool       enabled = ((uint32_t) s->ai_count > ai) && s->ai[ai].enabled;

    rows[0] = objects.ai_actions_item0; la[0] = objects.ai_actions_item0_a; lb[0] = objects.ai_actions_item0_b;
    rows[1] = objects.ai_actions_item1; la[1] = objects.ai_actions_item1_a; lb[1] = objects.ai_actions_item1_b;
    rows[2] = objects.ai_actions_item2; la[2] = objects.ai_actions_item2_a; lb[2] = objects.ai_actions_item2_b;
    rows[3] = objects.ai_actions_item3; la[3] = objects.ai_actions_item3_a; lb[3] = objects.ai_actions_item3_b;

    for (i = 0U; i < 4U; i++)
    {
        uint32_t const act = top + i;

        ui_row_select(rows[i], (act == sel));
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_WHITE);
        ui_set_text(lb[i], "OK");
        ui_set_text(la[i], (3U == act) ? (enabled ? "Disable Module" : "Enable Module") : labels[act]);
    }

    (void) snprintf(buff, sizeof(buff), "%u/6", (unsigned int) (sel + 1U));
    ui_set_text(objects.ai_actions_pbadge, buff);
    ui_set_text_color(objects.ai_actions_pbadge, UI_COLOR_SLATE);
    ui_bind_hint(SCREEN_ID_AI_ACTIONS, objects.ai_actions_hint, s, "OK: Select");
}

/***********************************************************************************************************************
 * Private functions: refresh - relay control, schedule, status, diagnostics
 **********************************************************************************************************************/

static void ui_relay_arrays(lv_obj_t * cards[8], lv_obj_t * sw[8], lv_obj_t * desc[8])
{
    cards[0] = objects.relay_card0; sw[0] = objects.relay_sw0; desc[0] = objects.relay_card0_d;
    cards[1] = objects.relay_card1; sw[1] = objects.relay_sw1; desc[1] = objects.relay_card1_d;
    cards[2] = objects.relay_card2; sw[2] = objects.relay_sw2; desc[2] = objects.relay_card2_d;
    cards[3] = objects.relay_card3; sw[3] = objects.relay_sw3; desc[3] = objects.relay_card3_d;
    cards[4] = objects.relay_card4; sw[4] = objects.relay_sw4; desc[4] = objects.relay_card4_d;
    cards[5] = objects.relay_card5; sw[5] = objects.relay_sw5; desc[5] = objects.relay_card5_d;
    cards[6] = objects.relay_card6; sw[6] = objects.relay_sw6; desc[6] = objects.relay_card6_d;
    cards[7] = objects.relay_card7; sw[7] = objects.relay_sw7; desc[7] = objects.relay_card7_d;
}

static void ui_refresh_relay_control(r_app_snapshot_t const * s)
{
    lv_obj_t * cards[8];
    lv_obj_t * sw[8];
    lv_obj_t * desc[8];
    uint32_t   ch;
    char       badge[16];

    ui_relay_arrays(cards, sw, desc);

    s_sw_syncing = true;
    for (ch = 0U; ch < R_APP_RELAY_COUNT; ch++)
    {
        bool const on    = (0U != (s->relay_mask & (uint8_t) (1U << ch)));
        bool const focus = s_hw_focus && (ch == (uint32_t) s_relay_sel);
        bool const checked = lv_obj_has_state(sw[ch], LV_STATE_CHECKED);

        ui_set_text(desc[ch], s->relay_name[ch]);
        ui_set_bg_color(cards[ch], on ? UI_COLOR_RELAY_ON_BG : UI_COLOR_CARD_BG);
        ui_set_border_color(cards[ch], focus ? UI_COLOR_HINT : (on ? UI_COLOR_GREEN : UI_COLOR_CARD_BORDER));

        if (checked != on)
        {
            if (on)
            {
                lv_obj_add_state(sw[ch], LV_STATE_CHECKED);
            }
            else
            {
                lv_obj_clear_state(sw[ch], LV_STATE_CHECKED);
            }
        }
    }
    s_sw_syncing = false;

    (void) snprintf(badge, sizeof(badge), "%u/8 ON", (unsigned int) ui_relay_on_count(s));
    ui_set_text(objects.relay_pbadge, badge);
    ui_set_text_color(objects.relay_pbadge, UI_COLOR_WHITE);

    ui_bind_hint(SCREEN_ID_RELAY_CONTROL, objects.relay_hint, s, "Schedule " UI_GLYPH_RIGHT);
}

static void ui_rd_pulse_text(uint32_t ms, char * buf, size_t cap)
{
    if ((ms >= 1000U) && (0U == (ms % 1000U)))
    {
        (void) snprintf(buf, cap, "%u s", (unsigned int) (ms / 1000U));
    }
    else
    {
        (void) snprintf(buf, cap, "%u ms", (unsigned int) ms);
    }
}

/* Relay Details (dynamic 16th screen, outside the EEZ enum/objects):
 * State / Mode / Controlled / Next action / Safe state / Pulse / Last action / Safe mode. */
static void ui_refresh_relay_details(r_app_snapshot_t const * s)
{
    uint32_t const ch      = (s_rd_channel < R_APP_RELAY_COUNT) ? (uint32_t) s_rd_channel : 0U;
    uint8_t const  bit     = (uint8_t) (1U << ch);
    bool const     on      = (0U != (s->relay_mask & bit));
    bool const     pulsing = (0U != (s->relay_pulse_mask & bit));
    bool const     safe_on = (0U != (s->relay_safe_mask & bit));
    r_src_t const  src     = s->relay_src[ch];
    uint32_t       i;
    uint32_t       color;
    char           raw[48];
    char           title[48];
    char           buff[64];
    char           dur[16];

    (void) snprintf(raw, sizeof(raw), "R%u  %s%s", (unsigned int) (ch + 1U), s->relay_name[ch],
                    s->dirty_settings ? " *" : "");
    ui_upper(title, sizeof(title), raw);
    ui_set_text(s_rd_ptitle, title);

    if (s->safety_active)
    {
        ui_set_text(s_rd_pbadge, on ? "SAFE ON" : "SAFE OFF");
        ui_set_text_color(s_rd_pbadge, UI_COLOR_AMBER);
    }
    else if (pulsing)
    {
        ui_set_text(s_rd_pbadge, "PULSE");
        ui_set_text_color(s_rd_pbadge, UI_COLOR_AMBER);
    }
    else if (on)
    {
        ui_set_text(s_rd_pbadge, "ON");
        ui_set_text_color(s_rd_pbadge, UI_COLOR_GREEN);
    }
    else
    {
        ui_set_text(s_rd_pbadge, "OFF");
        ui_set_text_color(s_rd_pbadge, UI_COLOR_GRAY);
    }

    for (i = 0U; i < UI_RD_ROW_COUNT; i++)
    {
        ui_row_select(s_rd_rows[i], i == (uint32_t) s_rd_sel);
    }

    /* 0: State */
    ui_set_text(s_rd_lb[0], on ? "ON" : "OFF");
    ui_set_text_color(s_rd_lb[0], pulsing ? UI_COLOR_AMBER : (on ? UI_COLOR_GREEN : UI_COLOR_GRAY));

    /* 1: Mode (AUTO / MANUAL / SAFETY / PULSE) */
    if (s->safety_active)
    {
        ui_set_text(s_rd_lb[1], "SAFETY");
        ui_set_text_color(s_rd_lb[1], UI_COLOR_AMBER);
    }
    else if (pulsing)
    {
        ui_set_text(s_rd_lb[1], "PULSE");
        ui_set_text_color(s_rd_lb[1], UI_COLOR_AMBER);
    }
    else if (R_SRC_MANUAL == src)
    {
        ui_set_text(s_rd_lb[1], "MANUAL");
        ui_set_text_color(s_rd_lb[1], UI_COLOR_WHITE);
    }
    else
    {
        ui_set_text(s_rd_lb[1], "AUTO");
        ui_set_text_color(s_rd_lb[1], UI_COLOR_HINT);
    }

    /* 2: Controlled (Manual / Program / Weekly Schedule / Safe state / Pulse timer) */
    color = UI_COLOR_WHITE;
    if (s->safety_active)
    {
        (void) snprintf(buff, sizeof(buff), "Safe state");
        color = UI_COLOR_AMBER;
    }
    else if (pulsing)
    {
        (void) snprintf(buff, sizeof(buff), "Pulse timer");
        color = UI_COLOR_AMBER;
    }
    else if (R_SRC_RULE == src)
    {
        if (0U != (s->ai_rule_relay_mask & bit))
        {
            (void) snprintf(buff, sizeof(buff), "AI Rule");
            color = UI_COLOR_GREEN;
        }
        else
        {
            bool found = false;

            buff[0] = '\0';
            for (i = 0U; i < (uint32_t) s->prog_count; i++)
            {
                if (PGM_RUNNING == s->prog[i].state)
                {
                    (void) snprintf(buff, sizeof(buff), "Program: %.18s", s->prog[i].name);
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                (void) snprintf(buff, sizeof(buff), "Program");
            }
        }
    }
    else if (R_SRC_SCHEDULE == src)
    {
        (void) snprintf(buff, sizeof(buff), "Weekly Schedule");
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "Manual");
    }
    ui_set_text(s_rd_lb[2], buff);
    ui_set_text_color(s_rd_lb[2], color);

    /* 3: Next action */
    if (s->safety_active)
    {
        (void) snprintf(buff, sizeof(buff), "Safe mode active");
        color = UI_COLOR_AMBER;
    }
    else if (pulsing)
    {
        (void) snprintf(buff, sizeof(buff), "Auto OFF after pulse");
        color = UI_COLOR_AMBER;
    }
    else if ((R_SRC_RULE == src) && (0U != (s->ai_rule_relay_mask & bit)))
    {
        (void) snprintf(buff, sizeof(buff), "AI rule active");
        color = UI_COLOR_GREEN;
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "%s",
                        ('\0' != s->relay_next_action[ch][0]) ? s->relay_next_action[ch] : "--");
        if (NULL != strstr(buff, "RTC"))
        {
            color = UI_COLOR_AMBER;
        }
        else if (NULL != strstr(buff, "No schedule"))
        {
            color = UI_COLOR_GRAY;
        }
        else
        {
            color = UI_COLOR_WHITE;
        }
    }
    ui_set_text(s_rd_lb[3], buff);
    ui_set_text_color(s_rd_lb[3], color);

    /* 4: Safe state */
    ui_set_text(s_rd_lb[4], safe_on ? "ON" : "OFF");
    ui_set_text_color(s_rd_lb[4], safe_on ? UI_COLOR_GREEN : UI_COLOR_GRAY);

    /* 5: Pulse (configured duration / active pulse) */
    ui_rd_pulse_text(s->relay_pulse_ms[ch], dur, sizeof(dur));
    if (pulsing)
    {
        (void) snprintf(buff, sizeof(buff), "Pulsing %s", dur);
        color = UI_COLOR_AMBER;
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "%s", dur);
        color = UI_COLOR_WHITE;
    }
    ui_set_text(s_rd_lb[5], buff);
    ui_set_text_color(s_rd_lb[5], color);

    /* 6: Last action + time */
    if ('\0' != s->relay_last_action[ch][0])
    {
        (void) snprintf(buff, sizeof(buff), "%s  %s",
                        s->relay_last_action[ch], s->relay_last_time[ch]);
        color = UI_COLOR_SLATE;
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "None");
        color = UI_COLOR_GRAY;
    }
    ui_set_text(s_rd_lb[6], buff);
    ui_set_text_color(s_rd_lb[6], color);

    /* 7: Safe mode (apply / release the SAFETY source) */
    ui_set_text(s_rd_lb[7], s->safety_active ? "ACTIVE" : "OFF");
    ui_set_text_color(s_rd_lb[7], s->safety_active ? UI_COLOR_AMBER : UI_COLOR_GRAY);

    /* 8: Rename relay (opens the shared name editor) */
    ui_set_text(s_rd_lb[8], s->relay_name[ch]);
    ui_set_text_color(s_rd_lb[8], UI_COLOR_WHITE);

    ui_set_text(s_rd_soft, UI_GLYPH_LEFT " Control");
    ui_set_text_color(s_rd_soft, UI_COLOR_FOOTER);
    if ((s->toast_ms > 0U) && ('\0' != s->toast[0]))
    {
        ui_set_text(s_rd_hint, s->toast);
        ui_set_text_color(s_rd_hint, UI_COLOR_TOAST);
    }
    else
    {
        ui_set_text(s_rd_hint, "Pulse " UI_GLYPH_RIGHT);
        ui_set_text_color(s_rd_hint, UI_COLOR_HINT);
    }
}

static void ui_sched_days_text(r_schedule_t const * sc, bool cursor, uint8_t day, char * buf, size_t cap)
{
    size_t   pos = 0U;
    uint32_t d;

    if (0U == cap)
    {
        return;
    }
    buf[0] = '\0';

    for (d = 0U; d < 7U; d++)
    {
        char const c = (0U != (sc->days_mask & (uint8_t) (1U << d))) ? s_day_letters[d] : '-';
        int const  n = (cursor && (d == (uint32_t) day)) ?
                       snprintf(&buf[pos], cap - pos, "[%c]", c) :
                       snprintf(&buf[pos], cap - pos, "%c", c);

        if (n > 0)
        {
            pos += (size_t) n;
        }
        if (pos >= cap)
        {
            pos = cap - 1U;
            break;
        }
    }
    buf[pos] = '\0';
}

static void ui_sched_time_text(r_schedule_t const * sc, bool cursor, uint8_t field, char * buf, size_t cap)
{
    char on_s[16];
    char off_s[16];

    if (cursor && (0U == field))
    {
        (void) snprintf(on_s, sizeof(on_s), "[%02u]:%02u", (unsigned int) sc->on_h, (unsigned int) sc->on_m);
    }
    else if (cursor && (1U == field))
    {
        (void) snprintf(on_s, sizeof(on_s), "%02u:[%02u]", (unsigned int) sc->on_h, (unsigned int) sc->on_m);
    }
    else
    {
        (void) snprintf(on_s, sizeof(on_s), "%02u:%02u", (unsigned int) sc->on_h, (unsigned int) sc->on_m);
    }

    if (cursor && (2U == field))
    {
        (void) snprintf(off_s, sizeof(off_s), "[%02u]:%02u", (unsigned int) sc->off_h, (unsigned int) sc->off_m);
    }
    else if (cursor && (3U == field))
    {
        (void) snprintf(off_s, sizeof(off_s), "%02u:[%02u]", (unsigned int) sc->off_h, (unsigned int) sc->off_m);
    }
    else
    {
        (void) snprintf(off_s, sizeof(off_s), "%02u:%02u", (unsigned int) sc->off_h, (unsigned int) sc->off_m);
    }

    (void) snprintf(buf, cap, "%s \xE2\x86\x92 %s", on_s, off_s);
}

static void ui_refresh_relay_schedule(r_app_snapshot_t const * s)
{
    uint32_t const r    = ((uint32_t) s_sched_relay) % R_APP_RELAY_COUNT;
    uint32_t const slot = ((uint32_t) s_sched_slot) % R_APP_MAX_SCHEDULES;
    r_schedule_t const * sc = &s->schedule[r][slot];
    char   buff[48];
    char   days[32];
    bool   const day_cursor = s_hw_focus && (2U == (uint32_t) s_sched_row);
    bool   const time_cursor = s_hw_focus && (3U == (uint32_t) s_sched_row);

    (void) snprintf(buff, sizeof(buff), "R%u-%s", (unsigned int) (r + 1U), s->relay_name[r]);
    ui_set_text(objects.relay_schedule_v0, buff);
    ui_set_text_color(objects.relay_schedule_v0, UI_COLOR_WHITE);

    (void) snprintf(buff, sizeof(buff), "#%u", (unsigned int) (slot + 1U));
    ui_set_text(objects.relay_schedule_v1, buff);
    ui_set_text_color(objects.relay_schedule_v1, UI_COLOR_WHITE);

    ui_sched_days_text(sc, day_cursor, s_sched_day, days, sizeof(days));
    ui_set_text(objects.relay_schedule_v2, days);
    ui_set_text_color(objects.relay_schedule_v2, UI_COLOR_WHITE);

    ui_sched_time_text(sc, time_cursor, s_sched_field, buff, sizeof(buff));
    ui_set_text(objects.relay_schedule_v3, buff);
    ui_set_text_color(objects.relay_schedule_v3, UI_COLOR_WHITE);

    ui_set_text(objects.relay_schedule_v4, sc->enabled ? "ENABLED" : "DISABLED");
    ui_set_text_color(objects.relay_schedule_v4, sc->enabled ? UI_COLOR_GREEN : UI_COLOR_GRAY);

    /* Badge shows the next scheduled action of the selected relay (star = unsaved program edits). */
    (void) snprintf(buff, sizeof(buff), "%s%s", s->relay_next_action[r], s->dirty_program ? " *" : "");
    ui_set_text(objects.relay_schedule_pbadge, buff);
    ui_set_text_color(objects.relay_schedule_pbadge,
                      s->dirty_program ? UI_COLOR_AMBER :
                      ((NULL != strstr(s->relay_next_action[r], "RTC")) ? UI_COLOR_AMBER : UI_COLOR_SLATE));

    ui_bind_hint(SCREEN_ID_RELAY_SCHEDULE, objects.relay_schedule_hint, s, "Next slot " UI_GLYPH_RIGHT);
}

static void ui_refresh_status_system(r_app_snapshot_t const * s)
{
    char const * badge;
    uint32_t     badge_color;
    char const * v0;
    uint32_t     v0_color;
    r_program_info_t const * run;
    r_ai_state_t ai_state;
    char         up[24];
    char         buff[56];

    switch (s->sys_state)
    {
        case SYS_WARNING:
        {
            badge       = "WARNING";
            badge_color = UI_COLOR_RED;
            break;
        }

        case SYS_ERROR:
        {
            badge       = "ERROR";
            badge_color = UI_COLOR_RED;
            break;
        }

        case SYS_READY:
        default:
        {
            badge       = "READY";
            badge_color = UI_COLOR_GREEN;
            break;
        }
    }
    ui_set_text(objects.status_system_pbadge, badge);
    ui_set_text_color(objects.status_system_pbadge, badge_color);

    run = ui_find_program(s, PGM_RUNNING);
    if (NULL != run)
    {
        v0       = run->name;
        v0_color = UI_COLOR_GREEN;
    }
    else
    {
        v0       = "None";
        v0_color = UI_COLOR_SLATE;
    }
    ui_set_text(objects.status_system_v0, v0);
    ui_set_text_color(objects.status_system_v0, v0_color);

    ai_state = ui_ai_aggregate(s);
    ui_set_text(objects.status_system_v1, ui_ai_state_badge(ai_state));
    ui_set_text_color(objects.status_system_v1, ui_ai_state_color(ai_state));

    (void) snprintf(buff, sizeof(buff), "%u/8 ON \xE2\x80\xA2 %u warn",
                    (unsigned int) ui_relay_on_count(s), (unsigned int) s->warning_count);
    ui_set_text(objects.status_system_v2, buff);
    ui_set_text_color(objects.status_system_v2, UI_COLOR_WHITE);

    ui_uptime_text(up, sizeof(up), s->uptime_s);
    (void) snprintf(buff, sizeof(buff), "%s \xE2\x80\xA2 %s", up, s->fw_version);
    ui_set_text(objects.status_system_v3, buff);
    ui_set_text_color(objects.status_system_v3, UI_COLOR_WHITE);

    ui_bind_hint(SCREEN_ID_STATUS_SYSTEM, objects.status_system_hint, s, "Network " UI_GLYPH_RIGHT);
}

static void ui_refresh_status_network(r_app_snapshot_t const * s)
{
    char         buff[56];
    r_ai_state_t ai_state;
    char const * uart_text;
    bool         wifi_up = (NET_CONNECTED == s->wifi_state);

    ui_set_text(objects.status_network_pbadge, ui_net_state_badge(s->wifi_state));
    ui_set_text_color(objects.status_network_pbadge, ui_net_state_color(s->wifi_state));

    switch (s->wifi_state)
    {
        case NET_CONNECTED:
        {
            (void) snprintf(buff, sizeof(buff), "CONNECTED (%d dBm)", (int) s->wifi_rssi_dbm);
            ui_set_text(objects.status_network_v0, buff);
            ui_set_text_color(objects.status_network_v0, UI_COLOR_GREEN);
            break;
        }

        case NET_CONNECTING:
        {
            ui_set_text(objects.status_network_v0, "CONNECTING...");
            ui_set_text_color(objects.status_network_v0, UI_COLOR_AMBER);
            break;
        }

        case NET_DISCONNECTED:
        {
            ui_set_text(objects.status_network_v0, "DISCONNECTED");
            ui_set_text_color(objects.status_network_v0, UI_COLOR_RED);
            break;
        }

        case NET_NOT_CONFIGURED:
        default:
        {
            ui_set_text(objects.status_network_v0, "NOT CONFIGURED");
            ui_set_text_color(objects.status_network_v0, UI_COLOR_GRAY);
            break;
        }
    }

    if (wifi_up && ('\0' != s->ip[0]))
    {
        ui_set_text(objects.status_network_v1, s->ip);
        ui_set_text_color(objects.status_network_v1, UI_COLOR_WHITE);
    }
    else
    {
        ui_set_text(objects.status_network_v1, "--");
        ui_set_text_color(objects.status_network_v1, UI_COLOR_SLATE);
    }

    ui_set_text(objects.status_network_v2, s->webapp_online ? "ONLINE" : "OFFLINE");
    ui_set_text_color(objects.status_network_v2, s->webapp_online ? UI_COLOR_GREEN : UI_COLOR_GRAY);

    ai_state = ui_ai_aggregate(s);
    switch (ai_state)
    {
        case AI_CONNECTED: uart_text = "UART OK"; break;
        case AI_CONNECTING: uart_text = "UART ..."; break;
        case AI_OFFLINE: uart_text = "UART ERR"; break;
        case AI_NOT_CONFIGURED:
        default: uart_text = "UART --"; break;
    }
    (void) snprintf(buff, sizeof(buff), "%s \xE2\x80\xA2 USB %s", uart_text, s->usb_connected ? "ON" : "OFF");
    ui_set_text(objects.status_network_v3, buff);
    ui_set_text_color(objects.status_network_v3, (AI_OFFLINE == ai_state) ? UI_COLOR_AMBER : UI_COLOR_WHITE);

    ui_bind_hint(SCREEN_ID_STATUS_NETWORK, objects.status_network_hint, s, "Diag " UI_GLYPH_RIGHT);
}

static void ui_diag_arrays(lv_obj_t * rows[3], lv_obj_t * la[3], lv_obj_t * lb[3])
{
    rows[0] = objects.status_diag_item0; la[0] = objects.status_diag_item0_a; lb[0] = objects.status_diag_item0_b;
    rows[1] = objects.status_diag_item1; la[1] = objects.status_diag_item1_a; lb[1] = objects.status_diag_item1_b;
    rows[2] = objects.status_diag_item2; la[2] = objects.status_diag_item2_a; lb[2] = objects.status_diag_item2_b;
}

static void ui_refresh_status_diag(r_app_snapshot_t const * s)
{
    lv_obj_t * rows[3];
    lv_obj_t * la[3];
    lv_obj_t * lb[3];
    uint32_t   i;
    char       buff[64];

    ui_diag_arrays(rows, la, lb);

    if (UI_DIAG_HISTORY == s_diag_view)
    {
        uint32_t const pages  = ui_diag_pages(s);
        uint32_t const count  = (uint32_t) s->error_count;

        if ((uint32_t) s_diag_page >= pages)
        {
            s_diag_page = (uint8_t) (pages - 1U);
        }
        if (s_sel > 2U)
        {
            s_sel = 0U;
        }

        ui_set_text(objects.status_diag_ptitle, "ERROR HISTORY");
        ui_set_text_color(objects.status_diag_ptitle, UI_COLOR_WHITE);
        (void) snprintf(buff, sizeof(buff), "Page %u/%u",
                        (unsigned int) ((uint32_t) s_diag_page + 1U), (unsigned int) pages);
        ui_set_text(objects.status_diag_pbadge, buff);
        ui_set_text_color(objects.status_diag_pbadge, UI_COLOR_SLATE);

        for (i = 0U; i < 3U; i++)
        {
            uint32_t const idx = (((uint32_t) s_diag_page) * 3U) + i;

            if ((0U == count) && (0U == i))
            {
                ui_set_hidden(rows[i], false);
                ui_row_select(rows[i], false);
                ui_set_text(la[i], "No errors logged");
                ui_set_text_color(la[i], UI_COLOR_SLATE);
                ui_set_text(lb[i], "");
            }
            else if (idx < count)
            {
                r_err_entry_t const * err = &s->errors[idx];

                ui_set_hidden(rows[i], false);
                ui_row_select(rows[i], (i == (uint32_t) s_sel));
                (void) snprintf(buff, sizeof(buff), "E%03u %s", (unsigned int) err->code, err->text);
                ui_set_text(la[i], buff);
                ui_set_text_color(la[i], err->acknowledged ? UI_COLOR_SLATE : UI_COLOR_RED);
                if (err->acknowledged)
                {
                    (void) snprintf(buff, sizeof(buff), "ACK %s", ('\0' != err->time[0]) ? err->time : "--:--");
                    ui_set_text(lb[i], buff);
                    ui_set_text_color(lb[i], UI_COLOR_GRAY);
                }
                else
                {
                    ui_set_text(lb[i], ('\0' != err->time[0]) ? err->time : "--:--");
                    ui_set_text_color(lb[i], UI_COLOR_AMBER);
                }
            }
            else
            {
                ui_set_hidden(rows[i], true);
            }
        }

        ui_set_text(objects.status_diag_soft, UI_GLYPH_LEFT " Back");
        ui_set_text_color(objects.status_diag_soft, UI_COLOR_FOOTER);
        ui_bind_hint(SCREEN_ID_STATUS_DIAG, objects.status_diag_hint, s,
                     (count > 0U) ? ("Next " UI_GLYPH_RIGHT) : ("Back >"));
    }
    else
    {
        char const * texts[3] = { "Run System Check", "View Error History", "Clear History" };
        uint32_t const sel = (s_sel < 3U) ? (uint32_t) s_sel : 0U;

        ui_set_text(objects.status_diag_ptitle, "DIAGNOSTICS");
        ui_set_text_color(objects.status_diag_ptitle, UI_COLOR_WHITE);
        if (0U == s->warning_count)
        {
            (void) snprintf(buff, sizeof(buff), "ALL OK");
        }
        else
        {
            (void) snprintf(buff, sizeof(buff), "%u WARN", (unsigned int) s->warning_count);
        }
        ui_set_text(objects.status_diag_pbadge, buff);
        ui_set_text_color(objects.status_diag_pbadge, (0U == s->warning_count) ? UI_COLOR_GREEN : UI_COLOR_RED);

        for (i = 0U; i < 3U; i++)
        {
            ui_set_hidden(rows[i], false);
            ui_row_select(rows[i], (i == sel));
            ui_set_text(la[i], texts[i]);
            ui_set_text_color(la[i], UI_COLOR_WHITE);
            ui_set_text(lb[i], "OK");
            ui_set_text_color(lb[i], UI_COLOR_WHITE);
        }
        ui_set_text(lb[0], s->last_check_pass ? "OK" : "ISSUES");
        ui_set_text_color(lb[0], s->last_check_pass ? UI_COLOR_GREEN : UI_COLOR_RED);
        (void) snprintf(buff, sizeof(buff), "%u", (unsigned int) s->error_count);
        ui_set_text(lb[1], buff);
        ui_set_text_color(lb[1], (s->error_count > 0U) ? UI_COLOR_AMBER : UI_COLOR_SLATE);

        ui_set_text(objects.status_diag_soft, UI_GLYPH_LEFT " Network");
        ui_set_text_color(objects.status_diag_soft, UI_COLOR_FOOTER);
        ui_bind_hint(SCREEN_ID_STATUS_DIAG, objects.status_diag_hint, s, "OK: Run");
    }
}

/***********************************************************************************************************************
 * Private functions: refresh - settings (list / date & time / device info) and QR screen
 **********************************************************************************************************************/

static void ui_settings_rows(lv_obj_t * rows[10], lv_obj_t * la[10], lv_obj_t * lb[10])
{
    rows[0] = objects.settings_item0; la[0] = objects.settings_item0_a; lb[0] = objects.settings_item0_b;
    rows[1] = objects.settings_item1; la[1] = objects.settings_item1_a; lb[1] = objects.settings_item1_b;
    rows[2] = objects.settings_item2; la[2] = objects.settings_item2_a; lb[2] = objects.settings_item2_b;
    rows[3] = objects.settings_item3; la[3] = objects.settings_item3_a; lb[3] = objects.settings_item3_b;
    rows[4] = objects.settings_item4; la[4] = objects.settings_item4_a; lb[4] = objects.settings_item4_b;
    rows[5] = objects.settings_item5; la[5] = objects.settings_item5_a; lb[5] = objects.settings_item5_b;
    rows[6] = objects.settings_item6; la[6] = objects.settings_item6_a; lb[6] = objects.settings_item6_b;
    rows[7] = objects.settings_item7; la[7] = objects.settings_item7_a; lb[7] = objects.settings_item7_b;
    rows[8] = objects.settings_item8; la[8] = objects.settings_item8_a; lb[8] = objects.settings_item8_b;
    rows[9] = objects.settings_item9; la[9] = objects.settings_item9_a; lb[9] = objects.settings_item9_b;
}

static void ui_settings_row_set(lv_obj_t * row, lv_obj_t * la, lv_obj_t * lb,
                                lv_coord_t y, lv_coord_t h,
                                lv_coord_t ay, lv_coord_t aw,
                                lv_coord_t bx, lv_coord_t bw)
{
    lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(row, 0, y);
    lv_obj_set_size(row, 304, h);
    lv_obj_set_pos(la, 8, ay);
    lv_obj_set_size(la, aw, 14);
    lv_obj_set_pos(lb, bx, ay);
    lv_obj_set_size(lb, bw, 14);
}

static void ui_refresh_settings_list(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10], lv_obj_t * lb[10])
{
    char     buff[40];
    uint32_t i;
    uint8_t  top = 0U;

    if ((uint32_t) s_sel > 9U)
    {
        s_sel = 9U;
    }
    if (s_sel >= UI_LIST_VISIBLE_ROWS)
    {
        top = (uint8_t) (s_sel - 2U);
    }
    if (top > (uint8_t) (10U - UI_LIST_VISIBLE_ROWS))
    {
        top = (uint8_t) (10U - UI_LIST_VISIBLE_ROWS);
    }

    ui_set_text(objects.settings_ptitle, "SETTINGS");
    ui_set_text_color(objects.settings_ptitle, UI_COLOR_WHITE);
    (void) snprintf(buff, sizeof(buff), "%u/10%s", (unsigned int) ((uint32_t) s_sel + 1U),
                    (s->dirty_program || s->dirty_settings) ? " *" : "");
    ui_set_text(objects.settings_pbadge, buff);
    ui_set_text_color(objects.settings_pbadge,
                      (s->dirty_program || s->dirty_settings) ? UI_COLOR_AMBER : UI_COLOR_SLATE);
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Menu");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);

    for (i = 0U; i < 10U; i++)
    {
        lv_coord_t const y = (lv_coord_t) (((int32_t) i - (int32_t) top) * 30);

        ui_settings_row_set(rows[i], la[i], lb[i], y, 26, 6, 190, 200, 96);
        ui_row_select(rows[i], (i == (uint32_t) s_sel));
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_SLATE);
    }

    ui_set_text(la[0], "Scan QR Code");
    ui_set_text(lb[0], UI_GLYPH_RIGHT);
    ui_set_text(la[1], "Language");
    /* Active-language name as the row value; ui_set_text() renders it in Chinese while TW mode is on. */
    ui_set_text(lb[1], (R_APP_LANG_TW == s_lang) ? "Traditional Chinese" : "English");
    ui_set_text(la[2], "Date & Time");
    if (s->rtc_valid)
    {
        (void) snprintf(buff, sizeof(buff), "%02u:%02u", (unsigned int) s->hour, (unsigned int) s->minute);
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "--:--");
    }
    ui_set_text(lb[2], buff);
    ui_set_text(la[3], "Network");
    ui_set_text(lb[3], UI_GLYPH_RIGHT);
    ui_set_text(la[4], "Display");
    ui_set_text(lb[4], "320x240");
    ui_set_text(la[5], "Program / Storage");
    if (s->dirty_program || s->dirty_settings)
    {
        ui_set_text(lb[5], "UNSAVED *");
        ui_set_text_color(lb[5], UI_COLOR_AMBER);
    }
    else
    {
        ui_set_text(lb[5], s->storage_ready ? "Saved" : "Offline");
        ui_set_text_color(lb[5], s->storage_ready ? UI_COLOR_GREEN : UI_COLOR_RED);
    }
    ui_set_text(la[6], "Load Config");
    if ((R_APP_STORAGE_SLOT_NONE != s->prog_save_slot) ||
        (R_APP_STORAGE_SLOT_NONE != s->settings_save_slot))
    {
        (void) snprintf(buff, sizeof(buff), "P:%c S:%c",
                        (R_APP_STORAGE_SLOT_NONE == s->prog_save_slot) ? '-' :
                            ((0U == s->prog_save_slot) ? 'A' : 'B'),
                        (R_APP_STORAGE_SLOT_NONE == s->settings_save_slot) ? '-' :
                            ((0U == s->settings_save_slot) ? 'A' : 'B'));
        ui_set_text(lb[6], buff);
    }
    else
    {
        ui_set_text(lb[6], "No saved data");
    }
    ui_set_text(la[7], "Device Information");
    ui_set_text(lb[7], UI_GLYPH_RIGHT);
    ui_set_text(la[8], "Restart Device");
    ui_set_text(la[9], "Factory Reset");

    if (UI_CONFIRM_RESTART == s_confirm)
    {
        ui_set_text(lb[8], "Tap again");
        ui_set_text_color(lb[8], UI_COLOR_AMBER);
    }
    else
    {
        ui_set_text(lb[8], UI_GLYPH_RIGHT);
    }

    if (UI_CONFIRM_FACTORY == s_confirm)
    {
        ui_set_text(lb[9], "Tap again");
        ui_set_text_color(lb[9], UI_COLOR_AMBER);
    }
    else
    {
        ui_set_text(lb[9], UI_GLYPH_RIGHT);
    }

    /* Expire a pending "Tap again" confirmation after 3 s. */
    if ((UI_CONFIRM_NONE != s_confirm) && ((int32_t) (lv_tick_get() - s_confirm_until) >= 0))
    {
        s_confirm = UI_CONFIRM_NONE;
        ui_set_text(lb[8], UI_GLYPH_RIGHT);
        ui_set_text_color(lb[8], UI_COLOR_SLATE);
        ui_set_text(lb[9], UI_GLYPH_RIGHT);
        ui_set_text_color(lb[9], UI_COLOR_SLATE);
    }

    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "OK: Open");
}

/* ---- Settings > Wi-Fi sub-view and shared name editor (device name / relay rename) ---- */

static void ui_refresh_settings_wifi(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10],
                                     lv_obj_t * lb[10])
{
    static char const * const labels[7] =
    {
        "State", "SSID", "IP", "RSSI", "Start SoftAP", "Connect (WPS)", "Disconnect"
    };
    char     buff[56];
    uint32_t i;

    for (i = 0U; i < 10U; i++)
    {
        ui_set_hidden(rows[i], (i >= 7U));
    }
    for (i = 0U; i < 7U; i++)
    {
        ui_settings_row_set(rows[i], la[i], lb[i], (lv_coord_t) (i * 24U), 22, 4, 180, 200, 96);
        ui_row_select(rows[i], (i == (uint32_t) s_sel));
        ui_set_text(la[i], labels[i]);
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_WHITE);
    }

    switch (s->wifi_state)
    {
        case NET_CONNECTED:
        {
            if (0 != (int) s->wifi_rssi_dbm)
            {
                (void) snprintf(buff, sizeof(buff), "CONNECTED (%d dBm)", (int) s->wifi_rssi_dbm);
            }
            else
            {
                (void) snprintf(buff, sizeof(buff), "CONNECTED");
            }
            break;
        }
        case NET_CONNECTING: (void) snprintf(buff, sizeof(buff), "CONNECTING..."); break;
        case NET_DISCONNECTED: (void) snprintf(buff, sizeof(buff), "DISCONNECTED"); break;
        default: (void) snprintf(buff, sizeof(buff), "NOT CONFIGURED"); break;
    }
    ui_set_text(lb[0], buff);
    ui_set_text(lb[1], ('\0' != s->ssid[0]) ? s->ssid : "--");
    ui_set_text(lb[2], ('\0' != s->ip[0]) ? s->ip : "--");
    if (0 != (int) s->wifi_rssi_dbm)
    {
        (void) snprintf(buff, sizeof(buff), "%d dBm", (int) s->wifi_rssi_dbm);
        ui_set_text(lb[3], buff);
    }
    else
    {
        ui_set_text(lb[3], "--");
    }
    ui_set_text(lb[4], "OK");
    ui_set_text_color(lb[4], UI_COLOR_HINT);
    ui_set_text(lb[5], "OK");
    ui_set_text_color(lb[5], UI_COLOR_HINT);
    ui_set_text(lb[6], "OK");
    ui_set_text_color(lb[6], UI_COLOR_HINT);

    ui_set_text(objects.settings_ptitle, "WI-FI");
    ui_set_text(objects.settings_pbadge, ui_net_state_badge(s->wifi_state));
    ui_set_text_color(objects.settings_pbadge, ui_net_state_color(s->wifi_state));
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Back");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);
    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "OK: Select");
}

static void ui_wifi_activate(uint8_t idx)
{
    switch (idx)
    {
        case 4U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_WIFI_START_AP, 0U);
            R_APP_Runtime_ShowToast("Wi-Fi AP starting");
            break;
        }
        case 5U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_WIFI_CONNECT_WPS, 0U);
            R_APP_Runtime_ShowToast("Wi-Fi connecting");
            break;
        }
        case 6U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_WIFI_DISCONNECT, 0U);
            break;
        }
        default:
        {
            break;
        }
    }

    R_UI_Adapter_Refresh();
}

/* Character set for the name editor (uppercase letters, digits, dash, underscore, space). */
static char const s_name_charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ";

static void ui_nameedit_cycle(int32_t dir)
{
    uint32_t const set_len = (uint32_t) (sizeof(s_name_charset) - 1U);
    char const     cur     = (s_name_pos < s_name_len) ? s_name_buf[s_name_pos] : ' ';
    uint32_t       idx     = set_len - 1U;
    uint32_t       k;
    int32_t        nidx;

    for (k = 0U; k < set_len; k++)
    {
        if (s_name_charset[k] == cur)
        {
            idx = k;
            break;
        }
    }
    nidx = ((int32_t) idx + dir) % (int32_t) set_len;
    if (nidx < 0)
    {
        nidx += (int32_t) set_len;
    }

    if (s_name_pos >= s_name_len)
    {
        char const nc = s_name_charset[(uint32_t) nidx];

        if (' ' == nc)
        {
            return;
        }
        s_name_buf[s_name_len] = nc;
        s_name_len++;
        s_name_buf[s_name_len] = '\0';
    }
    else
    {
        s_name_buf[s_name_pos] = s_name_charset[(uint32_t) nidx];
    }
}

static void ui_nameedit_move_cursor(int32_t delta)
{
    int32_t p = (int32_t) s_name_pos + delta;

    if (p < 0)
    {
        p = 0;
    }
    if (p > (int32_t) s_name_len)
    {
        p = (int32_t) s_name_len;
    }
    s_name_pos = (uint8_t) p;
}

/* Renders the edited name with the cursor character bracketed (append slot shown as [_]). */
static void ui_nameedit_format(char * const out, size_t const cap)
{
    size_t const start = (s_name_pos > 9U) ? (size_t) ((uint32_t) s_name_pos - 9U) : 0U;
    size_t       o     = 0U;
    size_t       i;

    if ((NULL == out) || (0U == cap))
    {
        return;
    }
    out[0] = '\0';

    for (i = start; i < (size_t) s_name_len; i++)
    {
        if ((i == (size_t) s_name_pos) && ((o + 2U) < cap))
        {
            out[o++] = '[';
        }
        if ((o + 1U) >= cap)
        {
            break;
        }
        out[o++] = s_name_buf[i];
        if ((i == (size_t) s_name_pos) && ((o + 1U) < cap))
        {
            out[o++] = ']';
        }
    }
    if ((s_name_pos >= s_name_len) && ((o + 3U) < cap))
    {
        out[o++] = '[';
        out[o++] = '_';
        out[o++] = ']';
    }
    out[o] = '\0';
}

static void ui_nameedit_begin(uint8_t target, uint8_t ch, bool from_rd, char const * const initial)
{
    size_t len = (NULL != initial) ? strlen(initial) : 0U;

    if (len >= R_APP_NAME_LEN)
    {
        len = (size_t) (R_APP_NAME_LEN - 1U);
    }
    (void) memset(s_name_buf, 0, sizeof(s_name_buf));
    if (len > 0U)
    {
        (void) memcpy(s_name_buf, initial, len);
    }
    s_name_len     = (uint8_t) len;
    s_name_pos     = 0U;
    s_name_target  = target;
    s_name_ch      = ch;
    s_name_from_rd = from_rd;
    s_sel          = 0U;
}

static void ui_nameedit_close(void)
{
    if (s_name_from_rd)
    {
        s_name_from_rd = false;
        ui_open_relay_details(s_name_ch);
    }
    else
    {
        s_set_view = UI_SET_DEVINFO;
        s_sel      = 5U;
        R_UI_Adapter_Refresh();
    }
}

static void ui_nameedit_open_device(r_app_snapshot_t const * const s)
{
    ui_nameedit_begin(0U, 0U, false, (NULL != s) ? s->device_name : "");
    s_set_view = UI_SET_NAMEEDIT;
    R_UI_Adapter_Refresh();
}

static void ui_nameedit_open_relay(uint8_t const ch)
{
    r_app_snapshot_t const * const s       = R_APP_Runtime_GetSnapshot();
    char const * const             initial = ((NULL != s) && (ch < R_APP_RELAY_COUNT)) ? s->relay_name[ch] : "";

    /* The editor lives on the Settings screen; ui_goto resets its view, so begin editing afterwards. */
    ui_goto(SCREEN_ID_SETTINGS);
    ui_nameedit_begin(1U, ch, true, initial);
    s_set_view = UI_SET_NAMEEDIT;
    R_UI_Adapter_Refresh();
}

static void ui_nameedit_activate(uint8_t const idx)
{
    switch (idx)
    {
        case 0U:
        {
            ui_nameedit_cycle(1);
            break;
        }
        case 1U:
        {
            ui_nameedit_move_cursor(-1);
            break;
        }
        case 2U:
        {
            ui_nameedit_move_cursor(1);
            break;
        }
        case 3U:
        {
            uint8_t len = s_name_len;

            while ((len > 0U) && (' ' == s_name_buf[len - 1U]))
            {
                len--;
            }
            if (0U == len)
            {
                R_APP_Runtime_ShowToast("Name empty");
                break;
            }
            s_name_buf[len] = '\0';
            s_name_len      = len;
            if (!R_APP_Runtime_StageName(s_name_buf))
            {
                R_APP_Runtime_ShowToast("Name invalid");
                break;
            }
            if (0U == s_name_target)
            {
                if (R_APP_Runtime_PostCommand(R_APP_CMD_SET_DEVICE_NAME, 0U))
                {
                    R_APP_Runtime_ShowToast("Device name saved");
                }
            }
            else if (R_APP_Runtime_PostCommand(R_APP_CMD_SET_RELAY_NAME, (uint32_t) s_name_ch))
            {
                R_APP_Runtime_ShowToast("Relay name saved");
            }
            ui_nameedit_close();

            return;
        }
        default:
        {
            break;
        }
    }

    R_UI_Adapter_Refresh();
}

static void ui_devinfo_activate(uint8_t const idx)
{
    if (5U == idx)
    {
        ui_nameedit_open_device(R_APP_Runtime_GetSnapshot());
    }
}

static void ui_refresh_settings_nameedit(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10],
                                         lv_obj_t * lb[10])
{
    static char const * const labels[4] = { "Name", "Cursor -", "Cursor +", "Save" };
    char     disp[32];
    uint32_t i;

    (void) s;
    ui_nameedit_format(disp, sizeof(disp));

    for (i = 0U; i < 10U; i++)
    {
        ui_set_hidden(rows[i], (i >= 4U));
    }
    for (i = 0U; i < 4U; i++)
    {
        ui_settings_row_set(rows[i], la[i], lb[i], (lv_coord_t) (i * 24U), 22, 4, 180, 200, 96);
        ui_row_select(rows[i], (i == (uint32_t) s_sel));
        ui_set_text(la[i], labels[i]);
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_WHITE);
    }

    ui_set_text(lb[0], disp);
    ui_set_text(lb[1], "<");
    ui_set_text(lb[2], ">");
    ui_set_text(lb[3], "OK");
    ui_set_text_color(lb[3], UI_COLOR_GREEN);

    ui_set_text(objects.settings_ptitle, (0U == s_name_target) ? "DEVICE NAME" : "RELAY NAME");
    ui_set_text(objects.settings_pbadge, (0U == s_name_target) ? "Device" : "Relay");
    ui_set_text_color(objects.settings_pbadge, UI_COLOR_GREEN);
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Back");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);
    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "UP/DN rows, LT/RT char");
}

static void ui_refresh_settings_datetime(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10],
                                         lv_obj_t * lb[10])
{
    static char const * const labels[6] =
    {
        "Year", "Month", "Day", "Hour", "Minute", "Save Date & Time"
    };
    char     buff[12];
    uint32_t i;

    for (i = 0U; i < 10U; i++)
    {
        ui_set_hidden(rows[i], (i >= 6U));
    }
    for (i = 0U; i < 6U; i++)
    {
        ui_settings_row_set(rows[i], la[i], lb[i], (lv_coord_t) (i * 24U), 22, 4, 180, 200, 96);
        ui_row_select(rows[i], (i == (uint32_t) s_sel));
        ui_set_text(la[i], labels[i]);
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_WHITE);
    }

    (void) snprintf(buff, sizeof(buff), "%04u", (unsigned int) s_dt_year);
    ui_set_text(lb[0], buff);
    (void) snprintf(buff, sizeof(buff), "%02u", (unsigned int) s_dt_month);
    ui_set_text(lb[1], buff);
    (void) snprintf(buff, sizeof(buff), "%02u", (unsigned int) s_dt_day);
    ui_set_text(lb[2], buff);
    (void) snprintf(buff, sizeof(buff), "%02u", (unsigned int) s_dt_hour);
    ui_set_text(lb[3], buff);
    (void) snprintf(buff, sizeof(buff), "%02u", (unsigned int) s_dt_minute);
    ui_set_text(lb[4], buff);
    ui_set_text(lb[5], "OK");
    ui_set_text_color(lb[5], UI_COLOR_GREEN);

    ui_set_text(objects.settings_ptitle, "DATE & TIME");
    ui_set_text(objects.settings_pbadge, s->rtc_valid ? "RTC OK" : "RTC NOT SET");
    ui_set_text_color(objects.settings_pbadge, s->rtc_valid ? UI_COLOR_GREEN : UI_COLOR_AMBER);
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Back");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);
    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "OK: +1");
}

static void ui_refresh_settings_devinfo(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10],
                                        lv_obj_t * lb[10])
{
    static char const * const labels[6] =
    {
        "Firmware", "Board", "Uptime", "Last Reset", "MCU UID", "Device Name"
    };
    char     up[24];
    char     buff[32];
    uint32_t i;

    for (i = 0U; i < 10U; i++)
    {
        ui_set_hidden(rows[i], (i >= 6U));
    }
    for (i = 0U; i < 6U; i++)
    {
        ui_settings_row_set(rows[i], la[i], lb[i], (lv_coord_t) (i * 24U), 22, 4, 106, 120, 176);
        ui_row_select(rows[i], (5U == i) && (5U == (uint32_t) s_sel));
        ui_set_text(la[i], labels[i]);
        ui_set_text_color(la[i], UI_COLOR_SLATE);
        ui_set_text_color(lb[i], UI_COLOR_WHITE);
    }

    ui_uptime_text(up, sizeof(up), s->uptime_s);
    ui_set_text(lb[0], s->fw_version);
    ui_set_text(lb[1], s->board_name);
    ui_set_text(lb[2], up);
    ui_set_text(lb[3], s->reset_reason);
    if (strlen(s->mcu_uid) > 12U)
    {
        (void) snprintf(buff, sizeof(buff), "%.8s..%s", s->mcu_uid, &s->mcu_uid[12]);
    }
    else
    {
        (void) snprintf(buff, sizeof(buff), "%s", s->mcu_uid);
    }
    ui_set_text(lb[4], buff);
    ui_set_text(lb[5], s->device_name);

    ui_set_text(objects.settings_ptitle, "DEVICE INFO");
    ui_set_text(objects.settings_pbadge, s->fw_version);
    ui_set_text_color(objects.settings_pbadge, UI_COLOR_GREEN);
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Back");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);
    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "Back \xE2\x86\x92");
}

static void ui_refresh_settings_display(r_app_snapshot_t const * s, lv_obj_t * rows[10], lv_obj_t * la[10],
                                        lv_obj_t * lb[10])
{
    static char const * const labels[UI_SET_DISPLAY_ROWS] =
    {
        "Calibrate Touch", "Reset Calibration", "Touch Raw", "Touch Pixel", "Calibration"
    };
    uint16_t raw[2] = { 0U, 0U };
    uint16_t px[2]  = { 0U, 0U };
    bool     raw_ok = false;
    bool     px_ok  = false;
    uint32_t sel    = ((uint32_t) s_sel < UI_SET_DISPLAY_ROWS) ? (uint32_t) s_sel : 0U;
    char     buff[32];
    uint32_t i;

    if (R_DISPLAY_SVC_TouchIsPressed())
    {
        raw_ok = R_DISPLAY_SVC_TouchReadRaw(raw);
        px_ok  = R_DISPLAY_SVC_TouchReadCoordinates(px);
    }

    for (i = 0U; i < 10U; i++)
    {
        ui_set_hidden(rows[i], (i >= UI_SET_DISPLAY_ROWS));
    }
    for (i = 0U; i < UI_SET_DISPLAY_ROWS; i++)
    {
        ui_settings_row_set(rows[i], la[i], lb[i], (lv_coord_t) (i * 24U), 22, 4, 144, 154, 144);
        ui_row_select(rows[i], (i == sel));
        ui_set_text(la[i], labels[i]);
        ui_set_text_color(la[i], UI_COLOR_WHITE);
        ui_set_text_color(lb[i], UI_COLOR_SLATE);
    }

    ui_set_text(lb[0], "Run");
    ui_set_text_color(lb[0], UI_COLOR_HINT);
    ui_set_text(lb[1], "Reset");
    ui_set_text_color(lb[1], UI_COLOR_AMBER);

    if (raw_ok)
    {
        (void) snprintf(buff, sizeof(buff), "X %u  Y %u", (unsigned int) raw[0], (unsigned int) raw[1]);
        ui_set_text(lb[2], buff);
    }
    else
    {
        ui_set_text(lb[2], "--");
    }

    if (px_ok)
    {
        (void) snprintf(buff, sizeof(buff), "X %u  Y %u", (unsigned int) px[0], (unsigned int) px[1]);
        ui_set_text(lb[3], buff);
    }
    else
    {
        ui_set_text(lb[3], "--");
    }

    ui_set_text(lb[4], R_DISPLAY_SVC_TouchCalibrationIsCustom() ? "Custom" : "Legacy (compile)");
    ui_set_text_color(lb[4], R_DISPLAY_SVC_TouchCalibrationIsCustom() ? UI_COLOR_GREEN : UI_COLOR_SLATE);

    ui_set_text(objects.settings_ptitle, "DISPLAY / TOUCH");
    ui_set_text_color(objects.settings_ptitle, UI_COLOR_WHITE);
    (void) snprintf(buff, sizeof(buff), "%u/%u", (unsigned int) (sel + 1U), (unsigned int) UI_SET_DISPLAY_ROWS);
    ui_set_text(objects.settings_pbadge, buff);
    ui_set_text_color(objects.settings_pbadge, UI_COLOR_SLATE);
    ui_set_text(objects.settings_soft, UI_GLYPH_LEFT " Back");
    ui_set_text_color(objects.settings_soft, UI_COLOR_FOOTER);
    ui_bind_hint(SCREEN_ID_SETTINGS, objects.settings_hint, s, "OK: Select");
}

static void ui_refresh_settings(r_app_snapshot_t const * s)
{
    lv_obj_t * rows[10];
    lv_obj_t * la[10];
    lv_obj_t * lb[10];

    ui_settings_rows(rows, la, lb);

    if (UI_SET_DATETIME == s_set_view)
    {
        ui_refresh_settings_datetime(s, rows, la, lb);
    }
    else if (UI_SET_DEVINFO == s_set_view)
    {
        ui_refresh_settings_devinfo(s, rows, la, lb);
    }
    else if (UI_SET_DISPLAY == s_set_view)
    {
        ui_refresh_settings_display(s, rows, la, lb);
    }
    else if (UI_SET_WIFI == s_set_view)
    {
        ui_refresh_settings_wifi(s, rows, la, lb);
    }
    else if (UI_SET_NAMEEDIT == s_set_view)
    {
        ui_refresh_settings_nameedit(s, rows, la, lb);
    }
    else
    {
        ui_refresh_settings_list(s, rows, la, lb);
    }
}

static void ui_refresh_qr(r_app_snapshot_t const * s)
{
    uint32_t      now = lv_tick_get();
    uint32_t      left_ms;
    uint32_t      secs;
    char          buff[24];
    bool          wifi_up = (NET_CONNECTED == s->wifi_state);

    /* First entry with Wi-Fi not yet started: kick the SoftAP bring-up once per QR entry. */
    if (wifi_up)
    {
        s_qr_kick = false;
    }
    else if (!s_qr_kick && (NET_NOT_CONFIGURED == s->wifi_state))
    {
        s_qr_kick = true;
        (void) R_APP_Runtime_PostCommand(R_APP_CMD_WIFI_START_AP, 0U);
    }

    /* Rotate the PIN every 5 minutes (or when the previous deadline elapsed). */
    if ((0U == s_qr_pin) || ((int32_t) (now - s_qr_deadline) >= 0))
    {
        ui_qr_new_pin();
        now = lv_tick_get();
    }

    left_ms = s_qr_deadline - now;
    secs    = (left_ms + 999U) / 1000U;
    if (secs > (UI_QR_PIN_LIFETIME_MS / 1000U))
    {
        secs = UI_QR_PIN_LIFETIME_MS / 1000U;
    }

    (void) snprintf(buff, sizeof(buff), "PIN %04u", (unsigned int) s_qr_pin);
    ui_set_text(objects.qr_screen_pbadge, buff);
    ui_set_text_color(objects.qr_screen_pbadge, UI_COLOR_GREEN);

    if (wifi_up && ('\0' != s->ip[0]))
    {
        ui_set_text(objects.qr_screen_v0, s->ip);
        ui_set_text_color(objects.qr_screen_v0, UI_COLOR_GREEN);
    }
    else
    {
        ui_set_text(objects.qr_screen_v0, "Not connected");
        ui_set_text_color(objects.qr_screen_v0, UI_COLOR_SLATE);
    }

    ui_set_text(objects.qr_screen_v1, s->webapp_online ? "Scan QR / enter IP" : "Web App not configured");
    ui_set_text_color(objects.qr_screen_v1, s->webapp_online ? UI_COLOR_WHITE : UI_COLOR_GRAY);

    (void) snprintf(buff, sizeof(buff), "%02u:%02u", (unsigned int) (secs / 60U), (unsigned int) (secs % 60U));
    ui_set_text(objects.qr_screen_v2, buff);

    /* Scannable QR: join-our-AP credentials before the link is up, the device URL afterwards. */
    if (NULL != s_qr_widget)
    {
        char content[48];

        if (wifi_up && ('\0' != s->ip[0]))
        {
            (void) snprintf(content, sizeof(content), "http://%s:%u", s->ip, (unsigned int) R_APP_WIFI_TCP_PORT);
        }
        else
        {
            (void) snprintf(content,
                            sizeof(content),
                            "WIFI:T:WPA;S:%s;P:%s;;",
                            R_APP_WIFI_AP_SSID,
                            R_APP_WIFI_AP_PASSWORD);
        }

        if (0 != strcmp(content, s_qr_content))
        {
            (void) lv_qrcode_update(s_qr_widget, content, strlen(content));
            (void) snprintf(s_qr_content, sizeof(s_qr_content), "%s", content);
        }
    }
    ui_set_text_color(objects.qr_screen_v2, (secs <= 30U) ? UI_COLOR_AMBER : UI_COLOR_WHITE);

    ui_bind_hint(SCREEN_ID_QR_SCREEN, objects.qr_screen_hint, s, "New PIN " UI_GLYPH_RIGHT);
}

/***********************************************************************************************************************
 * Private functions: dynamic AI Rules screen (list + editor)
 **********************************************************************************************************************/

/* Ordered selector list for the rule Target field: AI ANY/IDs, X1..X12 (ON/RISE/FALL/OFF), timers,
 * counters, and the cumulative AI product counter (AI COUNT) at the end. */
#define UI_AR_TARGET_AI_COUNT_IDX  (1U + 256U + (4U * R_APP_RULE_INPUT_COUNT) + R_APP_RULE_TIMER_COUNT + R_APP_RULE_INPUT_COUNT)
#define UI_AR_TARGET_TOTAL         (UI_AR_TARGET_AI_COUNT_IDX + 1U)

static uint16_t ui_ar_target_value(uint32_t idx)
{
    if (0U == idx)
    {
        return R_APP_AI_RULE_ID_ANY;
    }
    if (idx < 257U)
    {
        return (uint16_t) (idx - 1U);
    }
    idx -= 257U;
    if (idx < R_APP_RULE_INPUT_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_INPUT_LEVEL + idx);
    }
    idx -= R_APP_RULE_INPUT_COUNT;
    if (idx < R_APP_RULE_INPUT_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_INPUT_RISING + idx);
    }
    idx -= R_APP_RULE_INPUT_COUNT;
    if (idx < R_APP_RULE_INPUT_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_INPUT_FALLING + idx);
    }
    idx -= R_APP_RULE_INPUT_COUNT;
    if (idx < R_APP_RULE_INPUT_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_INPUT_OFF + idx);
    }
    idx -= R_APP_RULE_INPUT_COUNT;
    if (idx < R_APP_RULE_TIMER_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_TIMER + idx);
    }
    idx -= R_APP_RULE_TIMER_COUNT;
    if (idx < R_APP_RULE_INPUT_COUNT)
    {
        return (uint16_t) (R_APP_RULE_TARGET_COUNTER + idx);
    }
    idx -= R_APP_RULE_INPUT_COUNT;
    if (0U == idx)
    {
        return R_APP_RULE_TARGET_AI_COUNT;
    }
    return R_APP_AI_RULE_ID_ANY;
}

static uint32_t ui_ar_target_index(uint16_t target)
{
    if (R_APP_AI_RULE_ID_ANY == target)
    {
        return 0U;
    }
    if (target <= 255U)
    {
        return 1U + (uint32_t) target;
    }
    if ((target >= R_APP_RULE_TARGET_INPUT_LEVEL) &&
        (target < (R_APP_RULE_TARGET_INPUT_LEVEL + R_APP_RULE_INPUT_COUNT)))
    {
        return 257U + (uint32_t) (target - R_APP_RULE_TARGET_INPUT_LEVEL);
    }
    if ((target >= R_APP_RULE_TARGET_INPUT_RISING) &&
        (target < (R_APP_RULE_TARGET_INPUT_RISING + R_APP_RULE_INPUT_COUNT)))
    {
        return 257U + R_APP_RULE_INPUT_COUNT + (uint32_t) (target - R_APP_RULE_TARGET_INPUT_RISING);
    }
    if ((target >= R_APP_RULE_TARGET_INPUT_FALLING) &&
        (target < (R_APP_RULE_TARGET_INPUT_FALLING + R_APP_RULE_INPUT_COUNT)))
    {
        return 257U + (2U * R_APP_RULE_INPUT_COUNT) + (uint32_t) (target - R_APP_RULE_TARGET_INPUT_FALLING);
    }
    if ((target >= R_APP_RULE_TARGET_INPUT_OFF) &&
        (target < (R_APP_RULE_TARGET_INPUT_OFF + R_APP_RULE_INPUT_COUNT)))
    {
        return 257U + (3U * R_APP_RULE_INPUT_COUNT) + (uint32_t) (target - R_APP_RULE_TARGET_INPUT_OFF);
    }
    if ((target >= R_APP_RULE_TARGET_TIMER) &&
        (target < (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT)))
    {
        return 257U + (4U * R_APP_RULE_INPUT_COUNT) + (uint32_t) (target - R_APP_RULE_TARGET_TIMER);
    }
    if ((target >= R_APP_RULE_TARGET_COUNTER) &&
        (target < (R_APP_RULE_TARGET_COUNTER + R_APP_RULE_INPUT_COUNT)))
    {
        return 257U + (4U * R_APP_RULE_INPUT_COUNT) + R_APP_RULE_TIMER_COUNT +
               (uint32_t) (target - R_APP_RULE_TARGET_COUNTER);
    }
    if (R_APP_RULE_TARGET_AI_COUNT == target)
    {
        return UI_AR_TARGET_AI_COUNT_IDX;
    }
    return 0U;
}

static void ui_ar_target_text(uint16_t id, char * buf, size_t cap)
{
    static char const * const timer_names[R_APP_RULE_TIMER_COUNT] =
    {
        "Timer 1 s", "Timer 2 s", "Timer 5 s", "Timer 10 s", "Timer 30 s", "Timer 60 s"
    };

    if (R_APP_AI_RULE_ID_ANY == id)
    {
        (void) snprintf(buf, cap, "Any AI target");
    }
    else if (id <= 255U)
    {
        if (0U == id)
        {
            (void) snprintf(buf, cap, "AI Unknown (ID 0)");
        }
        else
        {
            (void) snprintf(buf, cap, "AI ID %u", (unsigned int) id);
        }
    }
    else if ((id >= R_APP_RULE_TARGET_INPUT_LEVEL) &&
             (id < (R_APP_RULE_TARGET_INPUT_OFF + R_APP_RULE_INPUT_COUNT)))
    {
        uint32_t const ch = (uint32_t) (id & 0x00FFU) + 1U;

        if (id < R_APP_RULE_TARGET_INPUT_RISING)
        {
            (void) snprintf(buf, cap, "Input X%u ON", (unsigned int) ch);
        }
        else if (id < R_APP_RULE_TARGET_INPUT_FALLING)
        {
            (void) snprintf(buf, cap, "Input X%u rising", (unsigned int) ch);
        }
        else if (id < R_APP_RULE_TARGET_INPUT_OFF)
        {
            (void) snprintf(buf, cap, "Input X%u falling", (unsigned int) ch);
        }
        else
        {
            (void) snprintf(buf, cap, "Input X%u OFF", (unsigned int) ch);
        }
    }
    else if ((id >= R_APP_RULE_TARGET_TIMER) && (id < (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT)))
    {
        (void) snprintf(buf, cap, "%s", timer_names[id - R_APP_RULE_TARGET_TIMER]);
    }
    else if ((id >= R_APP_RULE_TARGET_COUNTER) && (id < (R_APP_RULE_TARGET_COUNTER + R_APP_RULE_INPUT_COUNT)))
    {
        (void) snprintf(buf, cap, "Counter X%u edges", (unsigned int) (id - R_APP_RULE_TARGET_COUNTER + 1U));
    }
    else if (R_APP_RULE_TARGET_AI_COUNT == id)
    {
        (void) snprintf(buf, cap, "AI product count");
    }
    else
    {
        (void) snprintf(buf, cap, "Invalid target");
    }
}

static char const * ui_ar_cmp_text(uint8_t op)
{
    switch ((r_rule_cmp_t) op)
    {
        case R_RULE_CMP_GT: return ">";
        case R_RULE_CMP_LT: return "<";
        case R_RULE_CMP_EQ: return "=";
        case R_RULE_CMP_GE: return ">=";
        case R_RULE_CMP_LE: return "<=";
        case R_RULE_CMP_NONE:
        case R_RULE_CMP_COUNT:
        default:            return "None";
    }
}

/* First visible editor field when the 21-field editor scrolls inside the shared 6-row window. */
static uint32_t ui_ar_field_top(uint8_t field)
{
    uint32_t top = 0U;

    if ((uint32_t) field >= UI_AR_VISIBLE_ROWS)
    {
        top = (uint32_t) field - (UI_AR_VISIBLE_ROWS - 1U);
    }
    if (top > (UI_AR_FIELD_COUNT - UI_AR_VISIBLE_ROWS))
    {
        top = UI_AR_FIELD_COUNT - UI_AR_VISIBLE_ROWS;
    }
    return top;
}

static void ui_ar_target_short(uint16_t id, char * buf, size_t cap)
{
    if (R_APP_AI_RULE_ID_ANY == id)
    {
        (void) snprintf(buf, cap, "ANY");
    }
    else if (id <= 255U)
    {
        if (0U == id)
        {
            (void) snprintf(buf, cap, "ID0");
        }
        else
        {
            (void) snprintf(buf, cap, "ID%u", (unsigned int) id);
        }
    }
    else if ((id >= R_APP_RULE_TARGET_INPUT_LEVEL) &&
             (id < (R_APP_RULE_TARGET_INPUT_OFF + R_APP_RULE_INPUT_COUNT)))
    {
        char const * const suffix = (id < R_APP_RULE_TARGET_INPUT_RISING)  ? " ON" :
                                    (id < R_APP_RULE_TARGET_INPUT_FALLING) ? " RISE" :
                                    (id < R_APP_RULE_TARGET_INPUT_OFF)     ? " FALL" : " OFF";

        (void) snprintf(buf, cap, "X%u%s",
                        (unsigned int) ((id & 0x00FFU) + 1U),
                        suffix);
    }
    else if ((id >= R_APP_RULE_TARGET_TIMER) && (id < (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT)))
    {
        static uint16_t const secs[R_APP_RULE_TIMER_COUNT] = { 1U, 2U, 5U, 10U, 30U, 60U };

        (void) snprintf(buf, cap, "TMR %us", (unsigned int) secs[id - R_APP_RULE_TARGET_TIMER]);
    }
    else if ((id >= R_APP_RULE_TARGET_COUNTER) && (id < (R_APP_RULE_TARGET_COUNTER + R_APP_RULE_INPUT_COUNT)))
    {
        (void) snprintf(buf, cap, "CNT X%u", (unsigned int) (id - R_APP_RULE_TARGET_COUNTER + 1U));
    }
    else if (R_APP_RULE_TARGET_AI_COUNT == id)
    {
        (void) snprintf(buf, cap, "AI CNT");
    }
    else
    {
        (void) snprintf(buf, cap, "?");
    }
}

static void ui_refresh_ai_rules(r_app_snapshot_t const * s)
{
    r_ai_info_t const * ai    = (s->ai_count > 0U) ? &s->ai[0] : NULL;
    char const *        ai_state_text = "NOT CONFIGURED";
    uint32_t            ai_state_color = UI_COLOR_GRAY;
    uint32_t            enabled_count = 0U;
    uint32_t            i;
    char                buff[64];
    char                tail[32];
    char                dur[16];
    char                trig[16];

    if (NULL != ai)
    {
        if (!ai->enabled)
        {
            ai_state_text  = "DISABLED";
            ai_state_color = UI_COLOR_GRAY;
        }
        else
        {
            switch (ai->state)
            {
                case AI_CONNECTED:
                {
                    ai_state_text  = "CONNECTED";
                    ai_state_color = UI_COLOR_GREEN;
                    break;
                }
                case AI_CONNECTING:
                {
                    ai_state_text  = "CONNECTING";
                    ai_state_color = UI_COLOR_AMBER;
                    break;
                }
                case AI_OFFLINE:
                {
                    ai_state_text  = "OFFLINE";
                    ai_state_color = UI_COLOR_RED;
                    break;
                }
                case AI_NOT_CONFIGURED:
                default:
                {
                    ai_state_text  = "NOT CONFIGURED";
                    ai_state_color = UI_COLOR_GRAY;
                    break;
                }
            }
        }
    }

    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        if (s->ai_rule[i].enabled)
        {
            enabled_count++;
        }
    }

    if (!s_ar_edit)
    {
        uint8_t top = 0U;

        ui_set_text(s_ar_ptitle, s->dirty_program ? "AI RULES *" : "AI RULES");
        ui_set_text_color(s_ar_ptitle, s->dirty_program ? UI_COLOR_AMBER : UI_COLOR_WHITE);
        (void) snprintf(buff, sizeof(buff), "%u/%u ENABLED",
                        (unsigned int) enabled_count, (unsigned int) R_APP_MAX_AI_RULES);
        ui_set_text(s_ar_pbadge, buff);
        ui_set_text_color(s_ar_pbadge, (enabled_count > 0U) ? UI_COLOR_GREEN : UI_COLOR_SLATE);

        if (NULL == ai)
        {
            ui_set_text(s_ar_info, "No AI module configured");
            ui_set_text_color(s_ar_info, UI_COLOR_GRAY);
        }
        else if (!ai->enabled)
        {
            ui_set_text(s_ar_info, "AI disabled - rules inactive");
            ui_set_text_color(s_ar_info, UI_COLOR_GRAY);
        }
        else if (AI_CONNECTED == ai->state)
        {
            (void) snprintf(buff, sizeof(buff), "Targets: %u  Unknown: %u  ID map ready",
                            (unsigned int) ai->detect_count,
                            (unsigned int) ai->detect_id_count[0]);
            ui_set_text(s_ar_info, buff);
            ui_set_text_color(s_ar_info, UI_COLOR_SLATE);
        }
        else
        {
            (void) snprintf(buff, sizeof(buff), "AI %s - rules inactive", ai_state_text);
            ui_set_text(s_ar_info, buff);
            ui_set_text_color(s_ar_info, ai_state_color);
        }

        if (s_ar_sel >= UI_AR_VISIBLE_ROWS)
        {
            top = (uint8_t) ((uint32_t) s_ar_sel - (UI_AR_VISIBLE_ROWS - 1U));
        }
        if (top > (uint8_t) (R_APP_MAX_AI_RULES - UI_AR_VISIBLE_ROWS))
        {
            top = (uint8_t) (R_APP_MAX_AI_RULES - UI_AR_VISIBLE_ROWS);
        }
        s_ar_top = top;

        for (i = 0U; i < UI_AR_VISIBLE_ROWS; i++)
        {
            uint32_t const idx = (uint32_t) s_ar_top + i;

            if (idx >= R_APP_MAX_AI_RULES)
            {
                ui_set_hidden(s_ar_rows[i], true);
                continue;
            }

            {
                r_ai_rule_t const * rule = &s->ai_rule[idx];
                bool const enabled = rule->enabled;
                bool const active  = enabled && (0U != (s->ai_rule_active_mask & (uint8_t) (1U << idx)));
                uint32_t const  label_color = active ? UI_COLOR_GREEN :
                                              (enabled ? UI_COLOR_WHITE : UI_COLOR_GRAY);

                ui_set_hidden(s_ar_rows[i], false);
                ui_row_select(s_ar_rows[i], (idx == (uint32_t) s_ar_sel));

                ui_ar_target_short(rule->match_id, trig, sizeof(trig));
                {
                    uint32_t and_count = 0U;
                    uint32_t b;
                    uint16_t m = rule->and_mask;

                    for (b = 0U; b < R_APP_RULE_INPUT_COUNT; b++)
                    {
                        if (0U != (m & (uint16_t) (1U << b)))
                        {
                            and_count++;
                        }
                    }
                    if (R_RULE_CMP_NONE != (r_rule_cmp_t) rule->compare_op)
                    {
                        (void) snprintf(buff, sizeof(buff), "#%u %s %s%u",
                                        (unsigned int) idx, trig,
                                        ui_ar_cmp_text(rule->compare_op),
                                        (unsigned int) rule->compare_value);
                    }
                    else
                    {
                        (void) snprintf(buff, sizeof(buff), "#%u %s>=%u",
                                        (unsigned int) idx, trig,
                                        (unsigned int) ((rule->min_count > 0U) ? rule->min_count : 1U));
                    }
                    if ((and_count > 0U) && (strlen(buff) < (sizeof(buff) - 6U)))
                    {
                        size_t const pos = strlen(buff);
                        (void) snprintf(&buff[pos], sizeof(buff) - pos, " &%u", (unsigned int) and_count);
                    }
                }
                ui_set_text(s_ar_la[i], buff);
                ui_set_text_color(s_ar_la[i], label_color);

                if (R_AI_RULE_ACTION_PULSE == rule->action)
                {
                    ui_rd_pulse_text(rule->pulse_ms, dur, sizeof(dur));
                    (void) snprintf(tail, sizeof(tail), "R%u Pulse %s",
                                    (unsigned int) (rule->relay + 1U), dur);
                }
                else
                {
                    (void) snprintf(tail, sizeof(tail), "R%u Follow",
                                    (unsigned int) (rule->relay + 1U));
                }
                if (!enabled)
                {
                    (void) snprintf(buff, sizeof(buff), "OFF %.24s", tail);
                }
                else
                {
                    (void) snprintf(buff, sizeof(buff), "%s", tail);
                }
                ui_set_text(s_ar_lb[i], buff);
                ui_set_text_color(s_ar_lb[i], label_color);
            }
        }

        ui_set_text(s_ar_soft, UI_GLYPH_LEFT " AI Actions");
        ui_set_text_color(s_ar_soft, UI_COLOR_FOOTER);
        if ((s->toast_ms > 0U) && ('\0' != s->toast[0]))
        {
            ui_set_text(s_ar_hint, s->toast);
            ui_set_text_color(s_ar_hint, UI_COLOR_TOAST);
        }
        else
        {
            ui_set_text(s_ar_hint, "SELECT: Edit");
            ui_set_text_color(s_ar_hint, UI_COLOR_HINT);
        }
    }
    else
    {
        static char const * const labels[UI_AR_FIELD_COUNT] =
        {
            "Enabled", "Target", "Min / Preset", "Compare", "Compare val", "Relay", "Action",
            "Pulse / Time", "Retentive",
            "AND X1", "AND X2", "AND X3", "AND X4", "AND X5", "AND X6",
            "AND X7", "AND X8", "AND X9", "AND X10", "AND X11", "AND X12"
        };
        uint32_t const rule_idx = (s_ar_sel < R_APP_MAX_AI_RULES) ? (uint32_t) s_ar_sel : 0U;
        r_ai_rule_t const * rule = &s->ai_rule[rule_idx];
        bool const live = (0U != (s->ai_rule_active_mask & (uint8_t) (1U << rule_idx)));
        uint32_t const top = ui_ar_field_top(s_ar_field);

        (void) snprintf(buff, sizeof(buff), "RULE #%u%s", (unsigned int) rule_idx,
                        s->dirty_program ? " *" : "");
        ui_set_text(s_ar_ptitle, buff);
        ui_set_text_color(s_ar_ptitle, s->dirty_program ? UI_COLOR_AMBER : UI_COLOR_WHITE);
        ui_set_text(s_ar_pbadge, rule->enabled ? "ENABLED" : "DISABLED");
        ui_set_text_color(s_ar_pbadge, rule->enabled ? UI_COLOR_GREEN : UI_COLOR_GRAY);

        (void) snprintf(buff, sizeof(buff), "Live: %s  AI: %s",
                        live ? "MATCH" : "--", ai_state_text);
        ui_set_text(s_ar_info, buff);
        ui_set_text_color(s_ar_info, live ? UI_COLOR_GREEN : ai_state_color);

        for (i = 0U; i < UI_AR_VISIBLE_ROWS; i++)
        {
            uint32_t const f = top + i;
            uint32_t       val_color = UI_COLOR_WHITE;

            if (f >= UI_AR_FIELD_COUNT)
            {
                ui_set_hidden(s_ar_rows[i], true);
                continue;
            }
            ui_set_hidden(s_ar_rows[i], false);
            ui_row_select(s_ar_rows[i], (f == (uint32_t) s_ar_field));
            ui_set_text(s_ar_la[i], labels[f]);
            ui_set_text_color(s_ar_la[i], UI_COLOR_SLATE);

            switch (f)
            {
                case 0U:
                {
                    (void) snprintf(buff, sizeof(buff), "%s", rule->enabled ? "ON" : "OFF");
                    val_color = rule->enabled ? UI_COLOR_GREEN : UI_COLOR_GRAY;
                    break;
                }
                case 1U:
                {
                    ui_ar_target_text(rule->match_id, buff, sizeof(buff));
                    break;
                }
                case 2U:
                {
                    (void) snprintf(buff, sizeof(buff), "%u",
                                    (unsigned int) ((rule->min_count > 0U) ? rule->min_count : 1U));
                    break;
                }
                case 3U:
                {
                    (void) snprintf(buff, sizeof(buff), "%s", ui_ar_cmp_text(rule->compare_op));
                    val_color = (R_RULE_CMP_NONE == (r_rule_cmp_t) rule->compare_op) ? UI_COLOR_GRAY : UI_COLOR_AMBER;
                    break;
                }
                case 4U:
                {
                    if (R_RULE_CMP_NONE == (r_rule_cmp_t) rule->compare_op)
                    {
                        (void) snprintf(buff, sizeof(buff), "-");
                        val_color = UI_COLOR_GRAY;
                    }
                    else
                    {
                        (void) snprintf(buff, sizeof(buff), "%u", (unsigned int) rule->compare_value);
                    }
                    break;
                }
                case 5U:
                {
                    (void) snprintf(buff, sizeof(buff), "R%u %.16s",
                                    (unsigned int) (rule->relay + 1U),
                                    s->relay_name[rule->relay % R_APP_RELAY_COUNT]);
                    break;
                }
                case 6U:
                {
                    (void) snprintf(buff, sizeof(buff), "%s",
                                    (R_AI_RULE_ACTION_PULSE == rule->action) ? "Pulse (edge)" : "Follow (hold)");
                    break;
                }
                case 7U:
                {
                    if ((R_AI_RULE_ACTION_PULSE == rule->action) ||
                        ((rule->match_id >= R_APP_RULE_TARGET_TIMER) &&
                         (rule->match_id < (uint16_t) (R_APP_RULE_TARGET_TIMER + R_APP_RULE_TIMER_COUNT))))
                    {
                        ui_rd_pulse_text(rule->pulse_ms, buff, sizeof(buff));
                    }
                    else
                    {
                        (void) snprintf(buff, sizeof(buff), "-");
                        val_color = UI_COLOR_GRAY;
                    }
                    break;
                }
                case 8U:
                {
                    (void) snprintf(buff, sizeof(buff), "%s", rule->retentive ? "ON" : "OFF");
                    val_color = rule->retentive ? UI_COLOR_GREEN : UI_COLOR_GRAY;
                    break;
                }
                default:
                {
                    uint32_t const bit = f - UI_AR_AND_BASE;
                    bool const on = (0U != (rule->and_mask & (uint16_t) (1U << bit)));

                    (void) snprintf(buff, sizeof(buff), "%s", on ? "ON" : "OFF");
                    val_color = on ? UI_COLOR_GREEN : UI_COLOR_GRAY;
                    break;
                }
            }
            ui_set_text(s_ar_lb[i], buff);
            ui_set_text_color(s_ar_lb[i], val_color);
        }

        ui_set_text(s_ar_soft, UI_GLYPH_LEFT " Rules");
        ui_set_text_color(s_ar_soft, UI_COLOR_FOOTER);
        if ((s->toast_ms > 0U) && ('\0' != s->toast[0]))
        {
            ui_set_text(s_ar_hint, s->toast);
            ui_set_text_color(s_ar_hint, UI_COLOR_TOAST);
        }
        else
        {
            ui_set_text(s_ar_hint, "OK: +1");
            ui_set_text_color(s_ar_hint, UI_COLOR_HINT);
        }
    }
}

/***********************************************************************************************************************
 * Private functions: dynamic Program/Storage screen (D1-UI-003)
 **********************************************************************************************************************/

static void ui_refresh_storage(r_app_snapshot_t const * s)
{
    static char const * const labels[UI_ST_ROW_COUNT] =
    {
        "Program edits", "Settings edits", "Save Program", "Save Settings", "Load Config", "Storage status"
    };
    char     buff[64];
    char     slot_buff[32];
    bool const dirty = s->dirty_program || s->dirty_settings;
    uint32_t i;

    ui_set_text(s_st_ptitle, "PROGRAM / STORAGE");
    ui_set_text_color(s_st_ptitle, UI_COLOR_WHITE);
    ui_set_text(s_st_pbadge, dirty ? "UNSAVED" : "SAVED");
    ui_set_text_color(s_st_pbadge, dirty ? UI_COLOR_AMBER : UI_COLOR_GREEN);

    if (!s->storage_ready)
    {
        ui_set_text(s_st_info, "Storage offline - save disabled");
        ui_set_text_color(s_st_info, UI_COLOR_RED);
    }
    else if ((R_APP_STORAGE_SLOT_NONE != s->prog_save_slot) ||
             (R_APP_STORAGE_SLOT_NONE != s->settings_save_slot))
    {
        char pseq[12];
        char sseq[12];

        if (R_APP_STORAGE_SLOT_NONE != s->prog_save_slot)
        {
            (void) snprintf(pseq, sizeof(pseq), "%c#%lu",
                            (0U == s->prog_save_slot) ? 'A' : 'B',
                            (unsigned long) s->prog_save_seq);
        }
        else
        {
            (void) snprintf(pseq, sizeof(pseq), "-");
        }
        if (R_APP_STORAGE_SLOT_NONE != s->settings_save_slot)
        {
            (void) snprintf(sseq, sizeof(sseq), "%c#%lu",
                            (0U == s->settings_save_slot) ? 'A' : 'B',
                            (unsigned long) s->settings_save_seq);
        }
        else
        {
            (void) snprintf(sseq, sizeof(sseq), "-");
        }
        (void) snprintf(buff, sizeof(buff), "P:%s S:%s  %s", pseq, sseq,
                        (R_APP_SAVE_PENDING == s->save_state) ? "SAVING..." : s->save_status);
        ui_set_text(s_st_info, buff);
        ui_set_text_color(s_st_info, (R_APP_SAVE_PENDING == s->save_state) ? UI_COLOR_AMBER : UI_COLOR_SLATE);
    }
    else if ('\0' != s->save_status[0])
    {
        ui_set_text(s_st_info, s->save_status);
        ui_set_text_color(s_st_info, UI_COLOR_SLATE);
    }
    else
    {
        ui_set_text(s_st_info, "Flash ready - no saved config");
        ui_set_text_color(s_st_info, UI_COLOR_SLATE);
    }

    if ((R_APP_STORAGE_SLOT_NONE != s->prog_save_slot) ||
        (R_APP_STORAGE_SLOT_NONE != s->settings_save_slot))
    {
        (void) snprintf(slot_buff, sizeof(slot_buff), "P:%c S:%c",
                        (R_APP_STORAGE_SLOT_NONE == s->prog_save_slot) ? '-' :
                            ((0U == s->prog_save_slot) ? 'A' : 'B'),
                        (R_APP_STORAGE_SLOT_NONE == s->settings_save_slot) ? '-' :
                            ((0U == s->settings_save_slot) ? 'A' : 'B'));
    }
    else
    {
        (void) snprintf(slot_buff, sizeof(slot_buff), "No saved config");
    }

    for (i = 0U; i < UI_ST_ROW_COUNT; i++)
    {
        uint32_t val_color = UI_COLOR_WHITE;

        ui_row_select(s_st_rows[i], (i == (uint32_t) s_st_sel));
        ui_set_text(s_st_la[i], labels[i]);
        ui_set_text_color(s_st_la[i], UI_COLOR_WHITE);

        switch (i)
        {
            case 0U:
            {
                ui_set_text(s_st_lb[i], s->dirty_program ? "UNSAVED *" : "SAVED");
                val_color = s->dirty_program ? UI_COLOR_AMBER : UI_COLOR_GREEN;
                break;
            }
            case 1U:
            {
                ui_set_text(s_st_lb[i], s->dirty_settings ? "UNSAVED *" : "SAVED");
                val_color = s->dirty_settings ? UI_COLOR_AMBER : UI_COLOR_GREEN;
                break;
            }
            case 2U:
            case 3U:
            {
                ui_set_text(s_st_lb[i], "OK " UI_GLYPH_RIGHT);
                val_color = s->storage_ready ? UI_COLOR_GREEN : UI_COLOR_GRAY;
                break;
            }
            case 4U:
            {
                ui_set_text(s_st_lb[i], slot_buff);
                val_color = s->storage_ready ? UI_COLOR_WHITE : UI_COLOR_GRAY;
                break;
            }
            default:
            {
                ui_set_text(s_st_lb[i], ('\0' != s->save_status[0]) ? s->save_status : "--");
                val_color = (R_APP_SAVE_ERROR == s->save_state) ? UI_COLOR_RED :
                            (R_APP_SAVE_OK == s->save_state) ? UI_COLOR_GREEN : UI_COLOR_SLATE;
                break;
            }
        }
        ui_set_text_color(s_st_lb[i], val_color);
    }

    ui_set_text(s_st_soft, UI_GLYPH_LEFT " Settings");
    ui_set_text_color(s_st_soft, UI_COLOR_FOOTER);
    if ((s->toast_ms > 0U) && ('\0' != s->toast[0]))
    {
        ui_set_text(s_st_hint, s->toast);
        ui_set_text_color(s_st_hint, UI_COLOR_TOAST);
    }
    else
    {
        ui_set_text(s_st_hint, "OK: Run");
        ui_set_text_color(s_st_hint, UI_COLOR_HINT);
    }
}

/***********************************************************************************************************************
 * Private functions: navigation and actions
 **********************************************************************************************************************/

typedef enum e_ui_dir
{
    UI_DIR_UP = 0,
    UI_DIR_DOWN,
    UI_DIR_LEFT,
    UI_DIR_RIGHT
} ui_dir_t;

static lv_obj_t * ui_screen_root(enum ScreensEnum id)
{
    switch (id)
    {
        case SCREEN_ID_MAIN_MENU:      return objects.main_menu;
        case SCREEN_ID_HOME:           return objects.home;
        case SCREEN_ID_PROGRAMS:       return objects.programs;
        case SCREEN_ID_PROGRAM_DETAIL: return objects.program_detail;
        case SCREEN_ID_PROGRAM_ACTIONS:return objects.program_actions;
        case SCREEN_ID_AI_MODULES:     return objects.ai_modules;
        case SCREEN_ID_AI_DETAIL:      return objects.ai_detail;
        case SCREEN_ID_AI_ACTIONS:     return objects.ai_actions;
        case SCREEN_ID_RELAY_CONTROL:  return objects.relay_control;
        case SCREEN_ID_RELAY_SCHEDULE: return objects.relay_schedule;
        case SCREEN_ID_STATUS_SYSTEM:  return objects.status_system;
        case SCREEN_ID_STATUS_NETWORK: return objects.status_network;
        case SCREEN_ID_STATUS_DIAG:    return objects.status_diag;
        case SCREEN_ID_SETTINGS:       return objects.settings;
        case SCREEN_ID_QR_SCREEN:      return objects.qr_screen;
        default:                       return NULL;
    }
}

/* Instant EEZ screen switch: loadScreen() in generated ui.c starts a 200 ms fade that redraws the whole
 * 320x240 panel each frame; the adapter loads the exact same screen root with lv_scr_load() instead. */
static void ui_load_eez_screen(enum ScreensEnum id)
{
    lv_obj_t * root = ui_screen_root(id);

    if (NULL != root)
    {
        lv_scr_load(root);
    }
}

static void ui_goto(enum ScreensEnum id)
{
    bool const from_details = s_rd_active;
    bool const from_ar      = s_ar_active;
    bool const from_st      = s_st_active;

    if (((uint32_t) id < (uint32_t) SCREEN_ID_MAIN_MENU) || ((uint32_t) id > (uint32_t) _SCREEN_ID_LAST))
    {
        return;
    }

    s_rd_active = false;
    s_ar_active = false;
    s_ar_edit   = false;
    s_st_active = false;

    if ((s_screen != id) || from_details || from_ar || from_st)
    {
        s_screen = id;
        ui_load_eez_screen(id);
    }

    /* Reset the screen-local cursor / view state every time the screen is entered. */
    switch (id)
    {
        case SCREEN_ID_HOME:
        {
            s_sel = 0U;
            break;
        }

        case SCREEN_ID_MAIN_MENU:
        {
            s_menu_sel = 0U;
            break;
        }

        case SCREEN_ID_PROGRAMS:
        {
            s_sel = 0U;
            break;
        }

        case SCREEN_ID_PROGRAM_ACTIONS:
        {
            s_sel = 0U;
            break;
        }

        case SCREEN_ID_AI_ACTIONS:
        {
            s_sel              = 0U;
            s_ai_forget_armed  = false;
            break;
        }

        case SCREEN_ID_RELAY_CONTROL:
        {
            s_relay_sel = 0U;
            break;
        }

        case SCREEN_ID_RELAY_SCHEDULE:
        {
            s_sched_row   = 0U;
            s_sched_day   = 0U;
            s_sched_field = 0U;
            break;
        }

        case SCREEN_ID_STATUS_DIAG:
        {
            s_diag_view = UI_DIAG_MAIN;
            s_diag_page = 0U;
            s_sel       = 0U;
            break;
        }

        case SCREEN_ID_SETTINGS:
        {
            s_set_view = UI_SET_LIST;
            s_set_ret  = 0U;
            s_sel      = 0U;
            s_confirm  = UI_CONFIRM_NONE;
            break;
        }

        case SCREEN_ID_QR_SCREEN:
        {
            s_qr_pin  = 0U;
            s_qr_kick = false;
            break;
        }

        default:
        {
            break;
        }
    }

    s_hw_focus = false;
    R_UI_Adapter_Refresh();
}

static void ui_settings_to_list(void)
{
    s_set_view = UI_SET_LIST;
    s_sel      = s_set_ret;
    s_confirm  = UI_CONFIRM_NONE;
    R_UI_Adapter_Refresh();
}

static void ui_open_tile(uint8_t idx)
{
    static enum ScreensEnum const map[6] =
    {
        SCREEN_ID_HOME, SCREEN_ID_PROGRAMS, SCREEN_ID_AI_MODULES,
        SCREEN_ID_RELAY_CONTROL, SCREEN_ID_STATUS_SYSTEM, SCREEN_ID_SETTINGS
    };

    if (idx < 6U)
    {
        s_menu_sel = idx;
        ui_goto(map[idx]);
    }
}

static void ui_home_shortcut(uint8_t idx)
{
    static enum ScreensEnum const map[5] =
    {
        SCREEN_ID_PROGRAMS, SCREEN_ID_AI_MODULES, SCREEN_ID_RELAY_CONTROL,
        SCREEN_ID_STATUS_NETWORK, SCREEN_ID_STATUS_DIAG
    };

    if (idx < 5U)
    {
        ui_goto(map[idx]);
    }
}

static void ui_programs_open(uint8_t idx)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t n;

    if (NULL == s)
    {
        return;
    }

    n = (uint32_t) s->prog_count;
    if (n > R_APP_MAX_PROGRAMS)
    {
        n = R_APP_MAX_PROGRAMS;
    }
    if (0U == n)
    {
        return;
    }
    if ((uint32_t) idx >= n)
    {
        idx = 0U;
    }

    (void) R_APP_Runtime_SelectProgram(idx);
    ui_goto(SCREEN_ID_PROGRAM_DETAIL);
}

static void ui_ai_open(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();

    if ((NULL == s) || (0U == s->ai_count))
    {
        return;
    }

    (void) R_APP_Runtime_SelectAi(0U);
    ui_goto(SCREEN_ID_AI_DETAIL);
}

static void ui_prog_act(uint8_t idx)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t prog;

    if (NULL == s)
    {
        return;
    }
    prog = (uint32_t) s->prog_selected;

    switch (idx)
    {
        case 0U: (void) R_APP_Runtime_PostCommand(R_APP_CMD_PROGRAM_START, prog); break;
        case 1U: (void) R_APP_Runtime_PostCommand(R_APP_CMD_PROGRAM_STOP, prog); break;
        case 2U: (void) R_APP_Runtime_PostCommand(R_APP_CMD_PROGRAM_TOGGLE_ENABLE, prog); break;
        default: break;
    }
}

/* Cycle the HuskyLens algorithm (0..6) of the selected AI module: tap the model row (+1) or hardware LEFT/RIGHT. */
static void ui_ai_model_step(int32_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t                 ai;
    uint32_t                 cur;
    uint32_t                 next;

    if ((NULL == s) || (0U == s->ai_count))
    {
        return;
    }
    ai  = ((uint32_t) s->ai_selected < (uint32_t) s->ai_count) ? (uint32_t) s->ai_selected : 0U;
    cur = (uint32_t) s->ai[ai].algorithm;
    if (cur > 6U)
    {
        cur = 0U;
    }
    next = (cur + ((dir > 0) ? 1U : 6U)) % 7U;
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_SET_ALGORITHM, R_APP_AI_ALGO_PACK(ai, next));
}

static void ui_ai_act(uint8_t idx)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t ai;

    if (NULL == s)
    {
        return;
    }
    ai = (uint32_t) s->ai_selected;

    switch (idx)
    {
        case 0U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_TEST, ai);
            break;
        }
        case 1U:
        {
            ui_open_ai_rules();
            break;
        }
        case 2U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_RECONNECT, ai);
            break;
        }
        case 3U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_TOGGLE_ENABLE, ai);
            break;
        }
        case 4U:
        {
            /* Learn the currently visible target under the next free ID (runtime tracks it). */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_LEARN, 0U);
            break;
        }
        case 5U:
        {
            /* Forget is destructive: require a second tap within the confirm window. */
            uint32_t const now = lv_tick_get();

            if (!s_ai_forget_armed || ((int32_t) (now - s_ai_forget_until) >= 0))
            {
                s_ai_forget_armed = true;
                s_ai_forget_until = now + UI_CONFIRM_TIMEOUT_MS;
                R_APP_Runtime_ShowToast("Tap again to confirm");
            }
            else
            {
                s_ai_forget_armed = false;
                (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_FORGET, ai);
            }
            break;
        }
        default:
        {
            break;
        }
    }
}

/***********************************************************************************************************************
 * Private functions: Relay Details actions (dynamic screen)
 **********************************************************************************************************************/

static void ui_open_relay_details(uint8_t ch)
{
    if (NULL == s_rd_screen)
    {
        return;
    }

    if (ch >= R_APP_RELAY_COUNT)
    {
        ch = 0U;
    }

    s_rd_channel = ch;
    s_relay_sel  = ch;
    s_rd_sel     = 0U;
    s_hw_focus   = false;
    s_rd_active  = true;
    lv_scr_load(s_rd_screen);
    R_UI_Adapter_Refresh();
}

static void ui_rd_back(void)
{
    uint8_t const ch = s_rd_channel;

    ui_goto(SCREEN_ID_RELAY_CONTROL);
    s_relay_sel = ch;
    R_UI_Adapter_Refresh();
}

static void ui_rd_set_relay(bool on)
{
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_MANUAL,
                                     R_APP_CMD_ARG_RELAY((uint32_t) s_rd_channel, on));
}

static void ui_rd_toggle_relay(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    bool on;

    if (NULL == s)
    {
        return;
    }
    on = (0U == (s->relay_mask & (uint8_t) (1U << s_rd_channel)));
    ui_rd_set_relay(on);
}

static void ui_rd_set_safe(bool safe_on)
{
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_SAFE_SET,
                                     R_APP_CMD_ARG_RELAY((uint32_t) s_rd_channel, safe_on));
}

static void ui_rd_toggle_safe(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    bool safe_on;

    if (NULL == s)
    {
        return;
    }
    safe_on = (0U == (s->relay_safe_mask & (uint8_t) (1U << s_rd_channel)));
    ui_rd_set_safe(safe_on);
}

static void ui_rd_set_safety(bool active)
{
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_SAFETY_SET, active ? 1U : 0U);
}

static void ui_rd_toggle_safety(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();

    if (NULL == s)
    {
        return;
    }
    ui_rd_set_safety(!s->safety_active);
}

static void ui_rd_pulse(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t dur;

    if (NULL == s)
    {
        return;
    }
    dur = (0U != s->relay_pulse_ms[s_rd_channel]) ? s->relay_pulse_ms[s_rd_channel] : s_rd_pulse_presets[0];
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_PULSE,
                                     R_APP_CMD_ARG_PULSE((uint32_t) s_rd_channel, dur));
}

static void ui_rd_pulse_step(int32_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t cur;
    uint32_t idx = 0U;
    uint32_t next;
    uint32_t i;

    if (NULL == s)
    {
        return;
    }

    cur = s->relay_pulse_ms[s_rd_channel];
    for (i = 0U; i < UI_RD_PULSE_PRESET_COUNT; i++)
    {
        if (s_rd_pulse_presets[i] == cur)
        {
            idx = i;
            break;
        }
    }

    if (dir < 0)
    {
        next = (idx + UI_RD_PULSE_PRESET_COUNT - 1U) % UI_RD_PULSE_PRESET_COUNT;
    }
    else
    {
        next = (idx + 1U) % UI_RD_PULSE_PRESET_COUNT;
    }

    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_PULSE_DUR,
                                     R_APP_CMD_ARG_PULSE((uint32_t) s_rd_channel, s_rd_pulse_presets[next]));
}

static void ui_rd_select(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();

    switch (s_rd_sel)
    {
        case 0U:
        {
            ui_rd_toggle_relay();
            break;
        }

        case 4U:
        {
            ui_rd_toggle_safe();
            break;
        }

        case 5U:
        {
            ui_rd_pulse();
            break;
        }

        case 7U:
        {
            if (NULL != s)
            {
                ui_rd_set_safety(!s->safety_active);
            }
            break;
        }

        case 8U:
        {
            ui_nameedit_open_relay(s_rd_channel);
            break;
        }

        default:
        {
            break;
        }
    }
}

static void ui_rd_move(ui_dir_t dir)
{
    if (UI_DIR_UP == dir)
    {
        s_rd_sel = (uint8_t) ((((uint32_t) s_rd_sel) + UI_RD_ROW_COUNT - 1U) % UI_RD_ROW_COUNT);
    }
    else if (UI_DIR_DOWN == dir)
    {
        s_rd_sel = (uint8_t) ((((uint32_t) s_rd_sel) + 1U) % UI_RD_ROW_COUNT);
    }
    else
    {
        bool const right = (UI_DIR_RIGHT == dir);

        switch (s_rd_sel)
        {
            case 0U: ui_rd_set_relay(right); break;
            case 4U: ui_rd_set_safe(right); break;
            case 5U: ui_rd_pulse_step(right ? 1 : -1); break;
            case 7U: ui_rd_set_safety(right); break;
            default: break;
        }
    }

    R_UI_Adapter_Refresh();
}

static void ui_ar_post(uint32_t rule, r_app_ai_rule_field_t field, uint32_t value)
{
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_AI_RULE_SET,
                                     R_APP_AI_RULE_PACK(rule, (uint32_t) field, value));
}

static void ui_open_ai_rules(void)
{
    if (NULL == s_ar_screen)
    {
        return;
    }

    s_ar_active = true;
    s_ar_edit   = false;
    s_ar_sel    = 0U;
    s_ar_top    = 0U;
    s_ar_field  = 0U;
    s_hw_focus  = false;
    lv_scr_load(s_ar_screen);
    R_UI_Adapter_Refresh();
}

static void ui_ar_step_field(int32_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t                 rule_idx;
    r_ai_rule_t const *      rule;
    bool const               inc = (dir > 0);

    if (NULL == s)
    {
        return;
    }

    rule_idx = (s_ar_sel < R_APP_MAX_AI_RULES) ? (uint32_t) s_ar_sel : 0U;
    rule     = &s->ai_rule[rule_idx];

    switch (s_ar_field)
    {
        case 0U:
        {
            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_ENABLED, rule->enabled ? 0U : 1U);
            break;
        }

        case 1U:
        {
            uint32_t const idx  = ui_ar_target_index(rule->match_id);
            uint32_t const next = inc ? ((idx + 1U) % UI_AR_TARGET_TOTAL) :
                                  ((idx + UI_AR_TARGET_TOTAL - 1U) % UI_AR_TARGET_TOTAL);

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_MATCH_ID, ui_ar_target_value(next));
            break;
        }

        case 2U:
        {
            uint32_t cur = (rule->min_count > 0U) ? (uint32_t) rule->min_count : 1U;
            uint32_t next;

            if (cur > R_APP_AI_RULE_MIN_COUNT_MAX)
            {
                cur = R_APP_AI_RULE_MIN_COUNT_MAX;
            }
            next = (((cur - 1U) + (inc ? 1U : (R_APP_AI_RULE_MIN_COUNT_MAX - 1U))) %
                    R_APP_AI_RULE_MIN_COUNT_MAX) + 1U;
            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_MIN_COUNT, next);
            break;
        }

        case 3U:
        {
            uint32_t const cur  = ((uint32_t) rule->compare_op < (uint32_t) R_RULE_CMP_COUNT) ?
                                  (uint32_t) rule->compare_op : 0U;
            uint32_t const next = inc ? ((cur + 1U) % (uint32_t) R_RULE_CMP_COUNT) :
                                  ((cur + (uint32_t) R_RULE_CMP_COUNT - 1U) % (uint32_t) R_RULE_CMP_COUNT);

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_COMPARE_OP, next);
            break;
        }

        case 4U:
        {
            uint32_t const cur  = (uint32_t) rule->compare_value;
            uint32_t const next = inc ? ((cur + 1U) & 0xFFU) : ((cur - 1U) & 0xFFU);

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_COMPARE_VALUE, next);
            break;
        }

        case 5U:
        {
            uint32_t const cur  = (uint32_t) rule->relay % R_APP_RELAY_COUNT;
            uint32_t const next = inc ? ((cur + 1U) % R_APP_RELAY_COUNT) :
                                  ((cur + R_APP_RELAY_COUNT - 1U) % R_APP_RELAY_COUNT);

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_RELAY, next);
            break;
        }

        case 6U:
        {
            uint32_t const next = (R_AI_RULE_ACTION_FOLLOW == rule->action) ?
                                  (uint32_t) R_AI_RULE_ACTION_PULSE : (uint32_t) R_AI_RULE_ACTION_FOLLOW;

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_ACTION, next);
            break;
        }

        case 7U:
        {
            uint32_t idx  = 0U;
            uint32_t i;
            uint32_t next;

            for (i = 0U; i < UI_AR_PULSE_PRESET_COUNT; i++)
            {
                if (s_ar_pulse_presets[i] == rule->pulse_ms)
                {
                    idx = i;
                    break;
                }
            }
            next = inc ? ((idx + 1U) % UI_AR_PULSE_PRESET_COUNT) :
                   ((idx + UI_AR_PULSE_PRESET_COUNT - 1U) % UI_AR_PULSE_PRESET_COUNT);
            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_PULSE_MS, s_ar_pulse_presets[next]);
            break;
        }

        case 8U:
        {
            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_RETENTIVE, rule->retentive ? 0U : 1U);
            break;
        }

        default:
        {
            uint32_t const bit = (uint32_t) s_ar_field - UI_AR_AND_BASE;
            uint16_t const next = (uint16_t) (rule->and_mask ^ (uint16_t) (1U << (bit % UI_AR_AND_COUNT)));

            ui_ar_post(rule_idx, R_APP_AI_RULE_FIELD_AND_MASK, (uint32_t) next);
            break;
        }
    }
}

static void ui_ar_activate(void)
{
    if (!s_ar_active)
    {
        return;
    }

    if (!s_ar_edit)
    {
        s_ar_edit  = true;
        s_ar_field = 0U;
        R_UI_Adapter_Refresh();
        return;
    }

    ui_ar_step_field(1);
    R_UI_Adapter_Refresh();
}

static void ui_ar_back(void)
{
    if (!s_ar_active)
    {
        return;
    }

    if (s_ar_edit)
    {
        s_ar_edit = false;
        R_UI_Adapter_Refresh();
        return;
    }

    ui_goto(SCREEN_ID_AI_ACTIONS);
    s_sel = 1U;
    R_UI_Adapter_Refresh();
}

static void ui_ar_move(ui_dir_t dir)
{
    if (!s_ar_active)
    {
        return;
    }

    if (s_ar_edit)
    {
        if (UI_DIR_UP == dir)
        {
            s_ar_field = (uint8_t) ((((uint32_t) s_ar_field) + UI_AR_FIELD_COUNT - 1U) % UI_AR_FIELD_COUNT);
        }
        else if (UI_DIR_DOWN == dir)
        {
            s_ar_field = (uint8_t) ((((uint32_t) s_ar_field) + 1U) % UI_AR_FIELD_COUNT);
        }
        else
        {
            ui_ar_step_field((UI_DIR_LEFT == dir) ? -1 : 1);
        }
    }
    else
    {
        if (UI_DIR_UP == dir)
        {
            s_ar_sel = (uint8_t) ((((uint32_t) s_ar_sel) + R_APP_MAX_AI_RULES - 1U) % R_APP_MAX_AI_RULES);
        }
        else if (UI_DIR_DOWN == dir)
        {
            s_ar_sel = (uint8_t) ((((uint32_t) s_ar_sel) + 1U) % R_APP_MAX_AI_RULES);
        }
        else if (UI_DIR_RIGHT == dir)
        {
            s_ar_edit  = true;
            s_ar_field = 0U;
        }
    }

    R_UI_Adapter_Refresh();
}

static void ui_open_storage(void)
{
    if (NULL == s_st_screen)
    {
        return;
    }

    s_st_active = true;
    s_st_sel    = 0U;
    s_hw_focus  = false;
    lv_scr_load(s_st_screen);
    R_UI_Adapter_Refresh();
}

static void ui_st_back(void)
{
    s_st_active = false;
    ui_goto(SCREEN_ID_SETTINGS);
    s_set_view = UI_SET_LIST;
    s_sel      = 5U;
    R_UI_Adapter_Refresh();
}

static void ui_st_activate(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();

    if ((!s_st_active) || (NULL == s))
    {
        return;
    }

    switch (s_st_sel)
    {
        case 2U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_SAVE_CONFIG, R_APP_SAVE_TARGET_PROGRAM);
            break;
        }
        case 3U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_SAVE_CONFIG, R_APP_SAVE_TARGET_SETTINGS);
            break;
        }
        case 4U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_LOAD_CONFIG, 0U);
            break;
        }
        default:
        {
            if (2U > s_st_sel)
            {
                R_APP_Runtime_ShowToast((0U == s_st_sel) ?
                                        (s->dirty_program ? "Program: UNSAVED" : "Program: saved") :
                                        (s->dirty_settings ? "Settings: UNSAVED" : "Settings: saved"));
            }
            break;
        }
    }
    R_UI_Adapter_Refresh();
}

static void ui_st_move(ui_dir_t dir)
{
    if (UI_DIR_UP == dir)
    {
        s_st_sel = (uint8_t) ((((uint32_t) s_st_sel) + UI_ST_ROW_COUNT - 1U) % UI_ST_ROW_COUNT);
    }
    else if (UI_DIR_DOWN == dir)
    {
        s_st_sel = (uint8_t) ((((uint32_t) s_st_sel) + 1U) % UI_ST_ROW_COUNT);
    }
    R_UI_Adapter_Refresh();
}

static void ui_sched_post(uint32_t relay, uint32_t slot, r_app_sched_field_t field, uint8_t value)
{
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_SCHEDULE_SET,
                                     R_APP_SCHED_PACK(relay, slot, (uint32_t) field, value));
}

static void ui_sched_relay_step(uint32_t step)
{
    s_sched_relay = (uint8_t) ((((uint32_t) s_sched_relay) + step) % R_APP_RELAY_COUNT);
}

static void ui_sched_slot_step(uint32_t step)
{
    s_sched_slot = (uint8_t) ((((uint32_t) s_sched_slot) + step) % R_APP_MAX_SCHEDULES);
}

static void ui_sched_toggle_day(uint8_t day)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t r;
    uint32_t slot;
    uint8_t mask;

    if (NULL == s)
    {
        return;
    }

    r    = ((uint32_t) s_sched_relay) % R_APP_RELAY_COUNT;
    slot = ((uint32_t) s_sched_slot) % R_APP_MAX_SCHEDULES;
    mask = (uint8_t) (s->schedule[r][slot].days_mask ^ (uint8_t) (1U << (day % 7U)));
    ui_sched_post(r, slot, R_APP_SCHED_FIELD_DAYS, mask);
}

static void ui_sched_toggle_enable(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t r;
    uint32_t slot;

    if (NULL == s)
    {
        return;
    }

    r    = ((uint32_t) s_sched_relay) % R_APP_RELAY_COUNT;
    slot = ((uint32_t) s_sched_slot) % R_APP_MAX_SCHEDULES;
    ui_sched_post(r, slot, R_APP_SCHED_FIELD_ENABLED, (uint8_t) (s->schedule[r][slot].enabled ? 0U : 1U));
}

/* dir = +1 increments the selected time field (ON hour, ON minute, OFF hour, OFF minute), -1 decrements. */
static void ui_sched_step_time(int32_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    r_schedule_t const * sc;
    r_app_sched_field_t field = R_APP_SCHED_FIELD_ON_H;
    uint32_t r;
    uint32_t slot;
    int32_t v = 0;
    uint8_t value = 0U;

    if (NULL == s)
    {
        return;
    }

    r    = ((uint32_t) s_sched_relay) % R_APP_RELAY_COUNT;
    slot = ((uint32_t) s_sched_slot) % R_APP_MAX_SCHEDULES;
    sc   = &s->schedule[r][slot];

    switch (s_sched_field)
    {
        case 0U:
        {
            field = R_APP_SCHED_FIELD_ON_H;
            v     = (int32_t) sc->on_h + dir;
            if (v < 0)
            {
                v += 24;
            }
            if (v >= 24)
            {
                v -= 24;
            }
            value = (uint8_t) v;
            break;
        }

        case 1U:
        {
            field = R_APP_SCHED_FIELD_ON_M;
            v     = (int32_t) sc->on_m + (dir * 5);
            if (v < 0)
            {
                v += 60;
            }
            if (v >= 60)
            {
                v -= 60;
            }
            value = (uint8_t) v;
            break;
        }

        case 2U:
        {
            field = R_APP_SCHED_FIELD_OFF_H;
            v     = (int32_t) sc->off_h + dir;
            if (v < 0)
            {
                v += 24;
            }
            if (v >= 24)
            {
                v -= 24;
            }
            value = (uint8_t) v;
            break;
        }

        case 3U:
        default:
        {
            field = R_APP_SCHED_FIELD_OFF_M;
            v     = (int32_t) sc->off_m + (dir * 5);
            if (v < 0)
            {
                v += 60;
            }
            if (v >= 60)
            {
                v -= 60;
            }
            value = (uint8_t) v;
            break;
        }
    }

    ui_sched_post(r, slot, field, value);
}

static void ui_sched_select(void)
{
    switch (s_sched_row)
    {
        case 0U: ui_sched_relay_step(1U); break;
        case 1U: ui_sched_slot_step(1U); break;
        case 2U: ui_sched_toggle_day(s_sched_day); break;
        case 3U: ui_sched_step_time(1); break;
        case 4U: ui_sched_toggle_enable(); break;
        default: break;
    }
    R_UI_Adapter_Refresh();
}

static void ui_open_schedule(void)
{
    s_sched_relay = s_relay_sel;
    s_sched_slot  = 0U;
    s_sched_row   = 0U;
    s_sched_day   = 0U;
    s_sched_field = 0U;
    ui_goto(SCREEN_ID_RELAY_SCHEDULE);
}

static void ui_diag_page_step(int32_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t pages = (NULL != s) ? ui_diag_pages(s) : 1U;
    int32_t p = (int32_t) s_diag_page + dir;

    if (p < 0)
    {
        p = (int32_t) pages - 1;
    }
    if (p >= (int32_t) pages)
    {
        p = 0;
    }
    s_diag_page = (uint8_t) p;
    s_sel       = 0U;
    R_UI_Adapter_Refresh();
}

static void ui_diag_activate(uint8_t idx)
{
    switch (idx)
    {
        case 0U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_SYSTEM_CHECK, 0U);
            break;
        }

        case 1U:
        {
            s_diag_view = UI_DIAG_HISTORY;
            s_diag_page = 0U;
            s_sel       = 0U;
            R_UI_Adapter_Refresh();
            break;
        }

        case 2U:
        {
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_CLEAR_HISTORY, 0U);
            break;
        }

        default:
        {
            break;
        }
    }
}

static void ui_diag_ack(uint8_t row)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t index;

    if (NULL == s)
    {
        return;
    }

    index = (((uint32_t) s_diag_page) * 3U) + (uint32_t) row;
    if (index < (uint32_t) s->error_count)
    {
        (void) R_APP_Runtime_PostCommand(R_APP_CMD_ACK_ERROR, index);
    }
}

static void ui_datetime_clamp_day(void)
{
    uint8_t const dim = ui_days_in_month(s_dt_year, s_dt_month);

    if (s_dt_day < 1U)
    {
        s_dt_day = 1U;
    }
    if (s_dt_day > dim)
    {
        s_dt_day = dim;
    }
}

static void ui_datetime_open(r_app_snapshot_t const * s)
{
    if ((NULL != s) && s->rtc_valid)
    {
        s_dt_year   = s->year;
        s_dt_month  = s->month;
        s_dt_day    = s->day;
        s_dt_hour   = s->hour;
        s_dt_minute = s->minute;
    }
    else
    {
        s_dt_year   = 2026U;
        s_dt_month  = 1U;
        s_dt_day    = 1U;
        s_dt_hour   = 0U;
        s_dt_minute = 0U;
    }

    if ((s_dt_month < 1U) || (s_dt_month > 12U))
    {
        s_dt_month = 1U;
    }
    if (s_dt_year < 2000U)
    {
        s_dt_year = 2000U;
    }
    if (s_dt_year > 2099U)
    {
        s_dt_year = 2099U;
    }
    ui_datetime_clamp_day();
    if (s_dt_hour > 23U)
    {
        s_dt_hour = 0U;
    }
    if (s_dt_minute > 59U)
    {
        s_dt_minute = 0U;
    }

    s_set_ret  = 2U;
    s_set_view = UI_SET_DATETIME;
    s_sel      = 0U;
}

/* row 0..4 = Year / Month / Day / Hour / Minute, row 5 = Save. dir = +1 / -1 (0 = Save). */
static void ui_datetime_step(uint8_t row, int32_t dir)
{
    int32_t v;

    switch (row)
    {
        case 0U:
        {
            v = (int32_t) s_dt_year + dir;
            if (v < 2000)
            {
                v = 2099;
            }
            if (v > 2099)
            {
                v = 2000;
            }
            s_dt_year = (uint16_t) v;
            ui_datetime_clamp_day();
            break;
        }

        case 1U:
        {
            v = (int32_t) s_dt_month + dir;
            if (v < 1)
            {
                v = 12;
            }
            if (v > 12)
            {
                v = 1;
            }
            s_dt_month = (uint8_t) v;
            ui_datetime_clamp_day();
            break;
        }

        case 2U:
        {
            uint8_t const dim = ui_days_in_month(s_dt_year, s_dt_month);

            v = (int32_t) s_dt_day + dir;
            if (v < 1)
            {
                v = (int32_t) dim;
            }
            if (v > (int32_t) dim)
            {
                v = 1;
            }
            s_dt_day = (uint8_t) v;
            break;
        }

        case 3U:
        {
            v = (int32_t) s_dt_hour + dir;
            if (v < 0)
            {
                v = 23;
            }
            if (v > 23)
            {
                v = 0;
            }
            s_dt_hour = (uint8_t) v;
            break;
        }

        case 4U:
        {
            v = (int32_t) s_dt_minute + dir;
            if (v < 0)
            {
                v = 59;
            }
            if (v > 59)
            {
                v = 0;
            }
            s_dt_minute = (uint8_t) v;
            break;
        }

        case 5U:
        default:
        {
            (void) R_APP_Runtime_StageDateTime(s_dt_year, s_dt_month, s_dt_day, s_dt_hour, s_dt_minute);
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_RTC_SET, 0U);
            ui_settings_to_list();
            return;
        }
    }

    R_UI_Adapter_Refresh();
}

static void ui_settings_activate(uint8_t idx)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    ui_confirm_t want;

    switch (idx)
    {
        case 0U:
        {
            ui_goto(SCREEN_ID_QR_SCREEN);
            break;
        }

        case 1U:
        {
            /* Toggle EN <-> Traditional Chinese immediately; the posted command persists it with Settings.
             * Roll back when the command queue is full so s_lang_pending cannot stick and block later sync. */
            uint8_t const prev_lang = s_lang;
            uint8_t const new_lang  = (uint8_t) ((R_APP_LANG_TW == s_lang) ? R_APP_LANG_EN : R_APP_LANG_TW);

            s_lang         = new_lang;
            s_lang_pending = true;
            if (!R_APP_Runtime_PostCommand(R_APP_CMD_SET_LANGUAGE, (uint32_t) new_lang))
            {
                s_lang         = prev_lang;
                s_lang_pending = false;
            }
            R_APP_Runtime_ShowToast((R_APP_LANG_TW == s_lang) ? "Language: Traditional Chinese (Taiwan)" :
                                                                 "Language: English");
            R_UI_Adapter_Refresh();
            break;
        }

        case 2U:
        {
            ui_datetime_open(s);
            R_UI_Adapter_Refresh();
            break;
        }

        case 3U:
        {
            s_set_ret  = 3U;
            s_set_view = UI_SET_WIFI;
            s_sel      = 0U;
            R_UI_Adapter_Refresh();
            break;
        }

        case 4U:
        {
            s_set_ret  = 4U;
            s_set_view = UI_SET_DISPLAY;
            s_sel      = 0U;
            R_UI_Adapter_Refresh();
            break;
        }

        case 5U:
        {
            /* D1-UI-003: dedicated Program/Storage screen with dirty markers and separate Save actions. */
            ui_open_storage();
            break;
        }

        case 6U:
        {
            /* D1-UI-002: restore highest valid stored config. */
            (void) R_APP_Runtime_PostCommand(R_APP_CMD_LOAD_CONFIG, 0U);
            R_UI_Adapter_Refresh();
            break;
        }

        case 7U:
        {
            s_set_ret  = 7U;
            s_set_view = UI_SET_DEVINFO;
            R_UI_Adapter_Refresh();
            break;
        }

        case 8U:
        case 9U:
        {
            want = (8U == idx) ? UI_CONFIRM_RESTART : UI_CONFIRM_FACTORY;
            if ((s_confirm == want) && ((int32_t) (lv_tick_get() - s_confirm_until) < 0))
            {
                s_confirm = UI_CONFIRM_NONE;
                (void) R_APP_Runtime_PostCommand((8U == idx) ? R_APP_CMD_SYSTEM_RESTART : R_APP_CMD_FACTORY_RESET, 0U);
            }
            else
            {
                s_confirm       = want;
                s_confirm_until = lv_tick_get() + UI_CONFIRM_TIMEOUT_MS;
                R_UI_Adapter_Refresh();
            }
            break;
        }

        default:
        {
            break;
        }
    }
}

static void ui_display_activate(uint8_t idx)
{
    switch (idx)
    {
        case 0U:
        {
            ui_cal_start();
            break;
        }

        case 1U:
        {
            bool const ok = R_DISPLAY_SVC_TouchCalibrationClear();

            R_DISPLAY_SVC_TouchCalibrationReset();
            R_APP_Runtime_ShowToast(ok ? "Touch calibration reset" : "Reset failed (flash)");
            R_UI_Adapter_Refresh();
            break;
        }

        default:
        {
            break;
        }
    }
}

static void ui_do_back(void)
{
    if (s_cal_active)
    {
        ui_cal_done_or_cancel();
        return;
    }

    if (s_st_active)
    {
        ui_st_back();
        return;
    }

    if (s_rd_active)
    {
        ui_rd_back();
        return;
    }

    if (s_ar_active)
    {
        ui_ar_back();
        return;
    }

    switch (s_screen)
    {
        case SCREEN_ID_HOME: ui_goto(SCREEN_ID_MAIN_MENU); break;
        case SCREEN_ID_MAIN_MENU: ui_goto(SCREEN_ID_HOME); break;
        case SCREEN_ID_PROGRAMS: ui_goto(SCREEN_ID_MAIN_MENU); break;
        case SCREEN_ID_PROGRAM_DETAIL: ui_goto(SCREEN_ID_PROGRAMS); break;
        case SCREEN_ID_PROGRAM_ACTIONS: ui_goto(SCREEN_ID_PROGRAM_DETAIL); break;
        case SCREEN_ID_AI_MODULES: ui_goto(SCREEN_ID_MAIN_MENU); break;
        case SCREEN_ID_AI_DETAIL: ui_goto(SCREEN_ID_AI_MODULES); break;
        case SCREEN_ID_AI_ACTIONS: ui_goto(SCREEN_ID_AI_DETAIL); break;
        case SCREEN_ID_RELAY_CONTROL: ui_goto(SCREEN_ID_MAIN_MENU); break;
        case SCREEN_ID_RELAY_SCHEDULE: ui_goto(SCREEN_ID_RELAY_CONTROL); break;
        case SCREEN_ID_STATUS_SYSTEM: ui_goto(SCREEN_ID_MAIN_MENU); break;
        case SCREEN_ID_STATUS_NETWORK: ui_goto(SCREEN_ID_STATUS_SYSTEM); break;

        case SCREEN_ID_STATUS_DIAG:
        {
            if (UI_DIAG_HISTORY == s_diag_view)
            {
                s_diag_view = UI_DIAG_MAIN;
                s_sel       = 0U;
                R_UI_Adapter_Refresh();
            }
            else
            {
                ui_goto(SCREEN_ID_STATUS_NETWORK);
            }
            break;
        }

        case SCREEN_ID_SETTINGS:
        {
            if ((UI_SET_NAMEEDIT == s_set_view) && s_name_from_rd)
            {
                ui_nameedit_close();
            }
            else if (UI_SET_LIST != s_set_view)
            {
                ui_settings_to_list();
            }
            else
            {
                ui_goto(SCREEN_ID_MAIN_MENU);
            }
            break;
        }

        case SCREEN_ID_QR_SCREEN: ui_goto(SCREEN_ID_SETTINGS); break;
        default: break;
    }
}

static void ui_do_hint(void)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();

    if (s_cal_active)
    {
        return;
    }

    if (s_st_active)
    {
        ui_st_activate();
        return;
    }

    if (s_rd_active)
    {
        ui_rd_pulse();
        R_UI_Adapter_Refresh();
        return;
    }

    if (s_ar_active)
    {
        ui_ar_activate();
        return;
    }

    switch (s_screen)
    {
        case SCREEN_ID_MAIN_MENU: ui_open_tile(s_menu_sel); break;
        case SCREEN_ID_HOME:
        {
            if (s_hw_focus)
            {
                ui_home_shortcut(s_sel);
            }
            else
            {
                ui_goto(SCREEN_ID_MAIN_MENU);
            }
            break;
        }

        case SCREEN_ID_PROGRAMS: ui_programs_open(s_sel); break;
        case SCREEN_ID_PROGRAM_DETAIL: ui_goto(SCREEN_ID_PROGRAM_ACTIONS); break;
        case SCREEN_ID_PROGRAM_ACTIONS: ui_prog_act(s_sel); break;
        case SCREEN_ID_AI_MODULES: ui_ai_open(); break;
        case SCREEN_ID_AI_DETAIL: ui_goto(SCREEN_ID_AI_ACTIONS); break;
        case SCREEN_ID_AI_ACTIONS: ui_ai_act(s_sel); break;
        case SCREEN_ID_RELAY_CONTROL: ui_open_schedule(); break;

        case SCREEN_ID_RELAY_SCHEDULE:
        {
            ui_sched_slot_step(1U);
            R_UI_Adapter_Refresh();
            break;
        }

        case SCREEN_ID_STATUS_SYSTEM: ui_goto(SCREEN_ID_STATUS_NETWORK); break;
        case SCREEN_ID_STATUS_NETWORK: ui_goto(SCREEN_ID_STATUS_DIAG); break;

        case SCREEN_ID_STATUS_DIAG:
        {
            if (UI_DIAG_HISTORY == s_diag_view)
            {
                if ((NULL == s) || (0U == s->error_count))
                {
                    s_diag_view = UI_DIAG_MAIN;
                    s_sel       = 0U;
                    R_UI_Adapter_Refresh();
                }
                else
                {
                    ui_diag_page_step(1);
                }
            }
            else
            {
                (void) R_APP_Runtime_PostCommand(R_APP_CMD_SYSTEM_CHECK, 0U);
            }
            break;
        }

        case SCREEN_ID_SETTINGS:
        {
            if (UI_SET_LIST == s_set_view)
            {
                ui_settings_activate(s_sel);
            }
            else if (UI_SET_DATETIME == s_set_view)
            {
                ui_datetime_step(s_sel, (s_sel < 5U) ? 1 : 0);
            }
            else if (UI_SET_DISPLAY == s_set_view)
            {
                ui_display_activate(s_sel);
            }
            else if (UI_SET_WIFI == s_set_view)
            {
                if (s_sel >= 4U)
                {
                    ui_wifi_activate(s_sel);
                }
            }
            else if (UI_SET_NAMEEDIT == s_set_view)
            {
                ui_nameedit_activate(s_sel);
            }
            else if (UI_SET_DEVINFO == s_set_view)
            {
                ui_devinfo_activate(s_sel);
            }
            else
            {
                ui_settings_to_list();
            }
            break;
        }

        case SCREEN_ID_QR_SCREEN:
        {
            ui_qr_new_pin();
            R_UI_Adapter_Refresh();
            break;
        }

        default: break;
    }
}

static void ui_do_select(void)
{
    if (s_cal_active)
    {
        return;
    }

    if (s_st_active)
    {
        ui_st_activate();
        return;
    }

    if (s_rd_active)
    {
        ui_rd_select();
        R_UI_Adapter_Refresh();
        return;
    }

    if (s_ar_active)
    {
        ui_ar_activate();
        return;
    }

    switch (s_screen)
    {
        case SCREEN_ID_MAIN_MENU: ui_open_tile(s_menu_sel); break;
        case SCREEN_ID_HOME:
        {
            if (s_hw_focus)
            {
                ui_home_shortcut(s_sel);
            }
            else
            {
                ui_goto(SCREEN_ID_MAIN_MENU);
            }
            break;
        }

        case SCREEN_ID_PROGRAMS: ui_programs_open(s_sel); break;
        case SCREEN_ID_PROGRAM_DETAIL: ui_goto(SCREEN_ID_PROGRAM_ACTIONS); break;
        case SCREEN_ID_PROGRAM_ACTIONS: ui_prog_act(s_sel); break;
        case SCREEN_ID_AI_MODULES: ui_ai_open(); break;
        case SCREEN_ID_AI_DETAIL: ui_goto(SCREEN_ID_AI_ACTIONS); break;
        case SCREEN_ID_AI_ACTIONS: ui_ai_act(s_sel); break;
        case SCREEN_ID_RELAY_CONTROL: ui_open_relay_details(s_relay_sel); break;
        case SCREEN_ID_RELAY_SCHEDULE: ui_sched_select(); break;
        case SCREEN_ID_STATUS_SYSTEM: ui_goto(SCREEN_ID_STATUS_NETWORK); break;
        case SCREEN_ID_STATUS_NETWORK: ui_goto(SCREEN_ID_STATUS_DIAG); break;

        case SCREEN_ID_STATUS_DIAG:
        {
            if (UI_DIAG_HISTORY == s_diag_view)
            {
                ui_diag_ack(s_sel);
            }
            else
            {
                ui_diag_activate(s_sel);
            }
            break;
        }

        case SCREEN_ID_SETTINGS:
        {
            if (UI_SET_LIST == s_set_view)
            {
                ui_settings_activate(s_sel);
            }
            else if (UI_SET_DATETIME == s_set_view)
            {
                ui_datetime_step(s_sel, (s_sel < 5U) ? 1 : 0);
            }
            else if (UI_SET_DISPLAY == s_set_view)
            {
                ui_display_activate(s_sel);
            }
            else if (UI_SET_WIFI == s_set_view)
            {
                if (s_sel >= 4U)
                {
                    ui_wifi_activate(s_sel);
                }
            }
            else if (UI_SET_NAMEEDIT == s_set_view)
            {
                ui_nameedit_activate(s_sel);
            }
            else if (UI_SET_DEVINFO == s_set_view)
            {
                ui_devinfo_activate(s_sel);
            }
            else
            {
                ui_settings_to_list();
            }
            break;
        }

        case SCREEN_ID_QR_SCREEN:
        {
            ui_qr_new_pin();
            R_UI_Adapter_Refresh();
            break;
        }

        default: break;
    }
}

static void ui_do_move(ui_dir_t dir)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t n;

    if (s_cal_active)
    {
        return;
    }

    if (s_st_active)
    {
        ui_st_move(dir);
        return;
    }

    if (s_rd_active)
    {
        ui_rd_move(dir);
        return;
    }

    if (s_ar_active)
    {
        ui_ar_move(dir);
        return;
    }

    switch (s_screen)
    {
        case SCREEN_ID_MAIN_MENU:
        {
            uint32_t col = (uint32_t) s_menu_sel % 3U;
            uint32_t row = (uint32_t) s_menu_sel / 3U;

            if ((UI_DIR_UP == dir) || (UI_DIR_DOWN == dir))
            {
                row ^= 1U;
            }
            else if (UI_DIR_LEFT == dir)
            {
                col = (col + 2U) % 3U;
            }
            else
            {
                col = (col + 1U) % 3U;
            }
            s_menu_sel = (uint8_t) ((row * 3U) + col);
            break;
        }

        case SCREEN_ID_HOME:
        {
            /* Hardware-key cursor over the 5 Home shortcut rows (touch rows keep working in parallel);
             * SELECT then activates the highlighted shortcut instead of just opening the main menu. */
            if (UI_DIR_UP == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 4U) % 5U);
            }
            else if (UI_DIR_DOWN == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 5U);
            }
            break;
        }

        case SCREEN_ID_PROGRAMS:
        {
            /* Absolute cursor over all programs (the refresh window follows it); LEFT/RIGHT page by 4. */
            n = (NULL != s) ? (uint32_t) s->prog_count : 0U;
            if (n > (uint32_t) R_APP_MAX_PROGRAMS)
            {
                n = (uint32_t) R_APP_MAX_PROGRAMS;
            }
            if (n > 1U)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + n - 1U) % n);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % n);
                }
                else
                {
                    uint32_t const pages = (n + 3U) / 4U;
                    uint32_t       page  = ((uint32_t) s_sel) / 4U;
                    uint32_t const col   = ((uint32_t) s_sel) % 4U;

                    if (page >= pages)
                    {
                        page = pages - 1U;
                    }
                    page  = (UI_DIR_LEFT == dir) ? (((page + pages - 1U) % pages)) : (((page + 1U) % pages));
                    s_sel = (uint8_t) ((page * 4U) + col);
                    if ((uint32_t) s_sel >= n)
                    {
                        s_sel = (uint8_t) (n - 1U);
                    }
                }
            }
            break;
        }

        case SCREEN_ID_PROGRAM_ACTIONS:
        {
            if (UI_DIR_UP == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 2U) % 3U);
            }
            else if (UI_DIR_DOWN == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 3U);
            }
            break;
        }

        case SCREEN_ID_AI_DETAIL:
        {
            /* LEFT/RIGHT cycle the HuskyLens model (same action as tapping the Model row). */
            if (UI_DIR_LEFT == dir)
            {
                ui_ai_model_step(-1);
            }
            else if (UI_DIR_RIGHT == dir)
            {
                ui_ai_model_step(1);
            }
            break;
        }

        case SCREEN_ID_AI_ACTIONS:
        {
            if (UI_DIR_UP == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 5U) % 6U);
            }
            else if (UI_DIR_DOWN == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 6U);
            }
            break;
        }

        case SCREEN_ID_RELAY_CONTROL:
        {
            uint32_t col = (uint32_t) s_relay_sel & 1U;
            uint32_t row = (uint32_t) s_relay_sel >> 1U;

            if (UI_DIR_UP == dir)
            {
                row = (row + 3U) % 4U;
            }
            else if (UI_DIR_DOWN == dir)
            {
                row = (row + 1U) % 4U;
            }
            else if (UI_DIR_LEFT == dir)
            {
                col = 0U;
            }
            else
            {
                col = 1U;
            }
            s_relay_sel = (uint8_t) ((row * 2U) + col);
            break;
        }

        case SCREEN_ID_RELAY_SCHEDULE:
        {
            if (UI_DIR_UP == dir)
            {
                s_sched_row = (uint8_t) ((((uint32_t) s_sched_row) + 4U) % 5U);
            }
            else if (UI_DIR_DOWN == dir)
            {
                s_sched_row = (uint8_t) ((((uint32_t) s_sched_row) + 1U) % 5U);
            }
            else
            {
                switch (s_sched_row)
                {
                    case 0U:
                    {
                        if (UI_DIR_LEFT == dir)
                        {
                            ui_sched_relay_step(7U);
                        }
                        else
                        {
                            ui_sched_relay_step(1U);
                        }
                        break;
                    }

                    case 1U:
                    {
                        if (UI_DIR_LEFT == dir)
                        {
                            ui_sched_slot_step(2U);
                        }
                        else
                        {
                            ui_sched_slot_step(1U);
                        }
                        break;
                    }

                    case 2U:
                    {
                        if (UI_DIR_LEFT == dir)
                        {
                            s_sched_day = (uint8_t) ((((uint32_t) s_sched_day) + 6U) % 7U);
                        }
                        else
                        {
                            s_sched_day = (uint8_t) ((((uint32_t) s_sched_day) + 1U) % 7U);
                        }
                        break;
                    }

                    case 3U:
                    {
                        if (UI_DIR_LEFT == dir)
                        {
                            s_sched_field = (uint8_t) ((((uint32_t) s_sched_field) + 3U) % 4U);
                        }
                        else
                        {
                            s_sched_field = (uint8_t) ((((uint32_t) s_sched_field) + 1U) % 4U);
                        }
                        break;
                    }

                    default:
                    {
                        ui_sched_toggle_enable();
                        break;
                    }
                }
            }
            break;
        }

        case SCREEN_ID_STATUS_DIAG:
        {
            if (UI_DIAG_HISTORY == s_diag_view)
            {
                if (UI_DIR_LEFT == dir)
                {
                    ui_diag_page_step(-1);
                    return;
                }
                if (UI_DIR_RIGHT == dir)
                {
                    ui_diag_page_step(1);
                    return;
                }
                if (NULL != s)
                {
                    n = (uint32_t) s->error_count;
                    if (n > (((uint32_t) s_diag_page) * 3U))
                    {
                        n -= ((uint32_t) s_diag_page) * 3U;
                    }
                    else
                    {
                        n = 0U;
                    }
                    if (n > 3U)
                    {
                        n = 3U;
                    }
                    if (n > 1U)
                    {
                        if (UI_DIR_UP == dir)
                        {
                            s_sel = (uint8_t) ((((uint32_t) s_sel) + n - 1U) % n);
                        }
                        else
                        {
                            s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % n);
                        }
                    }
                }
            }
            else if (UI_DIR_UP == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 2U) % 3U);
            }
            else if (UI_DIR_DOWN == dir)
            {
                s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 3U);
            }
            break;
        }

        case SCREEN_ID_SETTINGS:
        {
            if (UI_SET_LIST == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 9U) % 10U);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 10U);
                }
            }
            else if (UI_SET_DATETIME == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 5U) % 6U);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 6U);
                }
                else if (UI_DIR_LEFT == dir)
                {
                    ui_datetime_step(s_sel, -1);
                    return;
                }
                else
                {
                    ui_datetime_step(s_sel, 1);
                    return;
                }
            }
            else if (UI_SET_DISPLAY == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + (UI_SET_DISPLAY_ROWS - 1U)) % UI_SET_DISPLAY_ROWS);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % UI_SET_DISPLAY_ROWS);
                }
            }
            else if (UI_SET_DEVINFO == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 5U) % 6U);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 6U);
                }
            }
            else if (UI_SET_WIFI == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 6U) % 7U);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 7U);
                }
            }
            else if (UI_SET_NAMEEDIT == s_set_view)
            {
                if (UI_DIR_UP == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 3U) % 4U);
                }
                else if (UI_DIR_DOWN == dir)
                {
                    s_sel = (uint8_t) ((((uint32_t) s_sel) + 1U) % 4U);
                }
                else if (0U == s_sel)
                {
                    ui_nameedit_cycle((UI_DIR_RIGHT == dir) ? 1 : -1);
                }
            }
            break;
        }

        default:
        {
            break;
        }
    }

    R_UI_Adapter_Refresh();
}

/***********************************************************************************************************************
 * Private functions: LVGL event callbacks
 **********************************************************************************************************************/

static void ui_on_home_btn(lv_event_t * e)
{
    (void) e;
    ui_goto(SCREEN_ID_MAIN_MENU);
}

static void ui_on_soft(lv_event_t * e)
{
    (void) e;
    ui_do_back();
}

static void ui_on_hint(lv_event_t * e)
{
    (void) e;
    ui_do_hint();
}

/* Full-height transparent footer hit zones: left side = soft/back action, right side = hint/select action.
 * The EEZ footer labels are only 14 px high inside a 26 px bar, and the hint label starts at x=150; splitting
 * at x=128 leaves the whole hint label inside the right zone and the whole soft label (x=8..118) inside the
 * left zone, so the footer is tappable even with resistive-touch jitter, without editing generated screens.c. */
static void ui_footer_zone(lv_obj_t * footer, lv_coord_t x, lv_coord_t w, lv_event_cb_t cb)
{
    lv_obj_t * zone = lv_obj_create(footer);

    if (NULL == zone)
    {
        return;
    }

    lv_obj_set_pos(zone, x, 0);
    lv_obj_set_size(zone, w, 26);
    lv_obj_clear_flag(zone, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(zone, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_style_bg_opa(zone, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(zone, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(zone, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(zone, LV_OBJ_FLAG_CLICKABLE);
    (void) lv_obj_add_event_cb(zone, cb, LV_EVENT_CLICKED, NULL);
}

static void ui_bind_footer_zones(lv_obj_t * hint, lv_obj_t * soft)
{
    lv_obj_t * footer;

    if (NULL == hint)
    {
        return;
    }
    footer = lv_obj_get_parent(hint);
    if (NULL == footer)
    {
        return;
    }

    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLL_WITH_ARROW);

    if (NULL != soft)
    {
        ui_footer_zone(footer, 0, 128, ui_on_soft);
    }
    ui_footer_zone(footer, 128, 192, ui_on_hint);
}

static void ui_on_tile(lv_event_t * e)
{
    s_hw_focus = false;
    ui_open_tile((uint8_t) ui_event_arg(e));
}

static void ui_on_home_shortcut(lv_event_t * e)
{
    s_hw_focus = false;
    ui_home_shortcut((uint8_t) ui_event_arg(e));
}

static void ui_on_programs_row(lv_event_t * e)
{
    r_app_snapshot_t const * s = R_APP_Runtime_GetSnapshot();
    uint32_t                 total;
    uint32_t                 idx;

    s_hw_focus = false;
    if (NULL == s)
    {
        return;
    }
    total = (uint32_t) s->prog_count;
    if (total > (uint32_t) R_APP_MAX_PROGRAMS)
    {
        total = (uint32_t) R_APP_MAX_PROGRAMS;
    }
    idx = ui_prog_window(total) + ui_event_arg(e);
    if (idx < total)
    {
        ui_programs_open((uint8_t) idx);
    }
}

static void ui_on_prog_act(lv_event_t * e)
{
    uint32_t const idx = ui_event_arg(e);

    if (idx < 3U)
    {
        s_sel      = (uint8_t) idx;
        s_hw_focus = false;
        ui_prog_act((uint8_t) idx);
        R_UI_Adapter_Refresh();
    }
}

static void ui_on_ai_row(lv_event_t * e)
{
    (void) e;
    s_hw_focus = false;
    ui_ai_open();
}

static void ui_on_ai_model(lv_event_t * e)
{
    (void) e;
    ui_ai_model_step(1);
}

static void ui_on_ai_act(lv_event_t * e)
{
    uint32_t const idx = ui_event_arg(e);

    if (idx < 4U)
    {
        uint8_t const act = (uint8_t) (ui_ai_actions_top() + idx);

        s_sel      = act;
        s_hw_focus = false;
        ui_ai_act(act);
        R_UI_Adapter_Refresh();
    }
}

static void ui_on_ar_row(lv_event_t * e)
{
    uint32_t const idx = ui_event_arg(e);

    if ((!ui_event_on_self(e)) || (idx >= UI_AR_VISIBLE_ROWS))
    {
        return;
    }

    s_hw_focus = false;

    if (!s_ar_edit)
    {
        uint32_t const rule = (uint32_t) s_ar_top + idx;

        if (rule >= R_APP_MAX_AI_RULES)
        {
            return;
        }
        s_ar_sel   = (uint8_t) rule;
        s_ar_edit  = true;
        s_ar_field = 0U;
    }
    else
    {
        lv_point_t         p;
        uint32_t           half = 0U;
        uint32_t const     top  = ui_ar_field_top(s_ar_field);
        uint32_t const     f    = top + idx;

        if (f >= UI_AR_FIELD_COUNT)
        {
            return;
        }
        s_ar_field = (uint8_t) f;

        /* Boolean fields toggle directly; other fields step down on the left half and up on the right half. */
        if ((0U == f) || (8U == f) || (f >= UI_AR_AND_BASE) ||
            (!ui_touch_point(&p)) || (!ui_point_frac(s_ar_rows[idx], &p, 2U, &half)))
        {
            ui_ar_step_field(1);
        }
        else
        {
            ui_ar_step_field((0U == half) ? -1 : 1);
        }
    }

    R_UI_Adapter_Refresh();
}

static void ui_on_st_row(lv_event_t * e)
{
    uint32_t const row = ui_event_arg(e);

    if ((!ui_event_on_self(e)) || (row >= UI_ST_ROW_COUNT))
    {
        return;
    }

    s_st_sel   = (uint8_t) row;
    s_hw_focus = false;
    ui_st_activate();
}

static void ui_on_relay_card(lv_event_t * e)
{
    if (!ui_event_on_self(e))
    {
        return;
    }
    /* Card body opens Relay Details; the embedded switch keeps toggling the relay directly. */
    ui_open_relay_details((uint8_t) ui_event_arg(e));
}

static void ui_on_relay_sw(lv_event_t * e)
{
    lv_obj_t * target;
    uint32_t   ch;
    bool       on;

    if (s_sw_syncing)
    {
        return;
    }

    target = lv_event_get_target(e);
    ch     = ui_event_arg(e);
    if ((NULL == target) || (ch >= R_APP_RELAY_COUNT))
    {
        return;
    }

    on          = lv_obj_has_state(target, LV_STATE_CHECKED);
    s_relay_sel = (uint8_t) ch;
    s_hw_focus  = false;
    (void) R_APP_Runtime_PostCommand(R_APP_CMD_RELAY_MANUAL, R_APP_CMD_ARG_RELAY(ch, on));
}

static void ui_on_rd_row(lv_event_t * e)
{
    uint32_t const row = ui_event_arg(e);

    if ((!ui_event_on_self(e)) || (row >= UI_RD_ROW_COUNT))
    {
        return;
    }

    s_rd_sel   = (uint8_t) row;
    s_hw_focus = false;

    switch (row)
    {
        case 0U: ui_rd_toggle_relay(); break;
        case 4U: ui_rd_toggle_safe(); break;
        case 5U: ui_rd_pulse(); break;
        case 7U: ui_rd_toggle_safety(); break;
        default: break;
    }

    R_UI_Adapter_Refresh();
}

static void ui_on_sched_card(lv_event_t * e)
{
    lv_point_t p;
    lv_area_t  a;
    int32_t    rel;
    uint32_t   row;
    uint32_t   r;
    uint32_t   slot;
    r_app_snapshot_t const * s;

    (void) e;
    if (!ui_touch_point(&p))
    {
        return;
    }

    lv_obj_get_coords(objects.relay_schedule_card, &a);
    rel = (int32_t) p.y - (int32_t) a.y1;
    if (rel < 30)
    {
        row = 0U;
    }
    else if (rel < 56)
    {
        row = 1U;
    }
    else if (rel < 82)
    {
        row = 2U;
    }
    else if (rel < 108)
    {
        row = 3U;
    }
    else
    {
        row = 4U;
    }

    s_hw_focus  = true;
    s_sched_row = (uint8_t) row;
    s           = R_APP_Runtime_GetSnapshot();
    r           = ((uint32_t) s_sched_relay) % R_APP_RELAY_COUNT;
    slot        = ((uint32_t) s_sched_slot) % R_APP_MAX_SCHEDULES;

    if (2U == row)
    {
        uint32_t day = 0U;

        if (ui_point_frac(objects.relay_schedule_v2, &p, 7U, &day))
        {
            s_sched_day = (uint8_t) day;
            if (NULL != s)
            {
                uint8_t const mask = (uint8_t) (s->schedule[r][slot].days_mask ^ (uint8_t) (1U << day));
                ui_sched_post(r, slot, R_APP_SCHED_FIELD_DAYS, mask);
            }
        }
    }
    else if (3U == row)
    {
        uint32_t field = 0U;

        if (ui_point_frac(objects.relay_schedule_v3, &p, 4U, &field))
        {
            s_sched_field = (uint8_t) field;
            ui_sched_step_time(1);
        }
    }
    else if (1U == row)
    {
        ui_sched_slot_step(1U);
    }
    else if (0U == row)
    {
        ui_sched_relay_step(1U);
    }
    else
    {
        ui_sched_toggle_enable();
    }

    R_UI_Adapter_Refresh();
}

static void ui_on_diag_row(lv_event_t * e)
{
    uint8_t const idx = (uint8_t) (ui_event_arg(e) % 3U);

    s_hw_focus = false;
    s_sel      = idx;
    if (UI_DIAG_HISTORY == s_diag_view)
    {
        ui_diag_ack(idx);
        R_UI_Adapter_Refresh();
    }
    else
    {
        ui_diag_activate(idx);
    }
}

static void ui_on_settings_row(lv_event_t * e)
{
    uint8_t const idx = (uint8_t) (ui_event_arg(e) % 10U);

    s_hw_focus = false;

    if (UI_SET_LIST == s_set_view)
    {
        s_sel = idx;
        ui_settings_activate(idx);
    }
    else if (UI_SET_DATETIME == s_set_view)
    {
        if (idx < 6U)
        {
            s_sel = idx;
            ui_datetime_step(idx, (idx < 5U) ? 1 : 0);
        }
    }
    else if (UI_SET_DISPLAY == s_set_view)
    {
        if (idx < UI_SET_DISPLAY_ROWS)
        {
            s_sel = idx;
            ui_display_activate(idx);
        }
    }
    else if (UI_SET_WIFI == s_set_view)
    {
        if (idx < 7U)
        {
            s_sel = idx;
            if (idx >= 4U)
            {
                ui_wifi_activate(idx);
            }
        }
    }
    else if (UI_SET_NAMEEDIT == s_set_view)
    {
        if (idx < 4U)
        {
            s_sel = idx;
            ui_nameedit_activate(idx);
        }
    }
    else if (UI_SET_DEVINFO == s_set_view)
    {
        if (idx < 6U)
        {
            s_sel = idx;
            ui_devinfo_activate(idx);
        }
    }
    else
    {
        ui_settings_to_list();
    }
}

/***********************************************************************************************************************
 * Private functions: bindings and public interface
 **********************************************************************************************************************/

static void ui_bind_switch(lv_obj_t * sw, uint32_t ch)
{
    if (NULL == sw)
    {
        return;
    }
    lv_obj_add_flag(sw, LV_OBJ_FLAG_CHECKABLE);
    (void) lv_obj_add_event_cb(sw, ui_on_relay_sw, LV_EVENT_VALUE_CHANGED, (void *) (uintptr_t) ch);
}

static void ui_clear_clickable(lv_obj_t * obj)
{
    if (NULL != obj)
    {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    }
}

static void ui_bind_statusbars(void)
{
    ui_sb_set(SCREEN_ID_MAIN_MENU, objects.m_relay_cnt, objects.m_wifi, objects.m_ai_led, objects.m_clock);
    ui_sb_set(SCREEN_ID_HOME, objects.home_relay_cnt, objects.home_wifi, objects.home_ai_led, objects.home_clock);
    ui_sb_set(SCREEN_ID_PROGRAMS, objects.programs_relay_cnt, objects.programs_wifi, objects.programs_ai_led,
              objects.programs_clock);
    ui_sb_set(SCREEN_ID_PROGRAM_DETAIL, objects.program_detail_relay_cnt, objects.program_detail_wifi,
              objects.program_detail_ai_led, objects.program_detail_clock);
    ui_sb_set(SCREEN_ID_PROGRAM_ACTIONS, objects.program_actions_relay_cnt, objects.program_actions_wifi,
              objects.program_actions_ai_led, objects.program_actions_clock);
    ui_sb_set(SCREEN_ID_AI_MODULES, objects.ai_modules_relay_cnt, objects.ai_modules_wifi, objects.ai_modules_ai_led,
              objects.ai_modules_clock);
    ui_sb_set(SCREEN_ID_AI_DETAIL, objects.ai_detail_relay_cnt, objects.ai_detail_wifi, objects.ai_detail_ai_led,
              objects.ai_detail_clock);
    ui_sb_set(SCREEN_ID_AI_ACTIONS, objects.ai_actions_relay_cnt, objects.ai_actions_wifi, objects.ai_actions_ai_led,
              objects.ai_actions_clock);
    ui_sb_set(SCREEN_ID_RELAY_CONTROL, objects.relay_relay_cnt, objects.relay_wifi, objects.relay_ai_led,
              objects.relay_clock);
    ui_sb_set(SCREEN_ID_RELAY_SCHEDULE, objects.relay_schedule_relay_cnt, objects.relay_schedule_wifi,
              objects.relay_schedule_ai_led, objects.relay_schedule_clock);
    ui_sb_set(SCREEN_ID_STATUS_SYSTEM, objects.status_system_relay_cnt, objects.status_system_wifi,
              objects.status_system_ai_led, objects.status_system_clock);
    ui_sb_set(SCREEN_ID_STATUS_NETWORK, objects.status_network_relay_cnt, objects.status_network_wifi,
              objects.status_network_ai_led, objects.status_network_clock);
    ui_sb_set(SCREEN_ID_STATUS_DIAG, objects.status_diag_relay_cnt, objects.status_diag_wifi,
              objects.status_diag_ai_led, objects.status_diag_clock);
    ui_sb_set(SCREEN_ID_SETTINGS, objects.settings_relay_cnt, objects.settings_wifi, objects.settings_ai_led,
              objects.settings_clock);
    ui_sb_set(SCREEN_ID_QR_SCREEN, objects.qr_screen_relay_cnt, objects.qr_screen_wifi, objects.qr_screen_ai_led,
              objects.qr_screen_clock);
}

static void ui_bind_inputs(void)
{
    lv_obj_t * const home_btns[15] =
    {
        objects.m_btn_home, objects.home_btn_home, objects.programs_btn_home, objects.program_detail_btn_home,
        objects.program_actions_btn_home, objects.ai_modules_btn_home, objects.ai_detail_btn_home,
        objects.ai_actions_btn_home, objects.relay_btn_home, objects.relay_schedule_btn_home,
        objects.status_system_btn_home, objects.status_network_btn_home, objects.status_diag_btn_home,
        objects.settings_btn_home, objects.qr_screen_btn_home
    };
    lv_obj_t * tiles[6];
    lv_obj_t * tile_ico[6];
    lv_obj_t * home_rows[5];
    lv_obj_t * rows[10];
    lv_obj_t * la[10];
    lv_obj_t * lb[10];
    lv_obj_t * cards[8];
    lv_obj_t * sws[8];
    lv_obj_t * desc[8];
    lv_obj_t * items[4];
    uint32_t i;

    for (i = 0U; i < 15U; i++)
    {
        ui_bind_click(home_btns[i], ui_on_home_btn, 0U);
    }

    /* Main menu: 6 tiles (3 columns x 2 rows). Icon boxes are made transparent to clicks so the tile receives them. */
    tiles[0] = objects.m_tile_home;    tile_ico[0] = objects.m_tile_home_ico;
    tiles[1] = objects.m_tile_program; tile_ico[1] = objects.m_tile_program_ico;
    tiles[2] = objects.m_tile_ai;      tile_ico[2] = objects.m_tile_ai_ico;
    tiles[3] = objects.m_tile_relay;   tile_ico[3] = objects.m_tile_relay_ico;
    tiles[4] = objects.m_tile_status;  tile_ico[4] = objects.m_tile_status_ico;
    tiles[5] = objects.m_tile_user;    tile_ico[5] = objects.m_tile_user_ico;
    for (i = 0U; i < 6U; i++)
    {
        ui_clear_clickable(tile_ico[i]);
        ui_bind_click(tiles[i], ui_on_tile, i);
    }
    ui_bind_click(objects.m_hint, ui_on_hint, 0U);

    /* Home. */
    home_rows[0] = objects.home_v0;
    home_rows[1] = objects.home_v1;
    home_rows[2] = objects.home_v2;
    home_rows[3] = objects.home_v3;
    home_rows[4] = objects.home_v4;
    for (i = 0U; i < 5U; i++)
    {
        ui_bind_click(home_rows[i], ui_on_home_shortcut, i);
    }
    ui_bind_click(objects.home_soft, ui_on_soft, 0U);
    ui_bind_click(objects.home_hint, ui_on_hint, 0U);

    /* Programs list. */
    ui_programs_rows(rows, la, lb);
    for (i = 0U; i < 4U; i++)
    {
        ui_bind_click(rows[i], ui_on_programs_row, i);
    }
    ui_bind_click(objects.programs_soft, ui_on_soft, 0U);
    ui_bind_click(objects.programs_hint, ui_on_hint, 0U);

    /* Program details. */
    ui_bind_click(objects.program_detail_soft, ui_on_soft, 0U);
    ui_bind_click(objects.program_detail_hint, ui_on_hint, 0U);

    /* Program actions. */
    items[0] = objects.program_actions_item0;
    items[1] = objects.program_actions_item1;
    items[2] = objects.program_actions_item2;
    for (i = 0U; i < 3U; i++)
    {
        ui_bind_click(items[i], ui_on_prog_act, i);
    }
    ui_bind_click(objects.program_actions_soft, ui_on_soft, 0U);
    ui_bind_click(objects.program_actions_hint, ui_on_hint, 0U);

    /* AI modules. */
    ui_bind_click(objects.ai_modules_item0, ui_on_ai_row, 0U);
    ui_bind_click(objects.ai_modules_soft, ui_on_soft, 0U);
    ui_bind_click(objects.ai_modules_hint, ui_on_hint, 0U);

    /* AI details. */
    ui_bind_click(objects.ai_detail_soft, ui_on_soft, 0U);
    ui_bind_click(objects.ai_detail_hint, ui_on_hint, 0U);
    ui_bind_click(objects.ai_detail_v1, ui_on_ai_model, 0U);
    ui_bind_click(objects.ai_detail_k1, ui_on_ai_model, 0U);

    /* AI actions. */
    items[0] = objects.ai_actions_item0;
    items[1] = objects.ai_actions_item1;
    items[2] = objects.ai_actions_item2;
    items[3] = objects.ai_actions_item3;
    for (i = 0U; i < 4U; i++)
    {
        ui_bind_click(items[i], ui_on_ai_act, i);
    }
    ui_bind_click(objects.ai_actions_soft, ui_on_soft, 0U);
    ui_bind_click(objects.ai_actions_hint, ui_on_hint, 0U);

    /* Relay control. */
    ui_relay_arrays(cards, sws, desc);
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        ui_bind_click(cards[i], ui_on_relay_card, i);
        ui_bind_switch(sws[i], i);
    }
    ui_bind_click(objects.relay_soft, ui_on_soft, 0U);
    ui_bind_click(objects.relay_hint, ui_on_hint, 0U);

    /* Relay schedule. */
    ui_bind_click(objects.relay_schedule_card, ui_on_sched_card, 0U);
    ui_bind_click(objects.relay_schedule_soft, ui_on_soft, 0U);
    ui_bind_click(objects.relay_schedule_hint, ui_on_hint, 0U);

    /* Status. */
    ui_bind_click(objects.status_system_soft, ui_on_soft, 0U);
    ui_bind_click(objects.status_system_hint, ui_on_hint, 0U);
    ui_bind_click(objects.status_network_soft, ui_on_soft, 0U);
    ui_bind_click(objects.status_network_hint, ui_on_hint, 0U);
    ui_diag_arrays(rows, la, lb);
    for (i = 0U; i < 3U; i++)
    {
        ui_bind_click(rows[i], ui_on_diag_row, i);
    }
    ui_bind_click(objects.status_diag_soft, ui_on_soft, 0U);
    ui_bind_click(objects.status_diag_hint, ui_on_hint, 0U);

    /* Settings. */
    ui_settings_rows(rows, la, lb);
    for (i = 0U; i < 10U; i++)
    {
        ui_bind_click(rows[i], ui_on_settings_row, i);
    }
    ui_bind_click(objects.settings_soft, ui_on_soft, 0U);
    ui_bind_click(objects.settings_hint, ui_on_hint, 0U);

    /* QR screen. */
    ui_bind_click(objects.qr_screen_soft, ui_on_soft, 0U);
    ui_bind_click(objects.qr_screen_hint, ui_on_hint, 0U);

    /* Whole-footer tap zones (left = soft/back, right = hint/select) for every EEZ screen. */
    {
        struct st_ui_footer_map
        {
            lv_obj_t * hint;
            lv_obj_t * soft;
        };
        struct st_ui_footer_map const footers[] =
        {
            { objects.m_hint,                 NULL },
            { objects.home_hint,              objects.home_soft },
            { objects.programs_hint,          objects.programs_soft },
            { objects.program_detail_hint,    objects.program_detail_soft },
            { objects.program_actions_hint,   objects.program_actions_soft },
            { objects.ai_modules_hint,        objects.ai_modules_soft },
            { objects.ai_detail_hint,         objects.ai_detail_soft },
            { objects.ai_actions_hint,        objects.ai_actions_soft },
            { objects.relay_hint,             objects.relay_soft },
            { objects.relay_schedule_hint,    objects.relay_schedule_soft },
            { objects.status_system_hint,     objects.status_system_soft },
            { objects.status_network_hint,    objects.status_network_soft },
            { objects.status_diag_hint,       objects.status_diag_soft },
            { objects.settings_hint,          objects.settings_soft },
            { objects.qr_screen_hint,         objects.qr_screen_soft }
        };

        for (i = 0U; i < (uint32_t) (sizeof(footers) / sizeof(footers[0])); i++)
        {
            ui_bind_footer_zones(footers[i].hint, footers[i].soft);
        }
    }
}

/***********************************************************************************************************************
 * Private functions: dynamic Relay Details screen (LVGL only, no screens.c changes)
 **********************************************************************************************************************/

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waggregate-return"

static lv_obj_t * ui_rd_make_box(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                                 uint32_t bg, uint32_t border, lv_coord_t border_w, lv_coord_t radius)
{
    lv_obj_t *       obj = lv_obj_create(parent);
    lv_color_t const bg_color     = lv_color_hex(bg);
    lv_color_t const border_color = lv_color_hex(border);

    if (NULL == obj)
    {
        return NULL;
    }

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_style_bg_color(obj, bg_color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(obj, border_color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(obj, border_w, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(obj, radius, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    return obj;
}

static lv_obj_t * ui_rd_make_label(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                                   uint32_t rgb, lv_font_t const * font, lv_text_align_t align, char const * txt)
{
    lv_obj_t *       lbl = lv_label_create(parent);
    lv_color_t const color = lv_color_hex(rgb);

    if (NULL == lbl)
    {
        return NULL;
    }

    lv_obj_set_pos(lbl, x, y);
    lv_obj_set_size(lbl, w, h);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
    lv_label_set_text(lbl, (NULL != txt) ? txt : "");
    lv_obj_set_style_text_color(lbl, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN | LV_STATE_DEFAULT);

    return lbl;
}

#pragma GCC diagnostic pop

static void ui_rd_create(void)
{
    static char const * const row_labels[UI_RD_ROW_COUNT] =
    {
        "State", "Mode", "Controlled", "Next action", "Safe state", "Pulse", "Last action", "Safe mode",
        "Rename Relay"
    };
    lv_obj_t * box;
    lv_obj_t * btn;
    char const * glyph;
    uint32_t i;

    s_rd_screen = ui_rd_make_box(NULL, 0, 0, 320, 240, UI_COLOR_SCREEN_BG, UI_COLOR_SCREEN_BG, 0, 0);
    if (NULL == s_rd_screen)
    {
        return;
    }
    lv_obj_clear_flag(s_rd_screen, LV_OBJ_FLAG_SCROLLABLE);

    /* Status bar (same geometry and colours as the EEZ status bars). */
    box = ui_rd_make_box(s_rd_screen, 0, 0, 320, 26, UI_COLOR_SCREEN_BG, UI_COLOR_CARD_BORDER, 0, 0);
    btn = ui_rd_make_box(box, 5, 4, 18, 18, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 4);
    (void) ui_overlay_icon(btn, R_UI_ICON_HOME_16, 1, 1);
    ui_bind_click(btn, ui_on_home_btn, 0U);

    (void) ui_rd_make_label(box, 30, 6, 140, 14, UI_COLOR_WHITE, &lv_font_montserrat_12, LV_TEXT_ALIGN_LEFT,
                            "Relay Details");
    s_rd_relay_cnt = ui_rd_make_label(box, 172, 6, 36, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                      "R 0/8");
    glyph          = (NULL != objects.relay_wifi) ? lv_label_get_text(objects.relay_wifi) : "W";
    s_rd_wifi      = ui_rd_make_label(box, 212, 6, 14, 14, UI_COLOR_GREEN, &lv_font_montserrat_12,
                                      LV_TEXT_ALIGN_LEFT, glyph);
    (void) ui_overlay_icon(box, R_UI_ICON_AI_16, 234, 5);
    s_rd_ai_led    = ui_rd_make_box(box, 252, 9, 8, 8, UI_COLOR_GREEN, UI_COLOR_GREEN, 0, 999);
    s_rd_clock     = ui_rd_make_label(box, 270, 6, 40, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                      "12:00");

    /* Footer: soft = back to Relay Control, hint = pulse the shown relay. */
    box        = ui_rd_make_box(s_rd_screen, 0, 214, 320, 26, UI_COLOR_FOOTER_BG, UI_COLOR_CARD_BORDER, 0, 0);
    s_rd_soft  = ui_rd_make_label(box, 8, 6, 110, 14, UI_COLOR_FOOTER, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                  UI_GLYPH_LEFT " Control");
    s_rd_hint  = ui_rd_make_label(box, 150, 6, 162, 14, UI_COLOR_HINT, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                  "Pulse " UI_GLYPH_RIGHT);
    ui_bind_click(s_rd_soft, ui_on_soft, 0U);
    ui_bind_click(s_rd_hint, ui_on_hint, 0U);
    ui_bind_footer_zones(s_rd_hint, s_rd_soft);

    s_rd_ptitle = ui_rd_make_label(s_rd_screen, 8, 30, 200, 14, UI_COLOR_TITLE, &lv_font_montserrat_12,
                                   LV_TEXT_ALIGN_LEFT, "R1");
    s_rd_pbadge = ui_rd_make_label(s_rd_screen, 200, 30, 112, 14, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                   LV_TEXT_ALIGN_RIGHT, "OFF");

    for (i = 0U; i < UI_RD_ROW_COUNT; i++)
    {
        lv_coord_t const y = (lv_coord_t) (44U + (i * 18U));

        s_rd_rows[i] = ui_rd_make_box(s_rd_screen, 8, y, 304, 17, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 5);
        s_rd_la[i]   = ui_rd_make_label(s_rd_rows[i], 8, 3, 92, 13, UI_COLOR_SLATE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_LEFT, row_labels[i]);
        s_rd_lb[i]   = ui_rd_make_label(s_rd_rows[i], 100, 3, 196, 13, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_RIGHT, "--");
        ui_bind_click(s_rd_rows[i], ui_on_rd_row, i);
    }
}

static void ui_ar_create(void)
{
    lv_obj_t * box;
    lv_obj_t * btn;
    char const * glyph;
    uint32_t i;

    s_ar_screen = ui_rd_make_box(NULL, 0, 0, 320, 240, UI_COLOR_SCREEN_BG, UI_COLOR_SCREEN_BG, 0, 0);
    if (NULL == s_ar_screen)
    {
        return;
    }
    lv_obj_clear_flag(s_ar_screen, LV_OBJ_FLAG_SCROLLABLE);

    /* Status bar (same geometry/palette as the EEZ screens). */
    box  = ui_rd_make_box(s_ar_screen, 0, 0, 320, 26, UI_COLOR_SCREEN_BG, UI_COLOR_CARD_BORDER, 0, 0);
    btn  = ui_rd_make_box(box, 5, 4, 18, 18, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 4);
    (void) ui_overlay_icon(btn, R_UI_ICON_HOME_16, 1, 1);
    ui_bind_click(btn, ui_on_home_btn, 0U);

    (void) ui_rd_make_label(box, 30, 6, 100, 14, UI_COLOR_WHITE, &lv_font_montserrat_12, LV_TEXT_ALIGN_LEFT, "AI Rules");
    s_ar_relay_cnt = ui_rd_make_label(box, 132, 6, 36, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                      "R 0/8");
    glyph          = (NULL != objects.relay_wifi) ? lv_label_get_text(objects.relay_wifi) : "W";
    s_ar_wifi      = ui_rd_make_label(box, 172, 6, 14, 14, UI_COLOR_GREEN, &lv_font_montserrat_12,
                                      LV_TEXT_ALIGN_LEFT, glyph);
    (void) ui_overlay_icon(box, R_UI_ICON_AI_16, 194, 5);
    s_ar_ai_led    = ui_rd_make_box(box, 212, 9, 8, 8, UI_COLOR_GREEN, UI_COLOR_GREEN, 0, 999);
    s_ar_clock     = ui_rd_make_label(box, 238, 6, 74, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                      "12:00");

    /* Footer: soft = back to AI Actions (or rule list), hint = open editor / increment selected field. */
    box       = ui_rd_make_box(s_ar_screen, 0, 214, 320, 26, UI_COLOR_FOOTER_BG, UI_COLOR_CARD_BORDER, 0, 0);
    s_ar_soft = ui_rd_make_label(box, 8, 6, 110, 14, UI_COLOR_FOOTER, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                 UI_GLYPH_LEFT " AI Actions");
    s_ar_hint = ui_rd_make_label(box, 120, 6, 192, 14, UI_COLOR_HINT, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                 "SELECT: Edit");
    ui_bind_click(s_ar_soft, ui_on_soft, 0U);
    ui_bind_click(s_ar_hint, ui_on_hint, 0U);
    ui_bind_footer_zones(s_ar_hint, s_ar_soft);

    s_ar_ptitle = ui_rd_make_label(s_ar_screen, 8, 30, 140, 14, UI_COLOR_WHITE, &lv_font_montserrat_12,
                                   LV_TEXT_ALIGN_LEFT, "AI RULES");
    s_ar_pbadge = ui_rd_make_label(s_ar_screen, 150, 30, 162, 14, UI_COLOR_GREEN, &lv_font_montserrat_10,
                                   LV_TEXT_ALIGN_RIGHT, "0/8 ENABLED");
    s_ar_info   = ui_rd_make_label(s_ar_screen, 8, 45, 304, 12, UI_COLOR_SLATE, &lv_font_montserrat_10,
                                   LV_TEXT_ALIGN_LEFT, "AI not connected");

    /* Shared 6 rows: AI rule list (6 of 8 slots visible, scrolls) and in-place rule editor fields. */
    for (i = 0U; i < UI_AR_VISIBLE_ROWS; i++)
    {
        lv_coord_t const y = (lv_coord_t) (60U + (i * 24U));

        s_ar_rows[i] = ui_rd_make_box(s_ar_screen, 8, y, 304, 22, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 4);
        s_ar_la[i]   = ui_rd_make_label(s_ar_rows[i], 6, 4, 134, 14, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_LEFT, "--");
        s_ar_lb[i]   = ui_rd_make_label(s_ar_rows[i], 142, 4, 156, 14, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_RIGHT, "--");
        ui_bind_click(s_ar_rows[i], ui_on_ar_row, i);
    }
}

static void ui_st_create(void)
{
    lv_obj_t * box;
    lv_obj_t * btn;
    char const * glyph;
    uint32_t i;

    s_st_screen = ui_rd_make_box(NULL, 0, 0, 320, 240, UI_COLOR_SCREEN_BG, UI_COLOR_SCREEN_BG, 0, 0);
    if (NULL == s_st_screen)
    {
        return;
    }
    lv_obj_clear_flag(s_st_screen, LV_OBJ_FLAG_SCROLLABLE);

    /* Status bar (same geometry/palette as the EEZ screens). */
    box  = ui_rd_make_box(s_st_screen, 0, 0, 320, 26, UI_COLOR_SCREEN_BG, UI_COLOR_CARD_BORDER, 0, 0);
    btn  = ui_rd_make_box(box, 5, 4, 18, 18, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 4);
    (void) ui_overlay_icon(btn, R_UI_ICON_HOME_16, 1, 1);
    ui_bind_click(btn, ui_on_home_btn, 0U);

    (void) ui_rd_make_label(box, 30, 6, 100, 14, UI_COLOR_WHITE, &lv_font_montserrat_12, LV_TEXT_ALIGN_LEFT, "Storage");
    s_st_relay_cnt = ui_rd_make_label(box, 132, 6, 36, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                      "R 0/8");
    glyph          = (NULL != objects.relay_wifi) ? lv_label_get_text(objects.relay_wifi) : "W";
    s_st_wifi      = ui_rd_make_label(box, 172, 6, 14, 14, UI_COLOR_GREEN, &lv_font_montserrat_12,
                                      LV_TEXT_ALIGN_LEFT, glyph);
    (void) ui_overlay_icon(box, R_UI_ICON_AI_16, 194, 5);
    s_st_ai_led    = ui_rd_make_box(box, 212, 9, 8, 8, UI_COLOR_GREEN, UI_COLOR_GREEN, 0, 999);
    s_st_clock     = ui_rd_make_label(box, 238, 6, 74, 14, UI_COLOR_SLATE, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                      "12:00");

    /* Footer: soft = back to Settings, hint = run selected storage action. */
    box       = ui_rd_make_box(s_st_screen, 0, 214, 320, 26, UI_COLOR_FOOTER_BG, UI_COLOR_CARD_BORDER, 0, 0);
    s_st_soft = ui_rd_make_label(box, 8, 6, 120, 14, UI_COLOR_FOOTER, &lv_font_montserrat_10, LV_TEXT_ALIGN_LEFT,
                                 UI_GLYPH_LEFT " Settings");
    s_st_hint = ui_rd_make_label(box, 130, 6, 182, 14, UI_COLOR_HINT, &lv_font_montserrat_10, LV_TEXT_ALIGN_RIGHT,
                                 "OK: Run");
    ui_bind_click(s_st_soft, ui_on_soft, 0U);
    ui_bind_click(s_st_hint, ui_on_hint, 0U);
    ui_bind_footer_zones(s_st_hint, s_st_soft);

    s_st_ptitle = ui_rd_make_label(s_st_screen, 8, 30, 170, 14, UI_COLOR_WHITE, &lv_font_montserrat_12,
                                   LV_TEXT_ALIGN_LEFT, "PROGRAM / STORAGE");
    s_st_pbadge = ui_rd_make_label(s_st_screen, 180, 30, 132, 14, UI_COLOR_GREEN, &lv_font_montserrat_10,
                                   LV_TEXT_ALIGN_RIGHT, "SAVED");
    s_st_info   = ui_rd_make_label(s_st_screen, 8, 45, 304, 12, UI_COLOR_SLATE, &lv_font_montserrat_10,
                                   LV_TEXT_ALIGN_LEFT, "Flash ready - no saved config");

    for (i = 0U; i < UI_ST_ROW_COUNT; i++)
    {
        lv_coord_t const y = (lv_coord_t) (60U + (i * 24U));

        s_st_rows[i] = ui_rd_make_box(s_st_screen, 8, y, 304, 22, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 4);
        s_st_la[i]   = ui_rd_make_label(s_st_rows[i], 6, 4, 142, 14, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_LEFT, "--");
        s_st_lb[i]   = ui_rd_make_label(s_st_rows[i], 150, 4, 148, 14, UI_COLOR_WHITE, &lv_font_montserrat_10,
                                        LV_TEXT_ALIGN_RIGHT, "--");
        ui_bind_click(s_st_rows[i], ui_on_st_row, i);
    }
}

/***********************************************************************************************************************
 * Private functions: 4-corner touch calibration overlay (LVGL only, no screens.c changes)
 **********************************************************************************************************************/

static void ui_cal_button_cb(lv_event_t * e)
{
    (void) e;
    ui_cal_done_or_cancel();
}

static void ui_cal_create(void)
{
    lv_obj_t * item;

    s_cal_screen = ui_rd_make_box(NULL, 0, 0, 320, 240, UI_COLOR_SCREEN_BG, UI_COLOR_SCREEN_BG, 0, 0);
    if (NULL == s_cal_screen)
    {
        return;
    }
    lv_obj_clear_flag(s_cal_screen, LV_OBJ_FLAG_SCROLLABLE);

    (void) ui_rd_make_label(s_cal_screen, 40, 8, 240, 14, UI_COLOR_WHITE, &lv_font_montserrat_12,
                            LV_TEXT_ALIGN_CENTER, "TOUCH CALIBRATION");

    s_cal_info = ui_rd_make_label(s_cal_screen, 24, 82, 272, 30, UI_COLOR_HINT, &lv_font_montserrat_10,
                                  LV_TEXT_ALIGN_CENTER, "Tap the highlighted target");
    if (NULL != s_cal_info)
    {
        lv_label_set_long_mode(s_cal_info, LV_LABEL_LONG_WRAP);
    }

    s_cal_live = ui_rd_make_label(s_cal_screen, 20, 122, 280, 14, UI_COLOR_SLATE, &lv_font_montserrat_10,
                                  LV_TEXT_ALIGN_CENTER, "Raw --  Px --");

    s_cal_target = ui_rd_make_box(s_cal_screen, 0, 0, 26, 26, UI_COLOR_SCREEN_BG, UI_COLOR_HINT, 2, 13);
    if (NULL != s_cal_target)
    {
        lv_obj_clear_flag(s_cal_target, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(s_cal_target, LV_OBJ_FLAG_SCROLLABLE);
        item = ui_rd_make_box(s_cal_target, 10, 10, 6, 6, UI_COLOR_AMBER, UI_COLOR_AMBER, 0, 999);
        if (NULL != item)
        {
            lv_obj_clear_flag(item, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
        }
    }

    s_cal_dot = ui_rd_make_box(s_cal_screen, 0, 0, 8, 8, UI_COLOR_GREEN, UI_COLOR_GREEN, 0, 999);
    if (NULL != s_cal_dot)
    {
        lv_obj_clear_flag(s_cal_dot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(s_cal_dot, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(s_cal_dot, LV_OBJ_FLAG_HIDDEN);
    }

    s_cal_btn = ui_rd_make_box(s_cal_screen, 105, 202, 110, 24, UI_COLOR_CARD_BG, UI_COLOR_CARD_BORDER, 1, 6);
    if (NULL != s_cal_btn)
    {
        lv_obj_clear_flag(s_cal_btn, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(s_cal_btn, LV_OBJ_FLAG_CLICKABLE);
        (void) lv_obj_add_event_cb(s_cal_btn, ui_cal_button_cb, LV_EVENT_CLICKED, NULL);
        s_cal_btn_lbl = ui_rd_make_label(s_cal_btn, 2, 4, 104, 14, UI_COLOR_SLATE, &lv_font_montserrat_10,
                                         LV_TEXT_ALIGN_CENTER, "Cancel");
        if (NULL != s_cal_btn_lbl)
        {
            lv_obj_clear_flag(s_cal_btn_lbl, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(s_cal_btn_lbl, LV_OBJ_FLAG_SCROLLABLE);
        }
    }
}

static void ui_cal_show_target(void)
{
    char buff[64];

    s_cal_mode    = UI_CAL_TARGET;
    s_cal_holding = false;
    s_cal_sample_n = 0U;
    s_cal_sum_x    = 0U;
    s_cal_sum_y    = 0U;

    if ((NULL == s_cal_target) || (NULL == s_cal_info) || (NULL == s_cal_live))
    {
        return;
    }

    lv_obj_clear_flag(s_cal_target, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(s_cal_target,
                   (lv_coord_t) ((int32_t) s_cal_target_x[s_cal_step] - 13),
                   (lv_coord_t) ((int32_t) s_cal_target_y[s_cal_step] - 13));
    if (NULL != s_cal_dot)
    {
        lv_obj_add_flag(s_cal_dot, LV_OBJ_FLAG_HIDDEN);
    }
    if (NULL != s_cal_btn)
    {
        lv_obj_clear_flag(s_cal_btn, LV_OBJ_FLAG_CLICKABLE);
    }
    if (NULL != s_cal_btn_lbl)
    {
        ui_set_text(s_cal_btn_lbl, "Cancel");
        ui_set_text_color(s_cal_btn_lbl, UI_COLOR_SLATE);
    }

    (void) snprintf(buff, sizeof(buff), "Tap the highlighted target (%u/%u)\nBACK: cancel",
                    (unsigned int) ((uint32_t) s_cal_step + 1U), (unsigned int) UI_CAL_TARGET_COUNT);
    ui_set_text(s_cal_info, buff);
    ui_set_text_color(s_cal_info, UI_COLOR_HINT);
    ui_set_text(s_cal_live, "Raw --  Px --");
    ui_set_text_color(s_cal_live, UI_COLOR_SLATE);
}

static void ui_cal_show_test(bool saved)
{
    s_cal_mode    = UI_CAL_TEST;
    s_cal_holding = false;
    s_cal_sample_n = 0U;
    s_cal_sum_x    = 0U;
    s_cal_sum_y    = 0U;

    if (NULL != s_cal_target)
    {
        lv_obj_add_flag(s_cal_target, LV_OBJ_FLAG_HIDDEN);
    }
    if (NULL != s_cal_dot)
    {
        lv_obj_add_flag(s_cal_dot, LV_OBJ_FLAG_HIDDEN);
    }
    if (NULL != s_cal_btn)
    {
        lv_obj_add_flag(s_cal_btn, LV_OBJ_FLAG_CLICKABLE);
    }
    if (NULL != s_cal_btn_lbl)
    {
        ui_set_text(s_cal_btn_lbl, "Done");
        ui_set_text_color(s_cal_btn_lbl, UI_COLOR_HINT);
    }
    if (NULL != s_cal_info)
    {
        ui_set_text(s_cal_info, saved ? "Calibration saved.\nTap anywhere to test the mapping." :
                                        "Applied in RAM only (flash save failed).\nTap anywhere to test.");
        ui_set_text_color(s_cal_info, saved ? UI_COLOR_GREEN : UI_COLOR_AMBER);
    }
    if (NULL != s_cal_live)
    {
        ui_set_text(s_cal_live, "Raw --  Px --");
        ui_set_text_color(s_cal_live, UI_COLOR_SLATE);
    }
}

static void ui_cal_capture(uint16_t raw_x, uint16_t raw_y)
{
    uint16_t target[UI_CAL_TARGET_COUNT][2] =
    {
        { s_cal_target_x[0], s_cal_target_y[0] },
        { s_cal_target_x[1], s_cal_target_y[1] },
        { s_cal_target_x[2], s_cal_target_y[2] },
        { s_cal_target_x[3], s_cal_target_y[3] }
    };
    bool saved;

    s_cal_raw[s_cal_step][0] = raw_x;
    s_cal_raw[s_cal_step][1] = raw_y;
    APP_PRINT("[UI][CAL] corner %u raw (%u,%u)\r\n",
              (unsigned int) ((uint32_t) s_cal_step + 1U),
              (unsigned int) raw_x, (unsigned int) raw_y);

    s_cal_step++;
    if (s_cal_step < UI_CAL_TARGET_COUNT)
    {
        ui_cal_show_target();
        return;
    }

    if (!R_DISPLAY_SVC_TouchCalibrationApply(s_cal_raw, target))
    {
        APP_PRINT("[UI][CAL] apply failed: degenerate samples, retry\r\n");
        s_cal_step = 0U;
        ui_cal_show_target();
        ui_set_text(s_cal_info, "Calibration failed (bad points).\nTap target (1/4) to retry.");
        ui_set_text_color(s_cal_info, UI_COLOR_RED);
        return;
    }

    saved = R_DISPLAY_SVC_TouchCalibrationSave();
    if (saved)
    {
        R_APP_Runtime_ShowToast("Touch calibrated");
    }
    else
    {
        APP_PRINT("[UI][CAL] warning: calibration active in RAM but not saved to flash\r\n");
    }
    ui_cal_show_test(saved);
}

static void ui_cal_timer_cb(lv_timer_t * timer)
{
    uint16_t raw[2] = { 0U, 0U };
    bool     pressed;
    bool     raw_ok;
    char     buff[64];

    (void) timer;
    if ((!s_cal_active) || (NULL == s_cal_screen))
    {
        return;
    }

    pressed = R_DISPLAY_SVC_TouchIsPressed();
    raw_ok  = false;
    if (pressed)
    {
        raw_ok = R_DISPLAY_SVC_TouchReadRaw(raw);
    }

    if (UI_CAL_TEST == s_cal_mode)
    {
        if (pressed && raw_ok)
        {
            uint16_t px[2] = { 0U, 0U };

            if (R_DISPLAY_SVC_TouchReadCoordinates(px))
            {
                uint32_t x = (uint32_t) px[0];
                uint32_t y = (uint32_t) px[1];

                if (x >= 320U)
                {
                    x = 319U;
                }
                if (y >= 240U)
                {
                    y = 239U;
                }
                if (NULL != s_cal_dot)
                {
                    lv_obj_set_pos(s_cal_dot, (lv_coord_t) ((int32_t) x - 4), (lv_coord_t) ((int32_t) y - 4));
                    lv_obj_clear_flag(s_cal_dot, LV_OBJ_FLAG_HIDDEN);
                }
                (void) snprintf(buff, sizeof(buff), "Raw %u,%u  Px %u,%u",
                                (unsigned int) raw[0], (unsigned int) raw[1],
                                (unsigned int) px[0], (unsigned int) px[1]);
                ui_set_text(s_cal_live, buff);
                return;
            }
        }
        if (NULL != s_cal_dot)
        {
            lv_obj_add_flag(s_cal_dot, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    /* UI_CAL_TARGET: average a short burst of raw samples, finalize on release. */
    if (pressed && raw_ok)
    {
        if (s_cal_sample_n < UI_CAL_MAX_SAMPLES)
        {
            s_cal_sum_x += (uint32_t) raw[0];
            s_cal_sum_y += (uint32_t) raw[1];
            s_cal_sample_n++;
        }
        s_cal_holding = true;
        (void) snprintf(buff, sizeof(buff), "Raw %u,%u", (unsigned int) raw[0], (unsigned int) raw[1]);
        ui_set_text(s_cal_live, buff);
        return;
    }

    if (!pressed)
    {
        if (s_cal_holding)
        {
            uint8_t const n = s_cal_sample_n;

            s_cal_holding  = false;
            s_cal_sample_n = 0U;
            if (n >= UI_CAL_MIN_SAMPLES)
            {
                uint16_t const ax = (uint16_t) (s_cal_sum_x / (uint32_t) n);
                uint16_t const ay = (uint16_t) (s_cal_sum_y / (uint32_t) n);

                s_cal_sum_x = 0U;
                s_cal_sum_y = 0U;
                ui_cal_capture(ax, ay);
            }
            else
            {
                s_cal_sum_x = 0U;
                s_cal_sum_y = 0U;
            }
        }
    }
}

static void ui_cal_start(void)
{
#if (APP_INPUT_TOUCH_ENABLED == 0)
    R_APP_Runtime_ShowToast("Touch disabled (buttons only)");
    return;
#endif

    if (NULL == s_cal_screen)
    {
        ui_cal_create();
    }
    if (NULL == s_cal_screen)
    {
        return;
    }

    s_cal_active = true;
    s_cal_step   = 0U;
    (void) memset(s_cal_raw, 0, sizeof(s_cal_raw));
    ui_cal_show_target();
    lv_scr_load(s_cal_screen);

    if (NULL == s_cal_timer)
    {
        s_cal_timer = lv_timer_create(ui_cal_timer_cb, UI_CAL_TIMER_MS, NULL);
    }
    else
    {
        lv_timer_set_period(s_cal_timer, UI_CAL_TIMER_MS);
        lv_timer_ready(s_cal_timer);
        lv_timer_resume(s_cal_timer);
    }

    APP_PRINT("[UI][CAL] started\r\n");
}

static void ui_cal_stop(void)
{
    if (NULL != s_cal_timer)
    {
        lv_timer_pause(s_cal_timer);
    }
    s_cal_active   = false;
    s_cal_holding  = false;
    s_cal_sample_n = 0U;
    s_cal_sum_x    = 0U;
    s_cal_sum_y    = 0U;
}

static void ui_cal_done_or_cancel(void)
{
    if (!s_cal_active)
    {
        return;
    }

    ui_cal_stop();
    s_set_view = UI_SET_DISPLAY;
    s_set_ret  = 4U;
    s_sel      = 0U;
    ui_load_eez_screen(SCREEN_ID_SETTINGS);
    R_UI_Adapter_Refresh();
}

/***********************************************************************************************************************
 * Private functions: Siemens-style light theme (2026-12-24)
 *
 * The EEZ-generated screens bake a dark navy theme with bright accent colors that the adapter cannot change
 * without editing generated code. This one-time walk recolors the static parts by luminance: any baked
 * dark background becomes white card surface, any baked light text becomes the primary dark text color
 * (values the adapter refreshes every cycle keep their semantic colors), and switches get a light track
 * with a petrol-blue checked state. Screen roots, footer bars and page titles then get their explicit
 * tints. Runs once from R_UI_Adapter_Init(); runtime refresh paths already use the UI_COLOR_* palette.
 **********************************************************************************************************************/

static uint32_t ui_theme_color_sum(lv_color_t color)
{
    uint32_t const rgb32 = lv_color_to32(color); /* 0xAARRGGBB at any color depth. */

    return (((rgb32 >> 16U) & 0xFFU) + ((rgb32 >> 8U) & 0xFFU) + (rgb32 & 0xFFU));
}

static bool ui_theme_color_light(lv_color_t color)
{
    return (ui_theme_color_sum(color) >= 510U); /* Near-white and bright accents (sky/purple) exceed this. */
}

static bool ui_theme_color_dark(lv_color_t color)
{
    return (ui_theme_color_sum(color) <= 135U); /* Baked EEZ surfaces (0x0d1628..0x1a263e) sum to ~35..85. */
}

/* LVGL's inline style getters return aggregates; the warning belongs to the library, not this walk. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waggregate-return"
static void ui_theme_walk(lv_obj_t * obj, uint32_t depth)
{
    uint32_t child_count;
    uint32_t i;

    if ((NULL == obj) || (depth > 10U))
    {
        return;
    }

    if (lv_obj_check_type(obj, &lv_switch_class))
    {
        lv_obj_set_style_bg_color(obj, lv_color_hex(UI_COLOR_DIM), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(obj, lv_color_hex(UI_COLOR_HINT), LV_PART_MAIN | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(obj, lv_color_hex(UI_COLOR_CARD_BG), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    }
    else if (ui_theme_color_dark(lv_obj_get_style_bg_color(obj, LV_PART_MAIN)))
    {
        ui_set_bg_color(obj, UI_COLOR_CARD_BG);
    }

    if (lv_obj_check_type(obj, &lv_label_class) &&
        ui_theme_color_light(lv_obj_get_style_text_color(obj, LV_PART_MAIN)))
    {
        ui_set_text_color(obj, UI_COLOR_WHITE);
    }

    child_count = lv_obj_get_child_cnt(obj);
    for (i = 0U; i < child_count; i++)
    {
        ui_theme_walk(lv_obj_get_child(obj, (int32_t) i), depth + 1U);
    }
}
#pragma GCC diagnostic pop

static void ui_apply_siemens_theme(void)
{
    lv_obj_t * const roots[15] =
    {
        objects.main_menu, objects.home, objects.programs, objects.program_detail, objects.program_actions,
        objects.ai_modules, objects.ai_detail, objects.ai_actions, objects.relay_control,
        objects.relay_schedule, objects.status_system, objects.status_network, objects.status_diag,
        objects.settings, objects.qr_screen
    };
    lv_obj_t * const footers[15] =
    {
        objects.m_footer, objects.home_footer, objects.programs_footer, objects.program_detail_footer,
        objects.program_actions_footer, objects.ai_modules_footer, objects.ai_detail_footer,
        objects.ai_actions_footer, objects.relay_footer, objects.relay_schedule_footer,
        objects.status_system_footer, objects.status_network_footer, objects.status_diag_footer,
        objects.settings_footer, objects.qr_screen_footer
    };
    lv_obj_t * const titles[15] =
    {
        objects.m_title, objects.home_title, objects.programs_title, objects.program_detail_title,
        objects.program_actions_title, objects.ai_modules_title, objects.ai_detail_title,
        objects.ai_actions_title, objects.relay_title, objects.relay_schedule_title,
        objects.status_system_title, objects.status_network_title, objects.status_diag_title,
        objects.settings_title, objects.qr_screen_title
    };
    lv_obj_t * const ptitles[14] =
    {
        objects.home_ptitle, objects.programs_ptitle, objects.program_detail_ptitle,
        objects.program_actions_ptitle, objects.ai_modules_ptitle, objects.ai_detail_ptitle,
        objects.ai_actions_ptitle, objects.relay_ptitle, objects.relay_schedule_ptitle,
        objects.status_system_ptitle, objects.status_network_ptitle, objects.status_diag_ptitle,
        objects.settings_ptitle, objects.qr_screen_ptitle
    };
    uint32_t i;

    for (i = 0U; i < 15U; i++)
    {
        ui_theme_walk(roots[i], 0U);
        ui_set_bg_color(roots[i], UI_COLOR_SCREEN_BG);
        ui_set_bg_color(footers[i], UI_COLOR_FOOTER_BG);
        ui_set_text_color(titles[i], UI_COLOR_TITLE);
    }
    for (i = 0U; i < 14U; i++)
    {
        ui_set_text_color(ptitles[i], UI_COLOR_TITLE);
    }

    APP_PRINT("[UI] Siemens light theme applied\r\n");
}

/* One-time overwrite of EEZ-generated static texts (screen titles, row key labels, soft labels and
 * menu tile captions) with their canonical English strings, so the dictionary + TC font selection in
 * ui_set_text() applies to them in TW mode. Called once from R_UI_Adapter_Init() after theming.
 * Deliberately skipped: user-data defaults (program/relay names baked into screens.c) and the
 * brand title "Smart AI Relay". */
static void ui_apply_static_labels(void)
{
    /* Screen top titles. */
    ui_set_text(objects.home_title, "Home Overview");
    ui_set_text(objects.programs_title, "Programs");
    ui_set_text(objects.program_detail_title, "Programs");
    ui_set_text(objects.program_actions_title, "Programs");
    ui_set_text(objects.ai_modules_title, "AI Modules");
    ui_set_text(objects.ai_detail_title, "AI Modules");
    ui_set_text(objects.ai_actions_title, "AI Modules");
    ui_set_text(objects.relay_title, "Relay Control");
    ui_set_text(objects.relay_schedule_title, "Relay Control");
    ui_set_text(objects.status_system_title, "System Status");
    ui_set_text(objects.status_network_title, "System Status");
    ui_set_text(objects.status_diag_title, "System Status");

    /* Page titles not driven by refresh. */
    ui_set_text(objects.programs_ptitle, "PROGRAMS");
    ui_set_text(objects.program_actions_ptitle, "PROGRAM ACTIONS");
    ui_set_text(objects.ai_modules_ptitle, "AI MODULES");
    ui_set_text(objects.ai_actions_ptitle, "AI ACTIONS");
    ui_set_text(objects.relay_ptitle, "RELAY CONTROL");
    ui_set_text(objects.relay_schedule_ptitle, "WEEKLY SCHEDULE");
    ui_set_text(objects.status_system_ptitle, "SYSTEM STATUS");
    ui_set_text(objects.status_network_ptitle, "CONNECTIONS");
    ui_set_text(objects.qr_screen_ptitle, "SCAN QR CODE");

    /* Row key labels. */
    ui_set_text(objects.home_k0, "Program");
    ui_set_text(objects.home_k1, "AI Module");
    ui_set_text(objects.home_k2, "Active Relays");
    ui_set_text(objects.home_k3, "Network");
    ui_set_text(objects.home_k4, "Last Event");
    ui_set_text(objects.program_detail_k1, "AI Status");
    ui_set_text(objects.program_detail_k2, "Rules / Relays");
    ui_set_text(objects.ai_detail_k0, "Hardware / Port");
    ui_set_text(objects.ai_detail_k2, "Last Result");
    ui_set_text(objects.relay_schedule_k1, "Slot");
    ui_set_text(objects.relay_schedule_k2, "Days");
    ui_set_text(objects.relay_schedule_k3, "ON / OFF");
    ui_set_text(objects.relay_schedule_k4, "Status");
    ui_set_text(objects.status_system_k1, "AI Module");
    ui_set_text(objects.status_system_k2, "Relays / Warnings");
    ui_set_text(objects.status_system_k3, "Uptime / FW");
    ui_set_text(objects.status_network_k1, "Local IP");
    ui_set_text(objects.qr_screen_k0, "Local Web");
    ui_set_text(objects.qr_screen_k1, "Open on phone");
    ui_set_text(objects.qr_screen_k2, "PIN expires in");

    /* Soft (back) labels with chevron glyphs. */
    ui_set_text(objects.program_detail_soft, UI_GLYPH_LEFT "List");
    ui_set_text(objects.program_actions_soft, UI_GLYPH_LEFT "Details");
    ui_set_text(objects.ai_detail_soft, UI_GLYPH_LEFT "Modules");
    ui_set_text(objects.ai_actions_soft, UI_GLYPH_LEFT "Details");
    ui_set_text(objects.relay_schedule_soft, UI_GLYPH_LEFT "Relays");
    ui_set_text(objects.status_network_soft, UI_GLYPH_LEFT "System");

    /* Main-menu tile captions. */
    ui_set_text(objects.m_tile_home_lbl, "Home");
    ui_set_text(objects.m_tile_program_lbl, "Program");
    ui_set_text(objects.m_tile_ai_lbl, "AI Module");
    ui_set_text(objects.m_tile_relay_lbl, "Relays");
    ui_set_text(objects.m_tile_status_lbl, "Status");
    ui_set_text(objects.m_tile_user_lbl, "Settings");
}

/*******************************************************************************************************************//**
 * @brief Binds status bars/inputs, creates the dynamic screens, applies the theme and loads HOME.
 **********************************************************************************************************************/

void R_UI_Adapter_Init(void)
{
    if (s_initialized)
    {
        return;
    }

    s_rng_state = lv_tick_get() ^ 0x9E3779B9UL;
    if (0U == s_rng_state)
    {
        s_rng_state = 0xA5A5A5A5UL;
    }

    ui_bind_statusbars();
    ui_bind_inputs();

    s_screen        = SCREEN_ID_HOME;
    s_hw_focus      = false;
    s_sel           = 0U;
    s_menu_sel      = 0U;
    s_relay_sel     = 0U;
    s_sched_relay   = 0U;
    s_sched_slot    = 0U;
    s_sched_row     = 0U;
    s_sched_day     = 0U;
    s_sched_field   = 0U;
    s_sw_syncing    = false;
    s_set_view      = UI_SET_LIST;
    s_set_ret       = 0U;
    s_confirm       = UI_CONFIRM_NONE;
    s_confirm_until = 0U;
    s_dt_year       = 2026U;
    s_dt_month      = 1U;
    s_dt_day        = 1U;
    s_dt_hour       = 0U;
    s_dt_minute     = 0U;
    s_diag_view     = UI_DIAG_MAIN;
    s_diag_page     = 0U;
    s_qr_pin        = 0U;
    s_qr_deadline   = 0U;
    s_rd_active     = false;
    s_rd_channel    = 0U;
    s_rd_sel        = 0U;
    s_ar_active     = false;
    s_ar_edit       = false;
    s_ar_sel        = 0U;
    s_ar_top        = 0U;
    s_ar_field      = 0U;
    s_st_active     = false;
    s_st_sel        = 0U;
    s_cal_active    = false;
    s_cal_mode      = UI_CAL_TARGET;
    s_cal_step      = 0U;
    s_cal_holding   = false;
    s_cal_sample_n  = 0U;
    s_cal_sum_x     = 0U;
    s_cal_sum_y     = 0U;
    s_lang_pending  = false;

    /* Restore the persisted UI language (snapshot was already restored from Data Flash at boot). */
    {
        r_app_snapshot_t const * snap0 = R_APP_Runtime_GetSnapshot();

        s_lang = ((NULL != snap0) && (R_APP_LANG_TW == snap0->language)) ? R_APP_LANG_TW : R_APP_LANG_EN;
    }

    ui_rd_create();
    ui_ar_create();
    ui_st_create();
    ui_apply_icon_overlays();
    ui_apply_siemens_theme();
    ui_apply_static_labels();

    /* Scannable QR widget in the free strip below the info card (the EEZ screen has no QR widget). */
    s_qr_widget = lv_qrcode_create(objects.qr_screen, 68, lv_color_hex(UI_COLOR_WHITE), lv_color_hex(0xFFFFFFU));
    if (NULL != s_qr_widget)
    {
        lv_obj_set_pos(s_qr_widget, 126, 142);
        lv_obj_clear_flag(s_qr_widget, LV_OBJ_FLAG_SCROLLABLE);
    }

    /* Complete the initial HOME load instantly (cancel any boot fade started by generated ui_init()). */
    ui_load_eez_screen(SCREEN_ID_HOME);

    s_initialized = true;
    R_UI_Adapter_Refresh();
}

/*******************************************************************************************************************//**
 * @brief Refreshes status bars and the active screen labels from the snapshot (on-change only).
 **********************************************************************************************************************/

void R_UI_Adapter_Refresh(void)
{
    r_app_snapshot_t const * s;

    if (!s_initialized)
    {
        return;
    }

    s = R_APP_Runtime_GetSnapshot();
    if (NULL == s)
    {
        return;
    }

    /* Adopt a language changed outside the adapter (e.g. Load Config), but not while a toggle command is
     * still waiting for the runtime to apply it to the snapshot on the next loop iteration. */
    {
        uint8_t const snap_lang = (R_APP_LANG_TW == s->language) ? R_APP_LANG_TW : R_APP_LANG_EN;

        if (snap_lang == s_lang)
        {
            s_lang_pending = false;
        }
        else if (!s_lang_pending)
        {
            s_lang = snap_lang;
        }
    }

    if (s_cal_active)
    {
        return;
    }

    ui_refresh_statusbars(s);

    if (s_rd_active)
    {
        ui_refresh_relay_details(s);
        return;
    }

    if (s_ar_active)
    {
        ui_refresh_ai_rules(s);
        return;
    }

    if (s_st_active)
    {
        ui_refresh_storage(s);
        return;
    }

    switch (s_screen)
    {
        case SCREEN_ID_MAIN_MENU: ui_refresh_main_menu(s); break;
        case SCREEN_ID_HOME: ui_refresh_home(s); break;
        case SCREEN_ID_PROGRAMS: ui_refresh_programs(s); break;
        case SCREEN_ID_PROGRAM_DETAIL: ui_refresh_program_detail(s); break;
        case SCREEN_ID_PROGRAM_ACTIONS: ui_refresh_program_actions(s); break;
        case SCREEN_ID_AI_MODULES: ui_refresh_ai_modules(s); break;
        case SCREEN_ID_AI_DETAIL: ui_refresh_ai_detail(s); break;
        case SCREEN_ID_AI_ACTIONS: ui_refresh_ai_actions(s); break;
        case SCREEN_ID_RELAY_CONTROL: ui_refresh_relay_control(s); break;
        case SCREEN_ID_RELAY_SCHEDULE: ui_refresh_relay_schedule(s); break;
        case SCREEN_ID_STATUS_SYSTEM: ui_refresh_status_system(s); break;
        case SCREEN_ID_STATUS_NETWORK: ui_refresh_status_network(s); break;
        case SCREEN_ID_STATUS_DIAG: ui_refresh_status_diag(s); break;
        case SCREEN_ID_SETTINGS: ui_refresh_settings(s); break;
        case SCREEN_ID_QR_SCREEN: ui_refresh_qr(s); break;
        default: break;
    }
}

/*******************************************************************************************************************//**
 * @brief Consumes physical-button actions into navigation/selection (touch comes via LVGL events).
 **********************************************************************************************************************/

void R_UI_Adapter_ProcessInput(void)
{
    uint32_t actions;

    if (!s_initialized)
    {
        return;
    }

#if (APP_INPUT_BTN_ENABLED == 0)
    /* Touch-only mode (APP_INPUT_MODE_SELECT): no button actions exist; LVGL touch handlers drive the UI. */
    return;
#endif

    actions = R_APP_Runtime_ConsumeButtonActions();
    if (0U == actions)
    {
        return;
    }

    if (0U != (actions & R_BTN_SVC_ACTION_FRONT))
    {
        if (s_cal_active)
        {
            ui_cal_stop();
        }
        ui_goto(SCREEN_ID_MAIN_MENU);
        return;
    }

    if (0U != (actions & R_BTN_SVC_ACTION_BACK))
    {
        ui_do_back();
        return;
    }

    if (s_cal_active)
    {
        return;
    }

    if (0U != (actions & (R_BTN_SVC_ACTION_UP | R_BTN_SVC_ACTION_DOWN | R_BTN_SVC_ACTION_LEFT |
                          R_BTN_SVC_ACTION_RIGHT)))
    {
        s_hw_focus = true;
        if (0U != (actions & R_BTN_SVC_ACTION_UP))
        {
            ui_do_move(UI_DIR_UP);
        }
        if (0U != (actions & R_BTN_SVC_ACTION_DOWN))
        {
            ui_do_move(UI_DIR_DOWN);
        }
        if (0U != (actions & R_BTN_SVC_ACTION_LEFT))
        {
            ui_do_move(UI_DIR_LEFT);
        }
        if (0U != (actions & R_BTN_SVC_ACTION_RIGHT))
        {
            ui_do_move(UI_DIR_RIGHT);
        }
    }

    if (0U != (actions & R_BTN_SVC_ACTION_SELECT))
    {
        ui_do_select();
    }

    R_UI_Adapter_Refresh();
}
