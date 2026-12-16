#include "display/app_display.h"
#include "app_main.h"
#include "display/app_display_pet.h"
#include "display/app_display_theme.h"
#include "display/clock_fonts.h"
#include "display/clock_icons.h"
#include "display/lcd_dev.h"
#include "display/lvgl_display.h"
#include "display/sky_art.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FACE_W                  240
#define FACE_H                  320

#define BAR_HUMI_MIN_X10        0
#define BAR_HUMI_MAX_X10        1000

#define FRESH_SPAM_TRIGGER      3U
#define FRESH_SPAM_WINDOW_MS    15000U
#define NOTICE_SYNCED_MS        1800U
#define NOTICE_FRESH_MS         1800U
#define NOTICE_CALM_MS          1000U
#define NOTICE_WIFI_FAIL_MS     2400U
#define FAIL_DATA_WINDOW_MS     3200U
#define REFRESH_SPIN_PERIOD_MS  800U

typedef enum
{
    REFRESH_ICON_RELOAD = 0,
    REFRESH_ICON_CHECK,
} refresh_icon_t;

/* ==========================================================================
 * 控件句柄与运行态（全部位于 UI 任务单线程访问）
 * ========================================================================== */
static lv_obj_t *s_face;
static lv_obj_t *s_date_label;
static lv_obj_t *s_wifi_icon;

static lv_obj_t *s_hour_label;
static lv_obj_t *s_min_label;
static lv_obj_t *s_sec_arc;
static lv_obj_t *s_sec_label;

static lv_obj_t *s_indoor_temp_label;
static lv_obj_t *s_indoor_humi_label;
static lv_obj_t *s_indoor_bar;

static lv_obj_t *s_outdoor_temp_label;
static lv_obj_t *s_outdoor_humi_label;
static lv_obj_t *s_outdoor_bar;

static lv_obj_t *s_delta_label;
static lv_obj_t *s_status_label;
static lv_obj_t *s_refresh_btn;
static lv_obj_t *s_refresh_icon;

static clock_theme_t s_theme;
static bool s_night;

static bool s_has_clock;
static int s_last_hour = -1;
static int s_last_min = -1;
static int s_last_sec = -1;
static int s_last_mon = -1;
static int s_last_mday = -1;
static int s_last_wday = -1;
static int s_clock_hour;
static int s_clock_min;

static bool s_has_indoor;
static int32_t s_cur_in_temp_x10;
static int32_t s_cur_in_humi_x10;
static int32_t s_disp_in_temp_x10;
static int32_t s_disp_in_humi_x10;

static bool s_has_outdoor;
static int32_t s_cur_out_temp;
static int32_t s_cur_out_humi;
static int32_t s_disp_out_temp;
static int32_t s_disp_out_humi;

static bool s_has_sync_time;
static time_t s_last_sync_utc;
static int s_sync_hour;
static int s_sync_min;

static bool s_wifi_connected;
static bool s_wifi_failed;
static bool s_wifi_icon_offline;
static bool s_refreshing;
static bool s_spinning;
static refresh_icon_t s_refresh_icon_kind;
static uint32_t s_seen_refresh_seq;

static const char *s_notice_text;
static bool s_notice_check;
static uint32_t s_notice_start_ms;
static uint32_t s_notice_dur_ms;

static bool s_angry_active;
static uint32_t s_angry_start_ms;
static uint8_t s_fresh_tap_count;
static uint32_t s_last_fresh_tap_ms;

static bool s_data_fail_active;
static uint32_t s_data_fail_start_ms;

/* ==========================================================================
 * 基础绘制与控件工具
 * ========================================================================== */
static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

static clock_theme_t sky_palette_for(clock_theme_t theme)
{
    if (theme == CLOCK_FAILED)
        return CLOCK_OFFLINE;
    if ((unsigned)theme > CLOCK_OFFLINE)
        return CLOCK_MILD;
    return theme;
}

static lv_obj_t *make_clean_obj(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    return obj;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int32_t x, int32_t y, int32_t w,
                            const lv_font_t *font, uint32_t color, lv_text_align_t align)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_remove_style_all(label);
    lv_obj_set_clickable(label, false);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(label, x, y);
    if (w > 0)
        lv_obj_set_width(label, w);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

