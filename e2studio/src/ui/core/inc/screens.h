#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl/lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_MAIN_MENU = 1,
    SCREEN_ID_HOME = 2,
    SCREEN_ID_PROGRAMS = 3,
    SCREEN_ID_PROGRAM_DETAIL = 4,
    SCREEN_ID_PROGRAM_ACTIONS = 5,
    SCREEN_ID_AI_MODULES = 6,
    SCREEN_ID_AI_DETAIL = 7,
    SCREEN_ID_AI_ACTIONS = 8,
    SCREEN_ID_RELAY_CONTROL = 9,
    SCREEN_ID_RELAY_SCHEDULE = 10,
    SCREEN_ID_STATUS_SYSTEM = 11,
    SCREEN_ID_STATUS_NETWORK = 12,
    SCREEN_ID_STATUS_DIAG = 13,
    SCREEN_ID_SETTINGS = 14,
    SCREEN_ID_QR_SCREEN = 15,
    _SCREEN_ID_LAST = 15
};

typedef struct _objects_t {
    lv_obj_t *main_menu;
    lv_obj_t *home;
    lv_obj_t *programs;
    lv_obj_t *program_detail;
    lv_obj_t *program_actions;
    lv_obj_t *ai_modules;
    lv_obj_t *ai_detail;
    lv_obj_t *ai_actions;
    lv_obj_t *relay_control;
    lv_obj_t *relay_schedule;
    lv_obj_t *status_system;
    lv_obj_t *status_network;
    lv_obj_t *status_diag;
    lv_obj_t *settings;
    lv_obj_t *qr_screen;
    lv_obj_t *m_statusbar;
    lv_obj_t *m_btn_home;
    lv_obj_t *m_btn_home_ic;
    lv_obj_t *m_title;
    lv_obj_t *m_relay_cnt;
    lv_obj_t *m_wifi;
    lv_obj_t *m_ai;
    lv_obj_t *m_ai_led;
    lv_obj_t *m_clock;
    lv_obj_t *m_footer;
    lv_obj_t *m_soft;
    lv_obj_t *m_hint;
    lv_obj_t *m_tile_home;
    lv_obj_t *m_tile_home_ico;
    lv_obj_t *m_tile_home_sym;
    lv_obj_t *m_tile_home_lbl;
    lv_obj_t *m_tile_program;
    lv_obj_t *m_tile_program_ico;
    lv_obj_t *m_tile_program_sym;
    lv_obj_t *m_tile_program_lbl;
    lv_obj_t *m_tile_ai;
    lv_obj_t *m_tile_ai_ico;
    lv_obj_t *m_tile_ai_sym;
    lv_obj_t *m_tile_ai_lbl;
    lv_obj_t *m_tile_relay;
    lv_obj_t *m_tile_relay_ico;
    lv_obj_t *m_tile_relay_sym;
    lv_obj_t *m_tile_relay_lbl;
    lv_obj_t *m_tile_status;
    lv_obj_t *m_tile_status_ico;
    lv_obj_t *m_tile_status_sym;
    lv_obj_t *m_tile_status_lbl;
    lv_obj_t *m_tile_user;
    lv_obj_t *m_tile_user_ico;
    lv_obj_t *m_tile_user_sym;
    lv_obj_t *m_tile_user_lbl;
    lv_obj_t *home_statusbar;
    lv_obj_t *home_btn_home;
    lv_obj_t *home_btn_home_ic;
    lv_obj_t *home_title;
    lv_obj_t *home_relay_cnt;
    lv_obj_t *home_wifi;
    lv_obj_t *home_ai;
    lv_obj_t *home_ai_led;
    lv_obj_t *home_clock;
    lv_obj_t *home_footer;
    lv_obj_t *home_soft;
    lv_obj_t *home_hint;
    lv_obj_t *home_ptitle;
    lv_obj_t *home_pbadge;
    lv_obj_t *home_card;
    lv_obj_t *home_k0;
    lv_obj_t *home_v0;
    lv_obj_t *home_k1;
    lv_obj_t *home_v1;
    lv_obj_t *home_k2;
    lv_obj_t *home_v2;
    lv_obj_t *home_k3;
    lv_obj_t *home_v3;
    lv_obj_t *home_k4;
    lv_obj_t *home_v4;
    lv_obj_t *programs_statusbar;
    lv_obj_t *programs_btn_home;
    lv_obj_t *programs_btn_home_ic;
    lv_obj_t *programs_title;
    lv_obj_t *programs_relay_cnt;
    lv_obj_t *programs_wifi;
    lv_obj_t *programs_ai;
    lv_obj_t *programs_ai_led;
    lv_obj_t *programs_clock;
    lv_obj_t *programs_footer;
    lv_obj_t *programs_soft;
    lv_obj_t *programs_hint;
    lv_obj_t *programs_ptitle;
    lv_obj_t *programs_pbadge;
    lv_obj_t *programs_list;
    lv_obj_t *programs_item0;
    lv_obj_t *programs_item0_a;
    lv_obj_t *programs_item0_b;
    lv_obj_t *programs_item1;
    lv_obj_t *programs_item1_a;
    lv_obj_t *programs_item1_b;
    lv_obj_t *programs_item2;
    lv_obj_t *programs_item2_a;
    lv_obj_t *programs_item2_b;
    lv_obj_t *programs_item3;
    lv_obj_t *programs_item3_a;
    lv_obj_t *programs_item3_b;
    lv_obj_t *program_detail_statusbar;
    lv_obj_t *program_detail_btn_home;
    lv_obj_t *program_detail_btn_home_ic;
    lv_obj_t *program_detail_title;
    lv_obj_t *program_detail_relay_cnt;
    lv_obj_t *program_detail_wifi;
    lv_obj_t *program_detail_ai;
    lv_obj_t *program_detail_ai_led;
    lv_obj_t *program_detail_clock;
    lv_obj_t *program_detail_footer;
    lv_obj_t *program_detail_soft;
    lv_obj_t *program_detail_hint;
    lv_obj_t *program_detail_ptitle;
    lv_obj_t *program_detail_pbadge;
    lv_obj_t *program_detail_card;
    lv_obj_t *program_detail_k0;
    lv_obj_t *program_detail_v0;
    lv_obj_t *program_detail_k1;
    lv_obj_t *program_detail_v1;
    lv_obj_t *program_detail_k2;
    lv_obj_t *program_detail_v2;
    lv_obj_t *program_detail_k3;
    lv_obj_t *program_detail_v3;
    lv_obj_t *program_actions_statusbar;
    lv_obj_t *program_actions_btn_home;
    lv_obj_t *program_actions_btn_home_ic;
    lv_obj_t *program_actions_title;
    lv_obj_t *program_actions_relay_cnt;
    lv_obj_t *program_actions_wifi;
    lv_obj_t *program_actions_ai;
    lv_obj_t *program_actions_ai_led;
    lv_obj_t *program_actions_clock;
    lv_obj_t *program_actions_footer;
    lv_obj_t *program_actions_soft;
    lv_obj_t *program_actions_hint;
    lv_obj_t *program_actions_ptitle;
    lv_obj_t *program_actions_pbadge;
    lv_obj_t *program_actions_list;
    lv_obj_t *program_actions_item0;
    lv_obj_t *program_actions_item0_a;
    lv_obj_t *program_actions_item0_b;
    lv_obj_t *program_actions_item1;
    lv_obj_t *program_actions_item1_a;
    lv_obj_t *program_actions_item1_b;
    lv_obj_t *program_actions_item2;
    lv_obj_t *program_actions_item2_a;
    lv_obj_t *program_actions_item2_b;
    lv_obj_t *ai_modules_statusbar;
    lv_obj_t *ai_modules_btn_home;
    lv_obj_t *ai_modules_btn_home_ic;
    lv_obj_t *ai_modules_title;
    lv_obj_t *ai_modules_relay_cnt;
    lv_obj_t *ai_modules_wifi;
    lv_obj_t *ai_modules_ai;
    lv_obj_t *ai_modules_ai_led;
    lv_obj_t *ai_modules_clock;
    lv_obj_t *ai_modules_footer;
    lv_obj_t *ai_modules_soft;
    lv_obj_t *ai_modules_hint;
    lv_obj_t *ai_modules_ptitle;
    lv_obj_t *ai_modules_pbadge;
    lv_obj_t *ai_modules_list;
    lv_obj_t *ai_modules_item0;
    lv_obj_t *ai_modules_item0_a;
    lv_obj_t *ai_modules_item0_b;
    lv_obj_t *ai_detail_statusbar;
    lv_obj_t *ai_detail_btn_home;
    lv_obj_t *ai_detail_btn_home_ic;
    lv_obj_t *ai_detail_title;
    lv_obj_t *ai_detail_relay_cnt;
    lv_obj_t *ai_detail_wifi;
    lv_obj_t *ai_detail_ai;
    lv_obj_t *ai_detail_ai_led;
    lv_obj_t *ai_detail_clock;
    lv_obj_t *ai_detail_footer;
    lv_obj_t *ai_detail_soft;
    lv_obj_t *ai_detail_hint;
    lv_obj_t *ai_detail_ptitle;
    lv_obj_t *ai_detail_pbadge;
    lv_obj_t *ai_detail_card;
    lv_obj_t *ai_detail_k0;
    lv_obj_t *ai_detail_v0;
    lv_obj_t *ai_detail_k1;
    lv_obj_t *ai_detail_v1;
    lv_obj_t *ai_detail_k2;
    lv_obj_t *ai_detail_v2;
    lv_obj_t *ai_detail_k3;
    lv_obj_t *ai_detail_v3;
    lv_obj_t *ai_actions_statusbar;
    lv_obj_t *ai_actions_btn_home;
    lv_obj_t *ai_actions_btn_home_ic;
    lv_obj_t *ai_actions_title;
    lv_obj_t *ai_actions_relay_cnt;
    lv_obj_t *ai_actions_wifi;
    lv_obj_t *ai_actions_ai;
    lv_obj_t *ai_actions_ai_led;
    lv_obj_t *ai_actions_clock;
    lv_obj_t *ai_actions_footer;
    lv_obj_t *ai_actions_soft;
    lv_obj_t *ai_actions_hint;
    lv_obj_t *ai_actions_ptitle;
    lv_obj_t *ai_actions_pbadge;
    lv_obj_t *ai_actions_list;
    lv_obj_t *ai_actions_item0;
    lv_obj_t *ai_actions_item0_a;
    lv_obj_t *ai_actions_item0_b;
    lv_obj_t *ai_actions_item1;
    lv_obj_t *ai_actions_item1_a;
    lv_obj_t *ai_actions_item1_b;
    lv_obj_t *ai_actions_item2;
    lv_obj_t *ai_actions_item2_a;
    lv_obj_t *ai_actions_item2_b;
    lv_obj_t *ai_actions_item3;
    lv_obj_t *ai_actions_item3_a;
    lv_obj_t *ai_actions_item3_b;
    lv_obj_t *relay_statusbar;
    lv_obj_t *relay_btn_home;
    lv_obj_t *relay_btn_home_ic;
    lv_obj_t *relay_title;
    lv_obj_t *relay_relay_cnt;
    lv_obj_t *relay_wifi;
    lv_obj_t *relay_ai;
    lv_obj_t *relay_ai_led;
    lv_obj_t *relay_clock;
    lv_obj_t *relay_footer;
    lv_obj_t *relay_soft;
    lv_obj_t *relay_hint;
    lv_obj_t *relay_ptitle;
    lv_obj_t *relay_pbadge;
    lv_obj_t *relay_card0;
    lv_obj_t *relay_card0_n;
    lv_obj_t *relay_card0_d;
    lv_obj_t *relay_sw0;
    lv_obj_t *relay_card1;
    lv_obj_t *relay_card1_n;
    lv_obj_t *relay_card1_d;
    lv_obj_t *relay_sw1;
    lv_obj_t *relay_card2;
    lv_obj_t *relay_card2_n;
    lv_obj_t *relay_card2_d;
    lv_obj_t *relay_sw2;
    lv_obj_t *relay_card3;
    lv_obj_t *relay_card3_n;
    lv_obj_t *relay_card3_d;
    lv_obj_t *relay_sw3;
    lv_obj_t *relay_card4;
    lv_obj_t *relay_card4_n;
    lv_obj_t *relay_card4_d;
    lv_obj_t *relay_sw4;
    lv_obj_t *relay_card5;
    lv_obj_t *relay_card5_n;
    lv_obj_t *relay_card5_d;
    lv_obj_t *relay_sw5;
    lv_obj_t *relay_card6;
    lv_obj_t *relay_card6_n;
    lv_obj_t *relay_card6_d;
    lv_obj_t *relay_sw6;
    lv_obj_t *relay_card7;
    lv_obj_t *relay_card7_n;
    lv_obj_t *relay_card7_d;
    lv_obj_t *relay_sw7;
    lv_obj_t *relay_schedule_statusbar;
    lv_obj_t *relay_schedule_btn_home;
    lv_obj_t *relay_schedule_btn_home_ic;
    lv_obj_t *relay_schedule_title;
    lv_obj_t *relay_schedule_relay_cnt;
    lv_obj_t *relay_schedule_wifi;
    lv_obj_t *relay_schedule_ai;
    lv_obj_t *relay_schedule_ai_led;
    lv_obj_t *relay_schedule_clock;
    lv_obj_t *relay_schedule_footer;
    lv_obj_t *relay_schedule_soft;
    lv_obj_t *relay_schedule_hint;
    lv_obj_t *relay_schedule_ptitle;
    lv_obj_t *relay_schedule_pbadge;
    lv_obj_t *relay_schedule_card;
    lv_obj_t *relay_schedule_k0;
    lv_obj_t *relay_schedule_v0;
    lv_obj_t *relay_schedule_k1;
    lv_obj_t *relay_schedule_v1;
    lv_obj_t *relay_schedule_k2;
    lv_obj_t *relay_schedule_v2;
    lv_obj_t *relay_schedule_k3;
    lv_obj_t *relay_schedule_v3;
    lv_obj_t *relay_schedule_k4;
    lv_obj_t *relay_schedule_v4;
    lv_obj_t *status_system_statusbar;
    lv_obj_t *status_system_btn_home;
    lv_obj_t *status_system_btn_home_ic;
    lv_obj_t *status_system_title;
    lv_obj_t *status_system_relay_cnt;
    lv_obj_t *status_system_wifi;
    lv_obj_t *status_system_ai;
    lv_obj_t *status_system_ai_led;
    lv_obj_t *status_system_clock;
    lv_obj_t *status_system_footer;
    lv_obj_t *status_system_soft;
    lv_obj_t *status_system_hint;
    lv_obj_t *status_system_ptitle;
    lv_obj_t *status_system_pbadge;
    lv_obj_t *status_system_card;
    lv_obj_t *status_system_k0;
    lv_obj_t *status_system_v0;
    lv_obj_t *status_system_k1;
    lv_obj_t *status_system_v1;
    lv_obj_t *status_system_k2;
    lv_obj_t *status_system_v2;
    lv_obj_t *status_system_k3;
    lv_obj_t *status_system_v3;
    lv_obj_t *status_network_statusbar;
    lv_obj_t *status_network_btn_home;
    lv_obj_t *status_network_btn_home_ic;
    lv_obj_t *status_network_title;
    lv_obj_t *status_network_relay_cnt;
    lv_obj_t *status_network_wifi;
    lv_obj_t *status_network_ai;
    lv_obj_t *status_network_ai_led;
    lv_obj_t *status_network_clock;
    lv_obj_t *status_network_footer;
    lv_obj_t *status_network_soft;
    lv_obj_t *status_network_hint;
    lv_obj_t *status_network_ptitle;
    lv_obj_t *status_network_pbadge;
    lv_obj_t *status_network_card;
    lv_obj_t *status_network_k0;
    lv_obj_t *status_network_v0;
    lv_obj_t *status_network_k1;
    lv_obj_t *status_network_v1;
    lv_obj_t *status_network_k2;
    lv_obj_t *status_network_v2;
    lv_obj_t *status_network_k3;
    lv_obj_t *status_network_v3;
    lv_obj_t *status_diag_statusbar;
    lv_obj_t *status_diag_btn_home;
    lv_obj_t *status_diag_btn_home_ic;
    lv_obj_t *status_diag_title;
    lv_obj_t *status_diag_relay_cnt;
    lv_obj_t *status_diag_wifi;
    lv_obj_t *status_diag_ai;
    lv_obj_t *status_diag_ai_led;
    lv_obj_t *status_diag_clock;
    lv_obj_t *status_diag_footer;
    lv_obj_t *status_diag_soft;
    lv_obj_t *status_diag_hint;
    lv_obj_t *status_diag_ptitle;
    lv_obj_t *status_diag_pbadge;
    lv_obj_t *status_diag_list;
    lv_obj_t *status_diag_item0;
    lv_obj_t *status_diag_item0_a;
    lv_obj_t *status_diag_item0_b;
    lv_obj_t *status_diag_item1;
    lv_obj_t *status_diag_item1_a;
    lv_obj_t *status_diag_item1_b;
    lv_obj_t *status_diag_item2;
    lv_obj_t *status_diag_item2_a;
    lv_obj_t *status_diag_item2_b;
    lv_obj_t *settings_statusbar;
    lv_obj_t *settings_btn_home;
    lv_obj_t *settings_btn_home_ic;
    lv_obj_t *settings_title;
    lv_obj_t *settings_relay_cnt;
    lv_obj_t *settings_wifi;
    lv_obj_t *settings_ai;
    lv_obj_t *settings_ai_led;
    lv_obj_t *settings_clock;
    lv_obj_t *settings_footer;
    lv_obj_t *settings_soft;
    lv_obj_t *settings_hint;
    lv_obj_t *settings_ptitle;
    lv_obj_t *settings_pbadge;
    lv_obj_t *settings_list;
    lv_obj_t *settings_item0;
    lv_obj_t *settings_item0_a;
    lv_obj_t *settings_item0_b;
    lv_obj_t *settings_item1;
    lv_obj_t *settings_item1_a;
    lv_obj_t *settings_item1_b;
    lv_obj_t *settings_item2;
    lv_obj_t *settings_item2_a;
    lv_obj_t *settings_item2_b;
    lv_obj_t *settings_item3;
    lv_obj_t *settings_item3_a;
    lv_obj_t *settings_item3_b;
    lv_obj_t *settings_item4;
    lv_obj_t *settings_item4_a;
    lv_obj_t *settings_item4_b;
    lv_obj_t *settings_item5;
    lv_obj_t *settings_item5_a;
    lv_obj_t *settings_item5_b;
    lv_obj_t *settings_item6;
    lv_obj_t *settings_item6_a;
    lv_obj_t *settings_item6_b;
    lv_obj_t *settings_item7;
    lv_obj_t *settings_item7_a;
    lv_obj_t *settings_item7_b;
    lv_obj_t *settings_item8;
    lv_obj_t *settings_item8_a;
    lv_obj_t *settings_item8_b;
    lv_obj_t *settings_item9;
    lv_obj_t *settings_item9_a;
    lv_obj_t *settings_item9_b;
    lv_obj_t *qr_screen_statusbar;
    lv_obj_t *qr_screen_btn_home;
    lv_obj_t *qr_screen_btn_home_ic;
    lv_obj_t *qr_screen_title;
    lv_obj_t *qr_screen_relay_cnt;
    lv_obj_t *qr_screen_wifi;
    lv_obj_t *qr_screen_ai;
    lv_obj_t *qr_screen_ai_led;
    lv_obj_t *qr_screen_clock;
    lv_obj_t *qr_screen_footer;
    lv_obj_t *qr_screen_soft;
    lv_obj_t *qr_screen_hint;
    lv_obj_t *qr_screen_ptitle;
    lv_obj_t *qr_screen_pbadge;
    lv_obj_t *qr_screen_card;
    lv_obj_t *qr_screen_k0;
    lv_obj_t *qr_screen_v0;
    lv_obj_t *qr_screen_k1;
    lv_obj_t *qr_screen_v1;
    lv_obj_t *qr_screen_k2;
    lv_obj_t *qr_screen_v2;
} objects_t;

extern objects_t objects;

void create_screen_main_menu();
void tick_screen_main_menu();

void create_screen_home();
void tick_screen_home();

void create_screen_programs();
void tick_screen_programs();

void create_screen_program_detail();
void tick_screen_program_detail();

void create_screen_program_actions();
void tick_screen_program_actions();

void create_screen_ai_modules();
void tick_screen_ai_modules();

void create_screen_ai_detail();
void tick_screen_ai_detail();

void create_screen_ai_actions();
void tick_screen_ai_actions();

void create_screen_relay_control();
void tick_screen_relay_control();

void create_screen_relay_schedule();
void tick_screen_relay_schedule();

void create_screen_status_system();
void tick_screen_status_system();

void create_screen_status_network();
void tick_screen_status_network();

void create_screen_status_diag();
void tick_screen_status_diag();

void create_screen_settings();
void tick_screen_settings();

void create_screen_qr_screen();
void tick_screen_qr_screen();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/