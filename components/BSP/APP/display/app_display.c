#include "display/app_display.h"
#include "app_main.h"
#include "display/app_display_pet.h"
#include "display/app_display_theme.h"
#include "display/lcd_dev.h"
#include "display/lvgl_display.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum
{
    BTN_MODE_UNINIT = 0,
    BTN_MODE_IDLE,
    BTN_MODE_SYNC,
    BTN_MODE_SYNCED,
    BTN_MODE_ANGRY,
    BTN_MODE_FAIL_WIFI,
    BTN_MODE_FAIL_DATA,
} btn_mode_t;

/* ==========================================================================
 * 控件句柄与运行态（全部位于 UI 任务单线程访问）
 * ========================================================================== */
static lv_obj_t *s_date_label;
static lv_obj_t *s_city_wifi_label;

static lv_obj_t *s_hour_label;
static lv_obj_t *s_colon_label;
static lv_obj_t *s_min_label;
static lv_obj_t *s_sec_label;
static lv_obj_t *s_delta_label;

static lv_obj_t *s_indoor_temp_label;
static lv_obj_t *s_indoor_unit_label;
static lv_obj_t *s_indoor_humi_label;
static lv_obj_t *s_indoor_bar;

static lv_obj_t *s_card_out;
static lv_obj_t *s_dot_out;
static lv_obj_t *s_outdoor_temp_label;
static lv_obj_t *s_outdoor_unit_label;
static lv_obj_t *s_outdoor_humi_label;
static lv_obj_t *s_outdoor_bar;

static lv_obj_t *s_btn_refresh;
static lv_obj_t *s_btn_label;
static lv_obj_t *s_btn_dots[3];

static lv_timer_t *s_hint_timer;

static bool s_has_indoor_val;
static int32_t s_cur_in_temp_x10;
static int32_t s_cur_in_humi_x10;
static int32_t s_disp_in_temp_x10;
static int32_t s_disp_in_humi_x10;

static bool s_has_outdoor_val;
static int32_t s_cur_out_temp;
static int32_t s_cur_out_humi;
static int32_t s_disp_out_temp;
static int32_t s_disp_out_humi;

static bool s_wifi_online;
static bool s_wifi_failed;
static bool s_was_refreshing;
static uint32_t s_seen_refresh_seq;
static btn_mode_t s_btn_mode = BTN_MODE_UNINIT;
static bool s_hint_btn_active;
static const char *s_synced_btn_text;
static uint8_t s_fresh_tap_count;
static uint32_t s_last_fresh_tap_ms;
static int s_last_sec = -1;

/* ==========================================================================
 * 辅助函数与动画回调
 * ========================================================================== */
static void format_tenths(char *buf, size_t cap, int32_t val_x10)
{
    const long mag = (val_x10 < 0) ? -(long)val_x10 : (long)val_x10;
    snprintf(buf, cap, "%s%ld.%ld", val_x10 < 0 ? "-" : "", mag / 10, mag % 10);
}

static void anim_btn_shake_cb(void *var, int32_t progress)
{
    (void)var;
    lv_obj_set_x(s_btn_refresh, BTN_BASE_X + sample_damped_shake(progress, 5));
}

static void anim_btn_recoil_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t dy = sample_recoil_bounce(progress, 3);
    lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 14, -dy);
}

static void anim_in_temp_cb(void *var, int32_t v)
{
    (void)var;
    char text[16];
    s_disp_in_temp_x10 = v;
    format_tenths(text, sizeof(text), v);
    set_text_if_changed(s_indoor_temp_label, text);
    lv_obj_update_layout(s_indoor_temp_label);
    lv_obj_align_to(s_indoor_unit_label, s_indoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);
}

static void anim_in_humi_cb(void *var, int32_t v)
{
    (void)var;
    char num[16];
    char text[28];
    s_disp_in_humi_x10 = v;
    format_tenths(num, sizeof(num), v);
    snprintf(text, sizeof(text), LV_SYMBOL_TINT " %s%%", num);
    set_text_if_changed(s_indoor_humi_label, text);
}

static void anim_out_temp_cb(void *var, int32_t v)
{
    (void)var;
    char text[16];
    s_disp_out_temp = v;
    snprintf(text, sizeof(text), "%ld", (long)v);
    set_text_if_changed(s_outdoor_temp_label, text);
    lv_obj_update_layout(s_outdoor_temp_label);
    lv_obj_align_to(s_outdoor_unit_label, s_outdoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);
}