static lv_obj_t *make_icon(lv_obj_t *parent, const lv_image_dsc_t *src, uint32_t color)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_obj_remove_style_all(img);
    lv_obj_set_clickable(img, false);
    lv_image_set_src(img, src);
    lv_obj_set_style_image_recolor(img, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    return img;
}

static lv_obj_t *make_centered_row(lv_obj_t *parent, int32_t col_x, int32_t col_w, int32_t y,
                                   int32_t h, int32_t gap)
{
    lv_obj_t *row = make_clean_obj(parent, col_x, y, col_w, h);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, gap, 0);
    return row;
}

static void format_tenths(char *buf, size_t cap, int32_t val_x10)
{
    const long mag = (val_x10 < 0) ? -(long)val_x10 : (long)val_x10;
    snprintf(buf, cap, "%s%ld.%ld", val_x10 < 0 ? "-" : "", mag / 10, mag % 10);
}

/* ==========================================================================
 * 背景、数值滚动与按钮旋转动画
 * ========================================================================== */
static void face_draw_cb(lv_event_t *e)
{
    lv_area_t bounds;
    lv_obj_get_coords(s_face, &bounds);
    sky_art_draw(lv_event_get_layer(e), &bounds, s_theme, s_night);
}

static void anim_in_temp_cb(void *var, int32_t v)
{
    (void)var;
    char num[16];
    char text[20];
    s_disp_in_temp_x10 = v;
    format_tenths(num, sizeof(num), v);
    snprintf(text, sizeof(text), "%s\xC2\xB0", num);
    set_text_if_changed(s_indoor_temp_label, text);
}

static void anim_in_humi_cb(void *var, int32_t v)
{
    (void)var;
    char num[16];
    char text[20];
    s_disp_in_humi_x10 = v;
    format_tenths(num, sizeof(num), v);
    snprintf(text, sizeof(text), "%s%%", num);
    set_text_if_changed(s_indoor_humi_label, text);
}

static void anim_out_temp_cb(void *var, int32_t v)
{
    (void)var;
    char text[16];
    s_disp_out_temp = v;
    snprintf(text, sizeof(text), "%ld\xC2\xB0", (long)v);
    set_text_if_changed(s_outdoor_temp_label, text);
}

static void anim_out_humi_cb(void *var, int32_t v)
{
    (void)var;
    char text[16];
    s_disp_out_humi = v;
    snprintf(text, sizeof(text), "%ld%%", (long)v);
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

static void anim_refresh_spin_cb(void *var, int32_t angle)
{
    lv_image_set_rotation((lv_obj_t *)var, angle);
}

static void set_refresh_spin(bool spinning)
{
    if (s_refresh_icon == NULL || s_spinning == spinning)
        return;

    s_spinning = spinning;
    lv_anim_delete(s_refresh_icon, anim_refresh_spin_cb);

    if (spinning)
    {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_refresh_icon);
        lv_anim_set_exec_cb(&a, anim_refresh_spin_cb);
        lv_anim_set_values(&a, 0, 3600);
        lv_anim_set_duration(&a, REFRESH_SPIN_PERIOD_MS);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&a, lv_anim_path_linear);
        lv_anim_start(&a);
    }
    else
    {
        lv_image_set_rotation(s_refresh_icon, 0);
    }
}

/* ==========================================================================
 * 场景判断、状态提示与交互响应
 * ========================================================================== */
static void show_notice(const char *text, uint32_t duration_ms, bool show_check)
{
    s_notice_text = text;
    s_notice_check = show_check;
    s_notice_start_ms = lv_tick_get();
    s_notice_dur_ms = duration_ms;
}

static void clear_notice(void)
{
    s_notice_text = NULL;
    s_notice_check = false;
    s_notice_dur_ms = 0;
}

static clock_theme_t evaluate_theme(void)
{
    if (s_wifi_failed)
        return CLOCK_OFFLINE;

    if (s_data_fail_active)
        return CLOCK_FAILED;

    if (!s_has_indoor && !s_has_outdoor)
        return CLOCK_WAIT;

    if (s_has_indoor)
    {
        if (s_cur_in_temp_x10 >= 280 || (s_has_outdoor && s_cur_out_temp >= 32))
            return CLOCK_HOT;
        if (s_cur_in_temp_x10 <= 180 || (s_has_outdoor && s_cur_out_temp <= 5))
            return CLOCK_COLD;
        if (s_cur_in_humi_x10 >= 700 || (s_has_outdoor && s_cur_out_humi >= 85))
            return CLOCK_HUMID;
        return CLOCK_MILD;
    }

    if (s_cur_out_temp >= 32)
        return CLOCK_HOT;
    if (s_cur_out_temp <= 8)
        return CLOCK_COLD;
    if (s_cur_out_humi >= 78)
        return CLOCK_HUMID;
    return CLOCK_MILD;
}