static void anim_out_humi_cb(void *var, int32_t v)
{
    (void)var;
    char text[28];
    s_disp_out_humi = v;
    snprintf(text, sizeof(text), LV_SYMBOL_TINT " %ld%%", (long)v);
    set_text_if_changed(s_outdoor_humi_label, text);
}

static void start_value_anim(void *var, lv_anim_exec_xcb_t cb, int32_t from, int32_t to)
{
    lv_anim_delete(var, cb);
    if (from == to)
    {
        cb(var, to);
        return;
    }

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, var);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, 450);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

static void apply_wifi_header_visual(void)
{
    if (display_pet_fail_state() == APP_REFRESH_ERR_WIFI_FAIL)
        return;

    set_text_if_changed(s_city_wifi_label, "WUHAN  " LV_SYMBOL_WIFI);
    const uint32_t col = s_wifi_online ? COL_MINT : (s_wifi_failed ? COL_ERR_WIFI_SOFT : COL_MUTED);
    lv_obj_set_style_text_color(s_city_wifi_label, lv_color_hex(col), 0);
}

static void update_delta_label(void)
{
    if (s_has_indoor_val && s_has_outdoor_val)
    {
        char text[32];
        const int32_t diff_x10 = s_cur_in_temp_x10 - s_cur_out_temp * 10;
        const long mag = (diff_x10 < 0) ? -(long)diff_x10 : (long)diff_x10;
        snprintf(text, sizeof(text), "In %s%ld.%ld\xC2\xB0 vs out", diff_x10 >= 0 ? "+" : "-", mag / 10, mag % 10);
        set_text_if_changed(s_delta_label, text);
    }
    else if (s_has_indoor_val)
    {
        set_text_if_changed(s_delta_label, "Waiting weather...");
    }
    else if (s_has_outdoor_val)
    {
        set_text_if_changed(s_delta_label, "Waiting sensor...");
    }
    else
    {
        set_text_if_changed(s_delta_label, "Auto sync " LV_SYMBOL_BULLET " 60s");
    }
}

/* ==========================================================================
 * 底部刷新按钮与柔和确认提示
 * ========================================================================== */
static void trigger_btn_shake(void)
{
    lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
    lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
    lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_btn_refresh);
    lv_anim_set_exec_cb(&a, anim_btn_shake_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 520);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);
}

static void trigger_btn_nudge(void)
{
    lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
    lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
    lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_btn_refresh);
    lv_anim_set_exec_cb(&a, anim_obj_y_cb);
    lv_anim_set_values(&a, BTN_BASE_Y - 2, BTN_BASE_Y);
    lv_anim_set_duration(&a, 180);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_start(&a);
}

static void set_btn_visual(btn_mode_t mode)
{
    static const uint32_t k_sync_dot_colors[3] = {COL_YELLOW, COL_MINT, COL_SKY};

    if (mode == s_btn_mode && mode != BTN_MODE_SYNCED)
        return;

    const bool mode_changed = (mode != s_btn_mode);
    s_btn_mode = mode;

    if (mode_changed)
    {
        lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
        lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
        lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);
        lv_anim_delete(s_btn_label, anim_btn_recoil_cb);

        for (int i = 0; i < 3; i++)
        {
            lv_anim_delete(s_btn_dots[i], anim_obj_y_cb);
            lv_obj_set_y(s_btn_dots[i], DOT_BASE_Y);
            lv_obj_set_hidden(s_btn_dots[i], true);
        }
    }

    if (mode == BTN_MODE_SYNC)
    {
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_BTN_SYNC_BG), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_BTN_SYNC_BG), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_SKY), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_FULL, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(s_btn_refresh, 1, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_BTN_SYNC_TXT), 0);
        lv_label_set_text(s_btn_label, "Updating Wuhan...");
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 16, 0);

        for (int i = 0; i < 3; i++)
        {
            lv_obj_set_style_bg_color(s_btn_dots[i], lv_color_hex(k_sync_dot_colors[i]), 0);
            lv_obj_set_hidden(s_btn_dots[i], false);

            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_btn_dots[i]);
            lv_anim_set_exec_cb(&a, anim_obj_y_cb);
            lv_anim_set_values(&a, DOT_BASE_Y, DOT_BASE_Y - 6);
            lv_anim_set_duration(&a, 280);
            lv_anim_set_reverse_duration(&a, 280);
            lv_anim_set_delay(&a, (uint32_t)i * 110U);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
            lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&a);
        }
    }
    else if (mode == BTN_MODE_SYNCED)
    {
        if (mode_changed)
        {
            lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_BTN_SYNCED_BG), LV_STATE_DEFAULT);
            lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_BTN_SYNCED_PRESS), LV_STATE_PRESSED);
            lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_MINT), LV_STATE_DEFAULT);
            lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_DEFAULT);
            lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_PRESSED);
            lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_FULL, LV_STATE_DEFAULT);
            lv_obj_set_style_translate_y(s_btn_refresh, 1, LV_STATE_PRESSED);
            lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_MINT_SOFT), 0);
        }

        const char *label_text = (s_synced_btn_text != NULL) ? s_synced_btn_text : (LV_SYMBOL_OK "  Up to date");
        set_text_if_changed(s_btn_label, label_text);
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 0, 0);
    }
    else if (mode == BTN_MODE_ANGRY)
    {
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ANGRY_BG), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ANGRY_PRESS), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_ANGRY_MAIN), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_FULL, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(s_btn_refresh, 1, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_ANGRY_SOFT), 0);
        lv_label_set_text(s_btn_label, "Easy there!");
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 0, 0);

        trigger_btn_shake();
    }
    else if (mode == BTN_MODE_FAIL_WIFI)
    {
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ERR_WIFI_BG), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ERR_WIFI_BG), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_ERR_WIFI), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_FULL, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(s_btn_refresh, 1, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_ERR_WIFI_SOFT), 0);
        lv_label_set_text(s_btn_label, LV_SYMBOL_CLOSE "  Wi-Fi Failed");
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 0, 0);

        trigger_btn_shake();
    }
    else if (mode == BTN_MODE_FAIL_DATA)
    {
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ERR_DATA_BG), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_ERR_DATA_BG), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_ERR_DATA), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 2, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_FULL, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(s_btn_refresh, 1, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_ERR_DATA_SOFT), 0);
        lv_label_set_text(s_btn_label, LV_SYMBOL_WARNING "  Fetch Failed");
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 14, 0);

        for (int i = 0; i < 3; i++)
        {
            lv_obj_set_style_bg_color(s_btn_dots[i], lv_color_hex((i & 1) == 0 ? COL_ERR_DATA : COL_ERR_DATA_DIM), 0);
            lv_obj_set_hidden(s_btn_dots[i], false);
        }

        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_btn_label);
        lv_anim_set_exec_cb(&a, anim_btn_recoil_cb);
        lv_anim_set_values(&a, 0, 100);
        lv_anim_set_duration(&a, 460);
        lv_anim_set_path_cb(&a, lv_anim_path_linear);
        lv_anim_start(&a);
    }
    else
    {
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_YELLOW), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_YELLOW_PRESS), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(s_btn_refresh, lv_color_hex(COL_YELLOW_LIP), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 3, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_btn_refresh, 1, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(s_btn_refresh, LV_BORDER_SIDE_BOTTOM, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(s_btn_refresh, 2, LV_STATE_PRESSED);
        lv_obj_set_style_text_color(s_btn_label, lv_color_hex(COL_BG), 0);
        lv_label_set_text(s_btn_label, LV_SYMBOL_REFRESH "  Refresh Weather");
        lv_obj_align(s_btn_label, LV_ALIGN_CENTER, 0, -1);
    }
}

static void sync_btn_state(const app_refresh_status_t *status)
{
    const app_refresh_err_t fail_state = display_pet_fail_state();

    if (status->in_progress)
        set_btn_visual(BTN_MODE_SYNC);
    else if (fail_state == APP_REFRESH_ERR_WIFI_FAIL)
        set_btn_visual(BTN_MODE_FAIL_WIFI);
    else if (fail_state == APP_REFRESH_ERR_DATA_FAIL)
        set_btn_visual(BTN_MODE_FAIL_DATA);
    else if (display_pet_is_angry())
        set_btn_visual(BTN_MODE_ANGRY);
    else if (s_hint_btn_active)
        set_btn_visual(BTN_MODE_SYNCED);
    else
        set_btn_visual(BTN_MODE_IDLE);
}