static void update_delta_label(void)
{
    if (s_has_indoor && s_has_outdoor)
    {
        const int32_t diff_x10 = s_cur_in_temp_x10 - s_cur_out_temp * 10;
        if (diff_x10 == 0)
        {
            set_text_if_changed(s_delta_label, "室内外温度相同");
        }
        else
        {
            char text[48];
            const long mag = (diff_x10 < 0) ? -(long)diff_x10 : (long)diff_x10;
            snprintf(text, sizeof(text), "室内比室外%s %ld.%ld\xC2\xB0" "C",
                     diff_x10 > 0 ? "高" : "低", mag / 10, mag % 10);
            set_text_if_changed(s_delta_label, text);
        }
    }
    else if (s_has_indoor)
    {
        set_text_if_changed(s_delta_label, "等待室外天气\xE2\x80\xA6");
    }
    else if (s_has_outdoor)
    {
        set_text_if_changed(s_delta_label, "等待传感器\xE2\x80\xA6");
    }
    else
    {
        set_text_if_changed(s_delta_label, "正在测量\xE2\x80\xA6");
    }
}

static void render_status_and_controls(void)
{
    /* 1. 顶部 Wi-Fi 图标 */
    const bool show_offline_icon = s_wifi_failed;
    if (show_offline_icon != s_wifi_icon_offline)
    {
        s_wifi_icon_offline = show_offline_icon;
        lv_image_set_src(s_wifi_icon, show_offline_icon ? &clock_icon_wifi_off : &clock_icon_wifi);
    }

    /* 2. 刷新按钮图标与旋转 */
    const refresh_icon_t next_icon = (!s_refreshing && s_notice_text != NULL && s_notice_check)
                                         ? REFRESH_ICON_CHECK
                                         : REFRESH_ICON_RELOAD;
    if (next_icon != s_refresh_icon_kind)
    {
        s_refresh_icon_kind = next_icon;
        if (next_icon == REFRESH_ICON_CHECK)
            set_refresh_spin(false);
        lv_image_set_src(s_refresh_icon, next_icon == REFRESH_ICON_CHECK ? &clock_icon_check : &clock_icon_refresh);
    }
    set_refresh_spin(s_refreshing && next_icon == REFRESH_ICON_RELOAD);

    /* 3. 底部状态文案 */
    char text[48];
    if (s_refreshing)
    {
        set_text_if_changed(s_status_label,
                            s_wifi_failed ? "正在重新连接\xE2\x80\xA6" : "正在更新\xE2\x80\xA6");
    }
    else if (s_notice_text != NULL)
    {
        set_text_if_changed(s_status_label, s_notice_text);
    }
    else if (s_wifi_failed)
    {
        if (s_has_sync_time)
        {
            snprintf(text, sizeof(text), "离线 \xC2\xB7 %02d:%02d 更新", s_sync_hour, s_sync_min);
            set_text_if_changed(s_status_label, text);
        }
        else
        {
            set_text_if_changed(s_status_label, "离线 \xC2\xB7 未同步");
        }
    }
    else if (s_has_sync_time)
    {
        snprintf(text, sizeof(text), "%02d:%02d 更新", s_sync_hour, s_sync_min);
        set_text_if_changed(s_status_label, text);
    }
    else
    {
        set_text_if_changed(s_status_label,
                            s_wifi_connected ? "等待同步\xE2\x80\xA6" : "正在连接网络\xE2\x80\xA6");
    }
}

static void apply_theme(clock_theme_t next_theme, bool next_night)
{
    const bool sky_changed = (sky_palette_for(next_theme) != sky_palette_for(s_theme)) ||
                             (next_night != s_night);
    s_theme = next_theme;
    s_night = next_night;

    display_pet_set(s_theme, s_night);
    if (sky_changed && s_face != NULL)
        lv_obj_invalidate(s_face);
}