static void hint_restore_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    s_hint_timer = NULL;
    s_hint_btn_active = false;

    app_refresh_status_t status;
    app_get_refresh_status(&status);
    sync_btn_state(&status);
    display_pet_clear_hint_bubble(true);
}

static void stop_fresh_hint(bool restore_normal)
{
    if (s_hint_timer != NULL)
    {
        lv_timer_delete(s_hint_timer);
        s_hint_timer = NULL;
    }

    const bool had_btn = s_hint_btn_active;
    s_hint_btn_active = false;
    display_pet_clear_hint_bubble(restore_normal);

    if (restore_normal && had_btn)
    {
        app_refresh_status_t status;
        app_get_refresh_status(&status);
        sync_btn_state(&status);
    }
}

static void start_fresh_hint(const char *btn_text, const char *bubble_text, uint32_t duration_ms)
{
    if (s_hint_timer != NULL)
    {
        lv_timer_delete(s_hint_timer);
        s_hint_timer = NULL;
    }

    s_synced_btn_text = btn_text;
    s_hint_btn_active = true;
    set_btn_visual(BTN_MODE_SYNCED);
    display_pet_set_hint_bubble(bubble_text);

    s_hint_timer = lv_timer_create(hint_restore_timer_cb, duration_ms, NULL);
    if (s_hint_timer != NULL)
        lv_timer_set_repeat_count(s_hint_timer, 1);
}

static void refresh_btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED)
        return;

    const app_refresh_req_result_t res = app_request_refresh();
    if (res == APP_REFRESH_REQ_STARTED)
    {
        s_fresh_tap_count = 0;
        display_pet_stop_fail(false);
        display_pet_stop_angry(false);
        stop_fresh_hint(false);
        set_btn_visual(BTN_MODE_SYNC);
        return;
    }

    if (res == APP_REFRESH_REQ_IN_PROGRESS)
    {
        display_pet_gentle_hop(true);
        return;
    }

    if (res == APP_REFRESH_REQ_FRESH)
    {
        const uint32_t now_ms = lv_tick_get();
        if (s_fresh_tap_count > 0 && lv_tick_elaps(s_last_fresh_tap_ms) > FRESH_SPAM_WINDOW_MS)
            s_fresh_tap_count = 0;

        s_last_fresh_tap_ms = now_ms;
        if (s_fresh_tap_count < 255U)
            ++s_fresh_tap_count;

        if (s_fresh_tap_count >= FRESH_SPAM_TRIGGER)
        {
            display_pet_start_angry();
        }
        else if (s_fresh_tap_count == 1U)
        {
            start_fresh_hint(LV_SYMBOL_OK "  Already Fresh", "Already fresh~", FRESH_HINT_MS);
            trigger_btn_nudge();
            display_pet_gentle_hop(false);
        }
        else
        {
            start_fresh_hint(LV_SYMBOL_OK "  Still Fresh~", "Still fresh!", FRESH_HINT_MS);
            trigger_btn_nudge();
            display_pet_gentle_hop(false);
        }
        return;
    }
}

/* ==========================================================================
 * 小宠联动回调（处理跨区域告警高亮与恢复）
 * ========================================================================== */
static void pet_hook_sync_btn(void)
{
    app_refresh_status_t status;
    app_get_refresh_status(&status);
    sync_btn_state(&status);
}

static void pet_hook_stop_hint(void) { stop_fresh_hint(false); }