static void on_pet_tap(void)
{
    if (s_angry_active)
    {
        s_angry_active = false;
        s_fresh_tap_count = 0;
        show_notice("云朵开心了", NOTICE_CALM_MS, true);
        render_status_and_controls();
    }
    display_pet_react(false);
}

static void refresh_btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED)
        return;

    const app_refresh_req_result_t res = app_request_refresh();
    if (res == APP_REFRESH_REQ_STARTED)
    {
        s_fresh_tap_count = 0;
        s_angry_active = false;
        s_data_fail_active = false;
        clear_notice();
        s_refreshing = true;
        apply_theme(evaluate_theme(), s_night);
        render_status_and_controls();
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
            s_angry_active = true;
            s_angry_start_ms = now_ms;
            display_pet_react(true);
            show_notice("轻点云朵哄哄它", CLOCK_ANGRY_MS, false);
        }
        else
        {
            show_notice("已是最新天气", NOTICE_FRESH_MS, true);
        }
        render_status_and_controls();
    }
}

/* ==========================================================================
 * 对外显示接口
 * ========================================================================== */
void app_display_init(void)
{
    if (s_face != NULL)
        return;

    lvgl_display_init();
    ui_init();

    lv_refr_now(NULL);
    lcd_bl_on();
}

void app_display_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, const struct tm *clock)
{
    static const char *const k_weekdays[] = {"日", "一", "二", "三", "四", "五", "六"};

    if (s_face == NULL)
        return;

    /* 0. 临时提示、生气与失败状态到期清理 */
    if (s_notice_text != NULL && lv_tick_elaps(s_notice_start_ms) >= s_notice_dur_ms)
        clear_notice();
    if (s_angry_active && lv_tick_elaps(s_angry_start_ms) >= CLOCK_ANGRY_MS)
        s_angry_active = false;
    if (s_data_fail_active && lv_tick_elaps(s_data_fail_start_ms) >= FAIL_DATA_WINDOW_MS)
        s_data_fail_active = false;

    app_refresh_status_t refresh_status;
    app_get_refresh_status(&refresh_status);

    s_wifi_connected = refresh_status.wifi_connected;
    s_wifi_failed = refresh_status.wifi_failed;

    /* 1. 北京时间、日期、秒环与昼夜判断 */
    bool next_night = s_night;
    if (clock != NULL)
    {
        char text[32];
        s_has_clock = true;
        s_clock_hour = clock->tm_hour;
        s_clock_min = clock->tm_min;
        next_night = (clock->tm_hour < CLOCK_DAY_START || clock->tm_hour >= CLOCK_NIGHT_START);

        if (clock->tm_mon != s_last_mon || clock->tm_mday != s_last_mday || clock->tm_wday != s_last_wday)
        {
            s_last_mon = clock->tm_mon;
            s_last_mday = clock->tm_mday;
            s_last_wday = clock->tm_wday;
            const int mon = clamp_i32(clock->tm_mon, 0, 11) + 1;
            const int wday = clamp_i32(clock->tm_wday, 0, 6);
            snprintf(text, sizeof(text), "%d月%d日  周%s", mon, clock->tm_mday, k_weekdays[wday]);
            set_text_if_changed(s_date_label, text);
        }

        if (clock->tm_hour != s_last_hour)
        {
            s_last_hour = clock->tm_hour;
            snprintf(text, sizeof(text), "%02d", clock->tm_hour);
            set_text_if_changed(s_hour_label, text);
        }

        if (clock->tm_min != s_last_min)
        {
            s_last_min = clock->tm_min;
            snprintf(text, sizeof(text), "%02d", clock->tm_min);
            set_text_if_changed(s_min_label, text);
        }

        if (clock->tm_sec != s_last_sec)
        {
            s_last_sec = clock->tm_sec;
            snprintf(text, sizeof(text), "%02d", clock->tm_sec);
            set_text_if_changed(s_sec_label, text);
            lv_arc_set_value(s_sec_arc, clamp_i32(clock->tm_sec, 0, 60));
        }
    }

    /* 2. 室内 DHT20 读数 */
    if (sensor_sample_valid(indoor))
    {
        const int32_t new_t = indoor->temp_c_x10;
        const int32_t new_h = (int32_t)indoor->humi_rh_x10;

        if (!s_has_indoor)
        {
            s_has_indoor = true;
            s_cur_in_temp_x10 = new_t;
            s_cur_in_humi_x10 = new_h;
            anim_in_temp_cb(s_indoor_temp_label, new_t);
            anim_in_humi_cb(s_indoor_humi_label, new_h);
            lv_bar_set_value(s_indoor_bar, clamp_i32(new_h, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_OFF);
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

    /* 3. 室外网络天气读数与最近同步时间 */
    if (outdoor != NULL)
    {
        const int32_t new_t = (int32_t)outdoor->temp_c;
        const int32_t new_h = (int32_t)outdoor->humi_rh;

        if (outdoor->utc > 0 && outdoor->utc != s_last_sync_utc)
        {
            s_last_sync_utc = outdoor->utc;
            time_t bj = outdoor->utc + 8 * 3600;
            struct tm sync_tm;
            if (gmtime_r(&bj, &sync_tm) != NULL)
            {
                s_sync_hour = sync_tm.tm_hour;
                s_sync_min = sync_tm.tm_min;
                s_has_sync_time = true;
            }
        }
        else if (!s_has_sync_time && s_has_clock)
        {
            s_sync_hour = s_clock_hour;
            s_sync_min = s_clock_min;
            s_has_sync_time = true;
        }

        if (!s_has_outdoor)
        {
            s_has_outdoor = true;
            s_cur_out_temp = new_t;
            s_cur_out_humi = new_h;
            anim_out_temp_cb(s_outdoor_temp_label, new_t);
            anim_out_humi_cb(s_outdoor_humi_label, new_h);
            lv_bar_set_value(s_outdoor_bar, clamp_i32(new_h * 10, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10), LV_ANIM_OFF);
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

    /* 4. 刷新状态与结果消费 */
    const bool refreshing = refresh_status.in_progress;
    if (refreshing && !s_refreshing)
    {
        s_fresh_tap_count = 0;
        s_angry_active = false;
        s_data_fail_active = false;
        clear_notice();
    }
    s_refreshing = refreshing;

    if (!refreshing && refresh_status.event_seq != s_seen_refresh_seq)
    {
        s_seen_refresh_seq = refresh_status.event_seq;
        s_fresh_tap_count = 0;
        s_angry_active = false;

        if (refresh_status.last_err == APP_REFRESH_ERR_NONE)
        {
            s_data_fail_active = false;
            if (outdoor != NULL && outdoor->utc > 0)
            {
                s_last_sync_utc = outdoor->utc;
                time_t bj = outdoor->utc + 8 * 3600;
                struct tm sync_tm;
                if (gmtime_r(&bj, &sync_tm) != NULL)
                {
                    s_sync_hour = sync_tm.tm_hour;
                    s_sync_min = sync_tm.tm_min;
                    s_has_sync_time = true;
                }
            }
            else if (s_has_clock)
            {
                s_sync_hour = s_clock_hour;
                s_sync_min = s_clock_min;
                s_has_sync_time = true;
            }
            show_notice("天气已更新", NOTICE_SYNCED_MS, true);
        }
        else if (refresh_status.last_err == APP_REFRESH_ERR_WIFI_FAIL)
        {
            s_data_fail_active = false;
            show_notice("网络连接失败", NOTICE_WIFI_FAIL_MS, false);
        }
        else if (refresh_status.last_err == APP_REFRESH_ERR_DATA_FAIL)
        {
            s_data_fail_active = true;
            s_data_fail_start_ms = lv_tick_get();
            show_notice("天气获取失败", FAIL_DATA_WINDOW_MS, false);
        }
    }

    /* 5. 天空主题、云朵表情、温差与底栏状态同步 */
    apply_theme(evaluate_theme(), next_night);
    update_delta_label();
    render_status_and_controls();

    lv_timer_handler();
}

static lv_obj_t *make_humidity_bar(lv_obj_t *parent, int32_t x, int32_t y)
{
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_set_clickable(bar, false);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, 74, 4);
    lv_bar_set_range(bar, BAR_HUMI_MIN_X10, BAR_HUMI_MAX_X10);
    lv_bar_set_value(bar, BAR_HUMI_MIN_X10, LV_ANIM_OFF);

    lv_obj_set_style_bg_color(bar, lv_color_hex(CLOCK_TEXT), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, 56, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);

    lv_obj_set_style_bg_color(bar, lv_color_hex(CLOCK_TRACK_START), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(bar, lv_color_hex(CLOCK_TRACK_END), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(bar, 550, LV_PART_MAIN);
    return bar;
}

void ui_init(void)
{
    lv_anim_delete_all();

    s_face = NULL;
    s_theme = CLOCK_WAIT;
    s_night = false;

    s_has_clock = false;
    s_last_hour = -1;
    s_last_min = -1;
    s_last_sec = -1;
    s_last_mon = -1;
    s_last_mday = -1;
    s_last_wday = -1;
    s_clock_hour = 0;
    s_clock_min = 0;

    s_has_indoor = false;
    s_cur_in_temp_x10 = 0;
    s_cur_in_humi_x10 = 0;
    s_disp_in_temp_x10 = 0;
    s_disp_in_humi_x10 = 0;

    s_has_outdoor = false;
    s_cur_out_temp = 0;
    s_cur_out_humi = 0;
    s_disp_out_temp = 0;
    s_disp_out_humi = 0;

    s_has_sync_time = false;
    s_last_sync_utc = 0;
    s_sync_hour = 0;
    s_sync_min = 0;

    s_wifi_connected = false;
    s_wifi_failed = false;
    s_wifi_icon_offline = false;
    s_refreshing = false;
    s_spinning = false;
    s_refresh_icon_kind = REFRESH_ICON_RELOAD;
    s_seen_refresh_seq = 0;

    clear_notice();
    s_angry_active = false;
    s_angry_start_ms = 0;
    s_fresh_tap_count = 0;
    s_last_fresh_tap_ms = 0;
    s_data_fail_active = false;
    s_data_fail_start_ms = 0;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_remove_style_all(screen);
    lv_obj_set_scrollable(screen, false);

    /* 240 × 320 表盘底画：天空、云层、星点、山脊湖面、半透明读数板与刷新键玻璃底 */
    s_face = make_clean_obj(screen, 0, 0, FACE_W, FACE_H);
    lv_obj_center(s_face);
    lv_obj_add_event_cb(s_face, face_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    /* 1. 顶部信息栏：左侧定位与城市，右侧日期与 Wi-Fi 状态（margin: 12 16, height: 18） */
    lv_obj_t *loc_icon = make_icon(s_face, &clock_icon_location, CLOCK_TEXT);
    lv_obj_set_pos(loc_icon, 16, 15);
    make_label(s_face, CLOCK_CITY, 32, 13, 0, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);

    s_wifi_icon = make_icon(s_face, &clock_icon_wifi, CLOCK_TEXT);
    lv_obj_set_pos(s_wifi_icon, 209, 14);
    s_date_label = make_label(s_face, "等待校时", 64, 13, 137, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_RIGHT);

    /* 2. 主时钟行：HH : MM + 圆形秒环（水平总宽 70 + 18 + 70 + 8 + 28 = 194，左右各留 23 px） */
    s_hour_label = make_label(s_face, "--", 23, 35, 70, &clock_font_time, CLOCK_TEXT, LV_TEXT_ALIGN_CENTER);

    lv_obj_t *colon_top = make_clean_obj(s_face, 99, 49, 7, 7);
    lv_obj_set_style_bg_color(colon_top, lv_color_hex(CLOCK_TEXT), 0);
    lv_obj_set_style_bg_opa(colon_top, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(colon_top, LV_RADIUS_CIRCLE, 0);

    lv_obj_t *colon_bot = make_clean_obj(s_face, 99, 69, 7, 7);
    lv_obj_set_style_bg_color(colon_bot, lv_color_hex(CLOCK_TEXT), 0);
    lv_obj_set_style_bg_opa(colon_bot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(colon_bot, LV_RADIUS_CIRCLE, 0);

    s_min_label = make_label(s_face, "--", 111, 35, 70, &clock_font_time, CLOCK_TEXT, LV_TEXT_ALIGN_CENTER);

    s_sec_arc = lv_arc_create(s_face);
    lv_obj_remove_style_all(s_sec_arc);
    lv_obj_set_clickable(s_sec_arc, false);
    lv_obj_set_scrollable(s_sec_arc, false);
    lv_obj_set_pos(s_sec_arc, 189, 57);
    lv_obj_set_size(s_sec_arc, 28, 28);
    lv_arc_set_bg_angles(s_sec_arc, 0, 360);
    lv_arc_set_rotation(s_sec_arc, 270);
    lv_arc_set_range(s_sec_arc, 0, 60);
    lv_arc_set_value(s_sec_arc, 0);
    lv_obj_set_style_arc_color(s_sec_arc, lv_color_hex(CLOCK_TEXT), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_sec_arc, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_sec_arc, 2, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_sec_arc, lv_color_hex(CLOCK_TEXT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_sec_arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_sec_arc, 2, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_sec_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_sec_arc, LV_OPA_TRANSP, LV_PART_KNOB);

    s_sec_label = make_label(s_sec_arc, "--", 0, 0, 0, &clock_font_seconds, CLOCK_TEXT, LV_TEXT_ALIGN_CENTER);
    lv_obj_center(s_sec_label);

    /* 3. 中部云朵灵宠（67, 93, 106 × 67，可点击互动） */
    display_pet_init(s_face, on_pet_tap);

    /* 4. 室内 / 室外半透明读数板（底板与中线由 sky_art 绘制于 x=11..229, y=162..257） */
    lv_obj_t *in_title = make_centered_row(s_face, 11, 109, 171, 16, 4);
    make_icon(in_title, &clock_icon_home, CLOCK_TEXT);
    make_label(in_title, "室内", 0, 0, 0, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);

    s_indoor_temp_label = make_label(s_face, "--.-\xC2\xB0", 11, 190, 109, &clock_font_temp, CLOCK_TEXT, LV_TEXT_ALIGN_CENTER);

    lv_obj_t *in_humi_row = make_centered_row(s_face, 11, 109, 223, 16, 3);
    make_icon(in_humi_row, &clock_icon_drop, CLOCK_DROP);
    s_indoor_humi_label = make_label(in_humi_row, "--.-%", 0, 0, 0, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);

    s_indoor_bar = make_humidity_bar(s_face, 28, 245);

    lv_obj_t *out_title = make_centered_row(s_face, 120, 109, 171, 16, 4);
    make_icon(out_title, &clock_icon_leaf, CLOCK_TEXT);
    make_label(out_title, "室外", 0, 0, 0, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);

    s_outdoor_temp_label = make_label(s_face, "--\xC2\xB0", 120, 190, 109, &clock_font_temp, CLOCK_TEXT, LV_TEXT_ALIGN_CENTER);

    lv_obj_t *out_humi_row = make_centered_row(s_face, 120, 109, 223, 16, 3);
    make_icon(out_humi_row, &clock_icon_drop, CLOCK_DROP);
    s_outdoor_humi_label = make_label(out_humi_row, "--%", 0, 0, 0, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);

    s_outdoor_bar = make_humidity_bar(s_face, 138, 245);

    /* 5. 底部温差、同步状态与玻璃圆形刷新键（圆心 204, 288，半径 22） */
    s_delta_label = make_label(s_face, "正在测量\xE2\x80\xA6", 19, 271, 157, &clock_font_ui, CLOCK_TEXT, LV_TEXT_ALIGN_LEFT);
    s_status_label = make_label(s_face, "正在连接网络\xE2\x80\xA6", 19, 289, 157, &clock_font_ui, CLOCK_SUBTEXT, LV_TEXT_ALIGN_LEFT);

    s_refresh_btn = lv_button_create(s_face);
    lv_obj_remove_style_all(s_refresh_btn);
    lv_obj_set_pos(s_refresh_btn, 182, 266);
    lv_obj_set_size(s_refresh_btn, 44, 44);
    lv_obj_set_ext_click_area(s_refresh_btn, 6);
    lv_obj_set_scrollable(s_refresh_btn, false);
    lv_obj_set_style_radius(s_refresh_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_refresh_btn, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(s_refresh_btn, lv_color_hex(CLOCK_TEXT), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(s_refresh_btn, 38, LV_STATE_PRESSED);
    lv_obj_add_event_cb(s_refresh_btn, refresh_btn_cb, LV_EVENT_CLICKED, NULL);

    s_refresh_icon = make_icon(s_refresh_btn, &clock_icon_refresh, CLOCK_TEXT);
    lv_obj_center(s_refresh_icon);
    lv_image_set_pivot(s_refresh_icon, 10, 10);

    apply_theme(CLOCK_WAIT, false);
    update_delta_label();
    render_status_and_controls();
}