static void pet_hook_fail_ui(app_refresh_err_t err, uint8_t tick)
{
    if (err == APP_REFRESH_ERR_NONE)
    {
        lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
        lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
        lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);
        lv_anim_delete(s_btn_label, anim_btn_recoil_cb);

        lv_obj_set_style_border_color(s_card_out, lv_color_hex(COL_SKY_BORDER), 0);
        lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(COL_SKY), 0);
        lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_MUTED), 0);

        apply_wifi_header_visual();
        update_delta_label();
        return;
    }

    const bool phase_alt = (tick & 1U) != 0U;

    if (err == APP_REFRESH_ERR_WIFI_FAIL)
    {
        if (tick == 0)
        {
            set_text_if_changed(s_city_wifi_label, "NO WIFI  " LV_SYMBOL_CLOSE);
            lv_obj_set_style_text_color(s_city_wifi_label, lv_color_hex(COL_ERR_WIFI), 0);
            lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ERR_WIFI_SOFT), 0);
            set_text_if_changed(s_delta_label, "Check Wi-Fi link");
        }
        else
        {
            set_text_if_changed(s_city_wifi_label, phase_alt ? ("WUHAN  " LV_SYMBOL_WIFI) : ("NO WIFI  " LV_SYMBOL_CLOSE));
            lv_obj_set_style_text_color(s_city_wifi_label, lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);
        }
    }
    else if (err == APP_REFRESH_ERR_DATA_FAIL)
    {
        if (tick == 0)
        {
            lv_obj_set_style_border_color(s_card_out, lv_color_hex(COL_ERR_DATA), 0);
            lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(COL_ERR_DATA), 0);
            lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ERR_DATA_SOFT), 0);
            set_text_if_changed(s_delta_label, "Server no reply");
        }
        else
        {
            const uint32_t accent = phase_alt ? COL_ERR_DATA_DIM : COL_ERR_DATA;
            lv_obj_set_style_border_color(s_card_out, lv_color_hex(accent), 0);
            lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(accent), 0);

            for (int i = 0; i < 3; i++)
            {
                const bool lit = (((uint32_t)i + tick) & 1U) == 0U;
                lv_obj_set_style_bg_color(s_btn_dots[i], lv_color_hex(lit ? COL_ERR_DATA : COL_ERR_DATA_DIM), 0);
            }
        }
    }
}

static void pet_hook_angry_ui(bool active)
{
    if (active)
    {
        lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ANGRY_SOFT), 0);
        set_text_if_changed(s_delta_label, "Weather is fresh!");

        if (s_btn_mode == BTN_MODE_ANGRY)
            trigger_btn_shake();
        else
            set_btn_visual(BTN_MODE_ANGRY);
    }
    else
    {
        lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
        lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
        lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);

        lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_MUTED), 0);
        update_delta_label();
    }
}

/* ==========================================================================
 * 对外显示接口
 * ========================================================================== */
void app_display_init(void)
{
    if (s_hour_label != NULL)
        return;

    lvgl_display_init();
    ui_init();

    lv_refr_now(NULL);
    lcd_bl_on();
}

void app_display_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, const struct tm *clock)
{
    static const char *const k_months[] = {
        "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
    };
    static const char *const k_days[] = {
        "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT",
    };

    if (s_hour_label == NULL)
        return;

    char text[48];
    app_refresh_status_t refresh_status;
    app_get_refresh_status(&refresh_status);

    /* 1. 顶部 Wi-Fi 状态 */
    if (refresh_status.wifi_connected != s_wifi_online || refresh_status.wifi_failed != s_wifi_failed)
    {
        s_wifi_online = refresh_status.wifi_connected;
        s_wifi_failed = refresh_status.wifi_failed;
        apply_wifi_header_visual();
    }

    /* 2. 时钟、秒数、冒号呼吸与日期 */
    if (clock != NULL)
    {
        const int mon = (clock->tm_mon >= 0 && clock->tm_mon < 12) ? clock->tm_mon : 0;
        const int wday = (clock->tm_wday >= 0 && clock->tm_wday < 7) ? clock->tm_wday : 0;
        snprintf(text, sizeof(text), "%s %02d " LV_SYMBOL_BULLET " %s", k_months[mon], clock->tm_mday, k_days[wday]);
        set_text_if_changed(s_date_label, text);

        snprintf(text, sizeof(text), "%02d", clock->tm_hour);
        set_text_if_changed(s_hour_label, text);

        snprintf(text, sizeof(text), "%02d", clock->tm_min);
        set_text_if_changed(s_min_label, text);

        if (clock->tm_sec != s_last_sec)
        {
            s_last_sec = clock->tm_sec;
            snprintf(text, sizeof(text), ":%02d", clock->tm_sec);
            set_text_if_changed(s_sec_label, text);
            lv_obj_set_style_text_color(s_colon_label, lv_color_hex((clock->tm_sec & 1) ? COL_MUTED : COL_YELLOW), 0);
        }
    }

    /* 3. 室内 DHT20 读数 */
    if (sensor_sample_valid(indoor))
    {
        const int32_t new_t = indoor->temp_c_x10;
        const int32_t new_h = (int32_t)indoor->humi_rh_x10;

        if (!s_has_indoor_val)
        {
            s_has_indoor_val = true;
            s_cur_in_temp_x10 = new_t;
            s_cur_in_humi_x10 = new_h;
            anim_in_temp_cb(s_indoor_temp_label, new_t);
            anim_in_humi_cb(s_indoor_humi_label, new_h);
            lv_bar_set_value(s_indoor_bar, clamp_i32(new_h, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_ON);
        }
        else if (new_t != s_cur_in_temp_x10 || new_h != s_cur_in_humi_x10)
        {
            s_cur_in_temp_x10 = new_t;
            s_cur_in_humi_x10 = new_h;
            start_value_anim(s_indoor_temp_label, anim_in_temp_cb, s_disp_in_temp_x10, new_t);
            start_value_anim(s_indoor_humi_label, anim_in_humi_cb, s_disp_in_humi_x10, new_h);
            lv_bar_set_value(s_indoor_bar, clamp_i32(new_h, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_ON);
        }
    }

    /* 4. 室外网络天气读数 */
    if (outdoor != NULL)
    {
        const int32_t new_t = (int32_t)outdoor->temp_c;
        const int32_t new_h = (int32_t)outdoor->humi_rh;

        if (!s_has_outdoor_val)
        {
            s_has_outdoor_val = true;
            s_cur_out_temp = new_t;
            s_cur_out_humi = new_h;
            anim_out_temp_cb(s_outdoor_temp_label, new_t);
            anim_out_humi_cb(s_outdoor_humi_label, new_h);
            lv_bar_set_value(s_outdoor_bar, clamp_i32(new_h * 10, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_ON);
        }
        else if (new_t != s_cur_out_temp || new_h != s_cur_out_humi)
        {
            s_cur_out_temp = new_t;
            s_cur_out_humi = new_h;
            start_value_anim(s_outdoor_temp_label, anim_out_temp_cb, s_disp_out_temp, new_t);
            start_value_anim(s_outdoor_humi_label, anim_out_humi_cb, s_disp_out_humi, new_h);
            lv_bar_set_value(s_outdoor_bar, clamp_i32(new_h * 10, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_ON);
        }
    }

    /* 5. 刷新事件消费与小宠情绪联动 */
    const bool refreshing = refresh_status.in_progress;
    if (refreshing && !s_was_refreshing)
        s_fresh_tap_count = 0;
    s_was_refreshing = refreshing;

    bool fail_just_started = false;
    if (!refreshing && refresh_status.event_seq != s_seen_refresh_seq)
    {
        s_seen_refresh_seq = refresh_status.event_seq;
        s_fresh_tap_count = 0;

        if (refresh_status.last_err == APP_REFRESH_ERR_WIFI_FAIL || refresh_status.last_err == APP_REFRESH_ERR_DATA_FAIL)
        {
            display_pet_start_fail(refresh_status.last_err);
            fail_just_started = true;
        }
        else
        {
            display_pet_stop_fail(false);
            display_pet_stop_angry(false);
            start_fresh_hint(LV_SYMBOL_OK "  Up to date", refresh_status.last_manual ? "All updated!" : NULL, SYNCED_HINT_MS);
        }
    }

    display_pet_poll(indoor, outdoor, refreshing, fail_just_started);

    /* 6. 室内外温差摘要与底部按钮多态联动 */
    if (display_pet_fail_state() == APP_REFRESH_ERR_NONE && !display_pet_is_angry())
        update_delta_label();

    sync_btn_state(&refresh_status);

    lv_timer_handler();
}

void ui_init(void)
{
    if (s_hint_timer != NULL)
    {
        lv_timer_delete(s_hint_timer);
        s_hint_timer = NULL;
    }
    lv_anim_delete_all();

    s_has_indoor_val = false;
    s_has_outdoor_val = false;
    s_wifi_online = false;
    s_wifi_failed = false;
    s_was_refreshing = false;
    s_seen_refresh_seq = 0;
    s_btn_mode = BTN_MODE_UNINIT;
    s_hint_btn_active = false;
    s_synced_btn_text = NULL;
    s_fresh_tap_count = 0;
    s_last_fresh_tap_ms = 0;
    s_last_sec = -1;

    const lv_font_t *f12 = &lv_font_montserrat_12;
    const lv_font_t *f14 = &lv_font_montserrat_14;
    const lv_font_t *f24 = &lv_font_montserrat_24;
    const lv_font_t *f26 = &lv_font_montserrat_26;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_remove_style_all(screen);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);

    lv_obj_t *root = make_clean_obj(screen, 0, 0, 240, 320);
    lv_obj_center(root);
    lv_obj_set_style_bg_color(root, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    /* 1. 顶部状态栏 */
    s_date_label = make_label(root, "-- -- " LV_SYMBOL_BULLET " ---", 12, 7, 114, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    s_city_wifi_label = make_label(root, "WUHAN  " LV_SYMBOL_WIFI, 126, 7, 102, f12, COL_MUTED, LV_TEXT_ALIGN_RIGHT);

    /* 2. 主舞台卡片：左侧灵宠与情绪气泡（display_pet） + 右侧大时钟 */
    lv_obj_t *stage = make_clean_obj(root, 10, 28, 220, 120);
    lv_obj_set_style_bg_color(stage, lv_color_hex(COL_STAGE), 0);
    lv_obj_set_style_bg_opa(stage, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(stage, 14, 0);
    lv_obj_set_style_border_color(stage, lv_color_hex(COL_STAGE_BORDER), 0);
    lv_obj_set_style_border_width(stage, 2, 0);

    const display_pet_hooks_t pet_hooks = {
        .on_sync_btn = pet_hook_sync_btn,
        .on_stop_hint = pet_hook_stop_hint,
        .on_fail_ui = pet_hook_fail_ui,
        .on_angry_ui = pet_hook_angry_ui,
    };
    display_pet_init(stage, &pet_hooks);

    s_hour_label = make_label(stage, "--", 92, 43, 38, f26, COL_TEXT, LV_TEXT_ALIGN_RIGHT);
    s_colon_label = make_label(stage, ":", 130, 41, 8, f26, COL_YELLOW, LV_TEXT_ALIGN_CENTER);
    s_min_label = make_label(stage, "--", 138, 43, 38, f26, COL_TEXT, LV_TEXT_ALIGN_LEFT);
    s_sec_label = make_label(stage, ":--", 177, 55, 32, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    s_delta_label = make_label(stage, "Auto sync " LV_SYMBOL_BULLET " 60s", 94, 83, 116, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);

    /* 3. 双悬浮栖息温湿度卡片 */
    lv_obj_t *card_in = make_clean_obj(root, 10, 156, 106, 100);
    lv_obj_set_style_bg_color(card_in, lv_color_hex(COL_STAGE), 0);
    lv_obj_set_style_bg_opa(card_in, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card_in, 12, 0);
    lv_obj_set_style_border_color(card_in, lv_color_hex(COL_MINT_BORDER), 0);
    lv_obj_set_style_border_width(card_in, 2, 0);

    lv_obj_t *dot_in = make_clean_obj(card_in, 9, 11, 6, 6);
    lv_obj_set_style_bg_color(dot_in, lv_color_hex(COL_MINT), 0);
    lv_obj_set_style_bg_opa(dot_in, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot_in, LV_RADIUS_CIRCLE, 0);
    make_label(card_in, "INDOOR", 19, 7, 76, f12, COL_MINT, LV_TEXT_ALIGN_LEFT);

    s_indoor_temp_label = make_label(card_in, "--.-", 9, 27, 0, f24, COL_TEXT, LV_TEXT_ALIGN_LEFT);
    s_indoor_unit_label = make_label(card_in,
                                     "\xC2\xB0"
                                     "C",
                                     0, 0, 0, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    lv_obj_update_layout(s_indoor_temp_label);
    lv_obj_align_to(s_indoor_unit_label, s_indoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);

    s_indoor_humi_label = make_label(card_in, LV_SYMBOL_TINT " --.-%", 9, 59, 88, f14, COL_MINT_SOFT, LV_TEXT_ALIGN_LEFT);

    s_indoor_bar = lv_bar_create(card_in);
    lv_obj_remove_style_all(s_indoor_bar);
    lv_obj_set_pos(s_indoor_bar, 9, 82);
    lv_obj_set_size(s_indoor_bar, 84, 6);
    lv_bar_set_range(s_indoor_bar, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10);
    lv_bar_set_value(s_indoor_bar, BAR_HUMI_MIN_X10, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_indoor_bar, lv_color_hex(COL_BAR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_indoor_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_indoor_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_indoor_bar, lv_color_hex(COL_MINT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_indoor_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_indoor_bar, 3, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(s_indoor_bar, 550, LV_PART_MAIN);

    s_card_out = make_clean_obj(root, 124, 156, 106, 100);
    lv_obj_set_style_bg_color(s_card_out, lv_color_hex(COL_STAGE), 0);
    lv_obj_set_style_bg_opa(s_card_out, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_card_out, 12, 0);
    lv_obj_set_style_border_color(s_card_out, lv_color_hex(COL_SKY_BORDER), 0);
    lv_obj_set_style_border_width(s_card_out, 2, 0);

    s_dot_out = make_clean_obj(s_card_out, 9, 11, 6, 6);
    lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(COL_SKY), 0);
    lv_obj_set_style_bg_opa(s_dot_out, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_dot_out, LV_RADIUS_CIRCLE, 0);
    make_label(s_card_out, "OUTDOOR", 19, 7, 76, f12, COL_SKY, LV_TEXT_ALIGN_LEFT);

    s_outdoor_temp_label = make_label(s_card_out, "--", 9, 27, 0, f24, COL_TEXT, LV_TEXT_ALIGN_LEFT);
    s_outdoor_unit_label = make_label(s_card_out,
                                      "\xC2\xB0"
                                      "C",
                                      0, 0, 0, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    lv_obj_update_layout(s_outdoor_temp_label);
    lv_obj_align_to(s_outdoor_unit_label, s_outdoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);

    s_outdoor_humi_label = make_label(s_card_out, LV_SYMBOL_TINT " --%", 9, 59, 88, f14, COL_SKY_SOFT, LV_TEXT_ALIGN_LEFT);

    s_outdoor_bar = lv_bar_create(s_card_out);
    lv_obj_remove_style_all(s_outdoor_bar);
    lv_obj_set_pos(s_outdoor_bar, 9, 82);
    lv_obj_set_size(s_outdoor_bar, 84, 6);
    lv_bar_set_range(s_outdoor_bar, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10);
    lv_bar_set_value(s_outdoor_bar, BAR_HUMI_MIN_X10, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_outdoor_bar, lv_color_hex(COL_BAR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_outdoor_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_outdoor_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_outdoor_bar, lv_color_hex(COL_SKY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_outdoor_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_outdoor_bar, 3, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(s_outdoor_bar, 550, LV_PART_MAIN);

    /* 4. 底部奶油黄胶囊刷新按钮 */
    s_btn_refresh = lv_button_create(root);
    lv_obj_remove_style_all(s_btn_refresh);
    lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);
    lv_obj_set_size(s_btn_refresh, 220, 46);
    lv_obj_set_style_radius(s_btn_refresh, 23, 0);
    lv_obj_set_style_bg_opa(s_btn_refresh, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_btn_refresh, lv_color_hex(COL_YELLOW_PRESS), LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(s_btn_refresh, 2, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(s_btn_refresh, 1, LV_STATE_PRESSED);
    lv_obj_set_scrollable(s_btn_refresh, false);
    lv_obj_add_event_cb(s_btn_refresh, refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    static const uint32_t k_dot_colors[3] = {COL_YELLOW, COL_MINT, COL_SKY};
    for (int i = 0; i < 3; i++)
    {
        s_btn_dots[i] = make_clean_obj(s_btn_refresh, 26 + i * 10, DOT_BASE_Y, 6, 6);
        lv_obj_set_style_bg_color(s_btn_dots[i], lv_color_hex(k_dot_colors[i]), 0);
        lv_obj_set_style_bg_opa(s_btn_dots[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(s_btn_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_hidden(s_btn_dots[i], true);
    }

    s_btn_label = lv_label_create(s_btn_refresh);
    lv_obj_set_clickable(s_btn_label, false);
    lv_obj_set_style_text_font(s_btn_label, f14, 0);

    set_btn_visual(BTN_MODE_IDLE);
}
