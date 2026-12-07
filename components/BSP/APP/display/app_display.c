#include "display/app_display.h"
#include "app_main.h"
#include "display/lcd_dev.h"
#include "display/lvgl_display.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * SSR-03「气象灵宠 · Bit-Companion」配色 Token（针对 ILI9341 RGB565 高对比调优）
 * ========================================================================== */
#define COL_BG             0x141B2DU /* 午夜靛蓝主背景 */
#define COL_STAGE          0x1C2640U /* 主舞台与栖息卡片背景 */
#define COL_STAGE_BORDER   0x2A385EU /* 舞台边框 */
#define COL_PET_BOX        0x151E34U /* 小宠互动舞台内框背景 */
#define COL_PET_BORDER     0x26355AU /* 小宠内框边框 */
#define COL_SHADOW         0x0B101EU /* 小宠脚底投影 */
#define COL_TEXT           0xF4F7FFU /* 高对比纯白正文 */
#define COL_MUTED          0x8B9CC4U /* 柔和灰蓝次要文字 */
#define COL_DIM            0x536692U /* 低调提示文字 */
#define COL_BUBBLE_BG      0x27365BU /* 情绪对话气泡底色 */
#define COL_YELLOW         0xFFD24CU /* 奶油黄（主操作键 / 气泡文字） */
#define COL_YELLOW_PRESS   0xE5B83BU /* 按钮按下态暖黄 */
#define COL_YELLOW_LIP     0xB38A1BU /* 按钮底部立体描边 */
#define COL_MINT           0x4CE0B3U /* 室内薄荷绿强调色 / Wi-Fi 在线色 */
#define COL_MINT_SOFT      0x93EED2U /* 室内湿度浅薄荷色 */
#define COL_MINT_BORDER    0x26454EU /* 室内卡片描边 */
#define COL_SKY            0x56B4FFU /* 室外天空蓝强调色 / 刷新边框 */
#define COL_SKY_SOFT       0x96D0FFU /* 室外湿度浅天蓝色 */
#define COL_SKY_BORDER     0x29416BU /* 室外卡片描边 */
#define COL_BAR_TRACK      0x12192BU /* 底部胶囊进度条轨道 */
#define COL_BTN_SYNC_BG    0x273760U /* 刷新中按钮背景 */
#define COL_BTN_SYNC_TXT   0x9DD1FFU /* 刷新中按钮文字 */
#define COL_FACE_INK       0x1B2540U /* 小宠五官深蓝墨色 */
#define COL_CHEEK          0xFF8AA0U /* 小宠腮红 */
#define COL_PROP_HOT       0xFF9F43U /* 炎热状态小图标色 */

/* 小宠云朵本体随温湿度变化的情绪色调 */
#define COL_CLOUD_COZY     0xEEF4FFU
#define COL_CLOUD_HOT      0xFFE4D1U
#define COL_CLOUD_COLD     0xD6ECFFU
#define COL_CLOUD_HUMID    0xD6F7ECU
#define COL_CLOUD_WAIT     0xDCE4F5U

/* 刷新失败与冷却状态配色 */
#define COL_ERR_WIFI          0xFF5C72U /* Wi-Fi 失败主强调色（珊瑚红） */
#define COL_ERR_WIFI_DIM      0x6E2C3EU /* Wi-Fi 失败闪烁暗红 */
#define COL_ERR_WIFI_SOFT     0xFF9EABU /* Wi-Fi 失败浅红文字 */
#define COL_ERR_WIFI_BG       0x3B1D2CU /* Wi-Fi 失败按钮与气泡底色 */
#define COL_CLOUD_WIFI_FAIL   0x9BA8C4U /* Wi-Fi 失联时黯淡灰白云朵 */

#define COL_ERR_DATA          0xFF9F43U /* 数据获取失败主强调色（琥珀橙） */
#define COL_ERR_DATA_DIM      0x5A3C1EU /* 数据获取失败闪烁暗琥珀 */
#define COL_ERR_DATA_SOFT     0xFFD099U /* 数据获取失败浅橙文字 */
#define COL_ERR_DATA_BG       0x3A2A1AU /* 数据获取失败按钮与气泡底色 */
#define COL_CLOUD_DATA_FAIL   0xFFE4BEU /* 数据获取失败时受惊暖黄云朵 */

/* 同步完成 / 新鲜度确认态与小宠生气彩蛋配色 */
#define COL_BTN_SYNCED_BG     0x1A3535U /* 刚同步完成 / 数据仍新鲜的薄荷深底 */
#define COL_BTN_SYNCED_PRESS  0x224646U /* 确认态按下微亮反馈 */

#define COL_ANGRY_MAIN        0xFF5C5CU /* 小宠生气主强调色（炽烈珊瑚红） */
#define COL_ANGRY_DIM         0x7A2B2BU /* 小宠生气脉冲暗红 */
#define COL_ANGRY_SOFT        0xFFB8B8U /* 小宠生气浅红文字 */
#define COL_ANGRY_BG          0x461F28U /* 小宠生气按钮与气泡底色 */
#define COL_ANGRY_PRESS       0x582733U /* 生气态按下反馈 */
#define COL_ANGRY_CHEEK       0xFF4D6AU /* 生气鼓腮深红腮红 */
#define COL_CLOUD_ANGRY       0xFFD0CCU /* 生气气鼓鼓涨红云朵 */

/* 温度进度条映射量程（单位：0.1 °C，对应 -10.0°C ~ 45.0°C） */
#define BAR_TEMP_MIN_X10   (-100)
#define BAR_TEMP_MAX_X10   (450)

/* 布局基准坐标（用于动画相对偏移，确保只触发局部脏矩形重绘） */
#define PET_BODY_BASE_X       12
#define PET_BODY_BASE_Y       27
#define PET_SHADOW_CX         38
#define PET_PROP_BASE_Y       5
#define BUBBLE_BASE_X         94
#define BUBBLE_BASE_Y         11
#define BTN_BASE_X            10
#define BTN_BASE_Y            264
#define DOT_BASE_Y            18

/* 失败反馈动效节奏（10 × 320 ms = 3.2 s） */
#define FAIL_ANIM_TICK_MS     320U
#define FAIL_ANIM_TOTAL_TICKS 10U

/* 小宠生气彩蛋节奏（8 × 300 ms = 2.4 s）与新鲜期连点阈值 */
#define ANGRY_ANIM_TICK_MS     300U
#define ANGRY_ANIM_TOTAL_TICKS 8U
#define ANGRY_RETRIGGER_MS     350U
#define FRESH_SPAM_TRIGGER     3U
#define FRESH_SPAM_WINDOW_MS   15000U
#define SYNCED_HINT_MS         1800U
#define FRESH_HINT_MS          1400U

typedef enum {
    PET_MOOD_WAIT = 0,
    PET_MOOD_COZY,
    PET_MOOD_HOT,
    PET_MOOD_COLD,
    PET_MOOD_HUMID,
} pet_mood_t;

typedef enum {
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

static lv_obj_t *s_pet_zone;
static lv_obj_t *s_pet_prop;
static lv_obj_t *s_pet_shadow;
static lv_obj_t *s_pet_body;
static lv_obj_t *s_cloud_puff1;
static lv_obj_t *s_cloud_puff2;
static lv_obj_t *s_cloud_base;
static lv_obj_t *s_eye_l;
static lv_obj_t *s_eye_r;
static lv_obj_t *s_brow_l1;
static lv_obj_t *s_brow_l2;
static lv_obj_t *s_brow_r1;
static lv_obj_t *s_brow_r2;
static lv_obj_t *s_cheek_l;
static lv_obj_t *s_cheek_r;
static lv_obj_t *s_mouth;

static lv_obj_t *s_bubble_box;
static lv_obj_t *s_bubble_label;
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

static lv_timer_t *s_boop_timer;
static lv_timer_t *s_fail_phase_timer;
static lv_timer_t *s_angry_phase_timer;
static lv_timer_t *s_hint_timer;

/* 动画与数据缓存，避免内容不变时重复触发布局与脏区重绘 */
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

static pet_mood_t s_cur_mood = PET_MOOD_WAIT;
static bool s_is_refreshing;
static bool s_is_booped;
static bool s_is_angry;
static bool s_wifi_online;
static bool s_wifi_failed;
static app_refresh_err_t s_fail_anim = APP_REFRESH_ERR_NONE;
static uint8_t s_fail_phase_tick;
static uint8_t s_angry_phase_tick;
static uint32_t s_angry_started_ms;
static uint32_t s_seen_refresh_seq;
static btn_mode_t s_btn_mode = BTN_MODE_UNINIT;
static bool s_hint_btn_active;
static bool s_hint_bubble_active;
static const char *s_synced_btn_text;
static uint8_t s_fresh_tap_count;
static uint32_t s_last_fresh_tap_ms;
static uint8_t s_boop_msg_idx;
static int s_last_sec = -1;

/* ==========================================================================
 * 通用工具函数
 * ========================================================================== */
static void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

static lv_obj_t *make_clean_obj(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int32_t x, int32_t y, int32_t w,
                            const lv_font_t *font, uint32_t hex_color, lv_text_align_t align)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(label, x, y);
    if (w > 0)
        lv_obj_set_width(label, w);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(hex_color), 0);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

static void format_tenths(char *buf, size_t cap, int32_t val_x10)
{
    const long mag = (val_x10 < 0) ? -(long)val_x10 : (long)val_x10;
    snprintf(buf, cap, "%s%ld.%ld", val_x10 < 0 ? "-" : "", mag / 10, mag % 10);
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ==========================================================================
 * 动画回调（强类型封装，规避函数指针转换未定义行为）
 * ========================================================================== */
static void anim_obj_y_cb(void *var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}

/* 3 轮衰减水平抖动曲线（0..100 进度，首尾严格归零避免坐标漂移） */
static int32_t sample_damped_shake(int32_t progress, int32_t amp)
{
    static const int8_t k_wave[] = {0, -100, 95, -75, 60, -35, 20, -10, 0};
    const int32_t segs = (int32_t)(sizeof(k_wave) / sizeof(k_wave[0])) - 1;
    const int32_t scaled = clamp_i32(progress, 0, 100) * segs;
    const int32_t idx = clamp_i32(scaled / 100, 0, segs - 1);
    const int32_t rem = scaled % 100;
    const int32_t v0 = k_wave[idx];
    const int32_t v1 = k_wave[idx + 1];
    const int32_t interp = v0 + ((v1 - v0) * rem) / 100;
    return (interp * amp) / 100;
}

/* 惊吓弹跳 + 卡顿双回弹曲线（0..100 进度，正值表示向上抬升） */
static int32_t sample_recoil_bounce(int32_t progress, int32_t peak)
{
    static const int8_t k_bounce[] = {0, 100, 35, -20, 55, 10, -10, 25, 0};
    const int32_t segs = (int32_t)(sizeof(k_bounce) / sizeof(k_bounce[0])) - 1;
    const int32_t scaled = clamp_i32(progress, 0, 100) * segs;
    const int32_t idx = clamp_i32(scaled / 100, 0, segs - 1);
    const int32_t rem = scaled % 100;
    const int32_t v0 = k_bounce[idx];
    const int32_t v1 = k_bounce[idx + 1];
    const int32_t interp = v0 + ((v1 - v0) * rem) / 100;
    return (interp * peak) / 100;
}

/* 小宠上下浮动与脚底阴影宽度同相位联动（仅局部刷新 78×100 舞台） */
static void anim_pet_bob_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t max_lift = s_is_refreshing ? 10 : 6;
    const int32_t body_y = PET_BODY_BASE_Y - (progress * max_lift) / 100;
    const int32_t shadow_w = 34 - (progress * (s_is_refreshing ? 12 : 8)) / 100;

    lv_obj_set_y(s_pet_body, body_y);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* 戳一戳起跳动画 */
static void anim_pet_boop_cb(void *var, int32_t lift_px)
{
    (void)var;
    const int32_t shadow_w = clamp_i32(34 - lift_px, 18, 36);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y - lift_px);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* Wi-Fi 失败阶段 1：左右衰减摇头（X 轴主动作） */
static void anim_pet_wifi_shake_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t dx = sample_damped_shake(progress, 7);
    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X + dx);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y + 1);
    lv_obj_set_width(s_pet_shadow, 36);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - 18 + dx / 2);
}

/* Wi-Fi 失败阶段 2：失落低垂叹气（贴近投影缓慢沉浮） */
static void anim_pet_wifi_droop_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t body_y = PET_BODY_BASE_Y + 2 + (progress * 3) / 100;
    const int32_t shadow_w = 36 + (progress * 4) / 100;

    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);
    lv_obj_set_y(s_pet_body, body_y);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* 数据获取失败阶段 1：受惊竖向弹起 + 双重卡顿回弹（Y 轴主动作） */
static void anim_pet_data_recoil_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t lift = sample_recoil_bounce(progress, 8);
    const int32_t shadow_w = clamp_i32(34 - lift, 22, 38);

    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y - lift);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* 数据获取失败阶段 2：间歇焦急小颤跳 */
static void anim_pet_data_shudder_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t lift = (progress * 4) / 100;
    const int32_t shadow_w = 34 - (progress * 5) / 100;

    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y - lift);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* 小宠生气彩蛋阶段 1：气鼓鼓高频颤抖 + 双跺脚（0..100 进度，首尾归零） */
static void anim_pet_angry_stomp_cb(void *var, int32_t progress)
{
    (void)var;
    static const int8_t k_stomp_y[] = {0, -6, 3, -5, 3, -3, 2, -1, 0};
    const int32_t segs = (int32_t)(sizeof(k_stomp_y) / sizeof(k_stomp_y[0])) - 1;
    const int32_t scaled = clamp_i32(progress, 0, 100) * segs;
    const int32_t idx = clamp_i32(scaled / 100, 0, segs - 1);
    const int32_t rem = scaled % 100;
    const int32_t dy = k_stomp_y[idx] + ((k_stomp_y[idx + 1] - k_stomp_y[idx]) * rem) / 100;
    const int32_t dx = sample_damped_shake(progress, 5);
    const int32_t shadow_w = clamp_i32(34 + dy * 2, 24, 42);

    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X + dx);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y + dy);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2 + dx / 2);
}

/* 小宠生气彩蛋阶段 2：鼓腮大口喘气（呼应 "Let me breathe!"） */
static void anim_pet_angry_huff_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t lift = (progress * 5) / 100;
    const int32_t shadow_w = 36 - (progress * 6) / 100;

    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y + 1 - lift);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

/* 气泡与底部按钮失败反馈动画回调 */
static void anim_bubble_shake_cb(void *var, int32_t progress)
{
    (void)var;
    lv_obj_set_x(s_bubble_box, BUBBLE_BASE_X + sample_damped_shake(progress, 4));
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

/* 双眼周期眨眼：同时驱动左右眼高度并保持垂直居中 */
static void anim_pet_blink_cb(void *var, int32_t eye_h)
{
    (void)var;
    if (s_is_booped || s_is_angry || s_fail_anim != APP_REFRESH_ERR_NONE)
        return;

    const int32_t eye_y = 22 + (7 - eye_h) / 2;
    lv_obj_set_height(s_eye_l, eye_h);
    lv_obj_set_y(s_eye_l, eye_y);
    lv_obj_set_height(s_eye_r, eye_h);
    lv_obj_set_y(s_eye_r, eye_y);
}

/* 读数变化平滑数字滚动回调 */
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

/* ==========================================================================
 * 动画控制与情绪状态机
 * ========================================================================== */
static void stop_all_pet_body_anims(void)
{
    lv_anim_delete(s_pet_body, anim_pet_bob_cb);
    lv_anim_delete(s_pet_body, anim_pet_boop_cb);
    lv_anim_delete(s_pet_body, anim_pet_wifi_shake_cb);
    lv_anim_delete(s_pet_body, anim_pet_wifi_droop_cb);
    lv_anim_delete(s_pet_body, anim_pet_data_recoil_cb);
    lv_anim_delete(s_pet_body, anim_pet_data_shudder_cb);
    lv_anim_delete(s_pet_body, anim_pet_angry_stomp_cb);
    lv_anim_delete(s_pet_body, anim_pet_angry_huff_cb);
}

static void reset_pet_body_pos(void)
{
    lv_obj_set_pos(s_pet_body, PET_BODY_BASE_X, PET_BODY_BASE_Y);
    lv_obj_set_width(s_pet_shadow, 34);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - 17);
}

static void set_angry_brows_visible(bool visible)
{
    const bool hidden = !visible;
    lv_obj_set_hidden(s_brow_l1, hidden);
    lv_obj_set_hidden(s_brow_l2, hidden);
    lv_obj_set_hidden(s_brow_r1, hidden);
    lv_obj_set_hidden(s_brow_r2, hidden);
}

static void restore_pet_normal_face(void)
{
    set_angry_brows_visible(false);

    lv_obj_set_pos(s_eye_l, 15, 22);
    lv_obj_set_size(s_eye_l, 5, 7);
    lv_obj_set_style_radius(s_eye_l, 3, 0);

    lv_obj_set_pos(s_eye_r, 32, 22);
    lv_obj_set_size(s_eye_r, 5, 7);
    lv_obj_set_style_radius(s_eye_r, 3, 0);

    lv_obj_set_pos(s_cheek_l, 9, 29);
    lv_obj_set_size(s_cheek_l, 6, 4);
    lv_obj_set_style_radius(s_cheek_l, 2, 0);
    lv_obj_set_style_bg_color(s_cheek_l, lv_color_hex(COL_CHEEK), 0);
    lv_obj_set_hidden(s_cheek_l, false);

    lv_obj_set_pos(s_cheek_r, 37, 29);
    lv_obj_set_size(s_cheek_r, 6, 4);
    lv_obj_set_style_radius(s_cheek_r, 2, 0);
    lv_obj_set_style_bg_color(s_cheek_r, lv_color_hex(COL_CHEEK), 0);
    lv_obj_set_hidden(s_cheek_r, false);
}

static void apply_wifi_header_visual(void)
{
    if (s_fail_anim == APP_REFRESH_ERR_WIFI_FAIL)
        return;

    set_text_if_changed(s_city_wifi_label, "WUHAN  " LV_SYMBOL_WIFI);
    const uint32_t col = s_wifi_online ? COL_MINT : (s_wifi_failed ? COL_ERR_WIFI_SOFT : COL_MUTED);
    lv_obj_set_style_text_color(s_city_wifi_label, lv_color_hex(col), 0);
}

static void start_pet_bob_anim(bool excited)
{
    stop_all_pet_body_anims();
    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_body);
    lv_anim_set_exec_cb(&a, anim_pet_bob_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, excited ? 280 : 1200);
    lv_anim_set_reverse_duration(&a, excited ? 280 : 1200);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

static void start_pet_blink_anim(void)
{
    lv_anim_delete(s_eye_l, anim_pet_blink_cb);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_eye_l);
    lv_anim_set_exec_cb(&a, anim_pet_blink_cb);
    lv_anim_set_values(&a, 7, 2);
    lv_anim_set_duration(&a, 75);
    lv_anim_set_reverse_duration(&a, 85);
    lv_anim_set_delay(&a, 2400);
    lv_anim_set_repeat_delay(&a, 3400);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

static void start_prop_float_anim(bool urgent)
{
    lv_anim_delete(s_pet_prop, anim_obj_y_cb);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_prop);
    lv_anim_set_exec_cb(&a, anim_obj_y_cb);
    lv_anim_set_values(&a, urgent ? (PET_PROP_BASE_Y - 2) : PET_PROP_BASE_Y,
                       urgent ? (PET_PROP_BASE_Y + 4) : (PET_PROP_BASE_Y + 4));
    lv_anim_set_duration(&a, urgent ? 220 : 950);
    lv_anim_set_reverse_duration(&a, urgent ? 220 : 950);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

static void trigger_bubble_pop(void)
{
    lv_anim_delete(s_bubble_box, anim_obj_y_cb);
    lv_anim_delete(s_bubble_box, anim_bubble_shake_cb);
    lv_obj_set_x(s_bubble_box, BUBBLE_BASE_X);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_bubble_box);
    lv_anim_set_exec_cb(&a, anim_obj_y_cb);
    lv_anim_set_values(&a, BUBBLE_BASE_Y + 3, BUBBLE_BASE_Y);
    lv_anim_set_duration(&a, 280);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_start(&a);
}

static void trigger_bubble_shake(void)
{
    lv_anim_delete(s_bubble_box, anim_obj_y_cb);
    lv_anim_delete(s_bubble_box, anim_bubble_shake_cb);
    lv_obj_set_pos(s_bubble_box, BUBBLE_BASE_X, BUBBLE_BASE_Y);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_bubble_box);
    lv_anim_set_exec_cb(&a, anim_bubble_shake_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 520);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);
}

static const char *mood_bubble_text(pet_mood_t mood)
{
    switch (mood)
    {
    case PET_MOOD_COZY:  return "Cozy & nice!";
    case PET_MOOD_HOT:   return "Toasty out!";
    case PET_MOOD_COLD:  return "Air is chilly~";
    case PET_MOOD_HUMID: return "So muggy...";
    case PET_MOOD_WAIT:
    default:             return "Waking up...";
    }
}

static void apply_pet_appearance(pet_mood_t mood, bool refreshing)
{
    uint32_t cloud_hex = COL_CLOUD_COZY;
    const char *prop_str = "*";
    uint32_t prop_hex = COL_YELLOW;

    switch (mood)
    {
    case PET_MOOD_HOT:
        cloud_hex = COL_CLOUD_HOT;
        prop_str = LV_SYMBOL_CHARGE;
        prop_hex = COL_PROP_HOT;
        break;
    case PET_MOOD_COLD:
        cloud_hex = COL_CLOUD_COLD;
        prop_str = "*";
        prop_hex = COL_SKY_SOFT;
        break;
    case PET_MOOD_HUMID:
        cloud_hex = COL_CLOUD_HUMID;
        prop_str = LV_SYMBOL_TINT;
        prop_hex = COL_SKY;
        break;
    case PET_MOOD_WAIT:
        cloud_hex = COL_CLOUD_WAIT;
        prop_str = "...";
        prop_hex = COL_MUTED;
        break;
    case PET_MOOD_COZY:
    default:
        cloud_hex = COL_CLOUD_COZY;
        prop_str = "*";
        prop_hex = COL_YELLOW;
        break;
    }

    if (refreshing)
    {
        prop_str = LV_SYMBOL_WIFI;
        prop_hex = COL_SKY;
    }

    const lv_color_t cloud_col = lv_color_hex(cloud_hex);
    lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
    lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
    lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

    /* 寒冷时嘴巴切换成圆形小嘴，其余情绪保持微笑弧 */
    if (mood == PET_MOOD_COLD)
    {
        lv_obj_set_pos(s_mouth, 23, 29);
        lv_obj_set_size(s_mouth, 6, 6);
        lv_obj_set_style_radius(s_mouth, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_FULL, 0);
    }
    else
    {
        lv_obj_set_pos(s_mouth, 22, 29);
        lv_obj_set_size(s_mouth, 8, 5);
        lv_obj_set_style_radius(s_mouth, 4, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_BOTTOM, 0);
    }

    set_text_if_changed(s_pet_prop, prop_str);
    lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(prop_hex), 0);

    if (!s_is_booped && !s_hint_bubble_active)
    {
        set_text_if_changed(s_bubble_label, refreshing ? "Syncing...!" : mood_bubble_text(mood));
    }
}

static pet_mood_t evaluate_mood(const sensor_sample_t *indoor, const app_net_sample_t *outdoor)
{
    const bool has_in = sensor_sample_valid(indoor);
    const bool has_out = (outdoor != NULL);

    if (!has_in && !has_out)
        return PET_MOOD_WAIT;

    if (has_in)
    {
        if (indoor->humi_rh_x10 >= 700U)
            return PET_MOOD_HUMID;
        if (indoor->humi_rh_x10 <= 350U)
            return PET_MOOD_COLD;
        if (indoor->temp_c_x10 >= 280 || (has_out && outdoor->temp_c >= 32))
            return PET_MOOD_HOT;
        if (indoor->temp_c_x10 <= 180 || (has_out && outdoor->temp_c <= 5))
            return PET_MOOD_COLD;
        return PET_MOOD_COZY;
    }

    if (outdoor->temp_c >= 32)
        return PET_MOOD_HOT;
    if (outdoor->temp_c <= 8)
        return PET_MOOD_COLD;
    if (outdoor->humi_rh >= 78U)
        return PET_MOOD_HUMID;
    return PET_MOOD_COZY;
}

/* ==========================================================================
 * 刷新失败差异化动效（Wi-Fi 连接失败 vs 天气数据获取失败）
 * ========================================================================== */
static void set_data_fail_eyes(bool swap)
{
    if (!swap)
    {
        /* o_O：左眼圆睁、右眼微眯 */
        lv_obj_set_pos(s_eye_l, 14, 21);
        lv_obj_set_size(s_eye_l, 7, 7);
        lv_obj_set_style_radius(s_eye_l, LV_RADIUS_CIRCLE, 0);

        lv_obj_set_pos(s_eye_r, 32, 24);
        lv_obj_set_size(s_eye_r, 6, 3);
        lv_obj_set_style_radius(s_eye_r, 2, 0);
    }
    else
    {
        /* O_o：左右眼交替眨动，强化数据异常的晕眩感 */
        lv_obj_set_pos(s_eye_l, 14, 24);
        lv_obj_set_size(s_eye_l, 6, 3);
        lv_obj_set_style_radius(s_eye_l, 2, 0);

        lv_obj_set_pos(s_eye_r, 31, 21);
        lv_obj_set_size(s_eye_r, 7, 7);
        lv_obj_set_style_radius(s_eye_r, LV_RADIUS_CIRCLE, 0);
    }
}

static void wifi_shake_done_cb(lv_anim_t *a)
{
    (void)a;
    if (s_fail_anim != APP_REFRESH_ERR_WIFI_FAIL)
        return;

    /* 摇头结束后切入低垂叹气动效，持续到失败展示结束 */
    lv_anim_t droop;
    lv_anim_init(&droop);
    lv_anim_set_var(&droop, s_pet_body);
    lv_anim_set_exec_cb(&droop, anim_pet_wifi_droop_cb);
    lv_anim_set_values(&droop, 0, 100);
    lv_anim_set_duration(&droop, 820);
    lv_anim_set_reverse_duration(&droop, 820);
    lv_anim_set_path_cb(&droop, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&droop, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&droop);
}

static void data_recoil_done_cb(lv_anim_t *a)
{
    (void)a;
    if (s_fail_anim != APP_REFRESH_ERR_DATA_FAIL)
        return;

    /* 受惊弹跳后转为间歇性小颤跳，等待超时恢复 */
    lv_anim_t shudder;
    lv_anim_init(&shudder);
    lv_anim_set_var(&shudder, s_pet_body);
    lv_anim_set_exec_cb(&shudder, anim_pet_data_shudder_cb);
    lv_anim_set_values(&shudder, 0, 100);
    lv_anim_set_duration(&shudder, 210);
    lv_anim_set_reverse_duration(&shudder, 210);
    lv_anim_set_repeat_delay(&shudder, 260);
    lv_anim_set_path_cb(&shudder, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&shudder, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&shudder);
}

static void set_btn_visual(btn_mode_t mode);
static void stop_angry_anim(bool restore_normal);
static void stop_fresh_hint(bool restore_normal);

static void update_delta_label(void)
{
    if (s_has_indoor_val && s_has_outdoor_val)
    {
        char text[32];
        const int32_t diff_x10 = s_cur_in_temp_x10 - s_cur_out_temp * 10;
        const long mag = (diff_x10 < 0) ? -(long)diff_x10 : (long)diff_x10;
        snprintf(text, sizeof(text), "In %s%ld.%ld\xC2\xB0 vs out",
                 diff_x10 >= 0 ? "+" : "-", mag / 10, mag % 10);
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

static void sync_btn_state(const app_refresh_status_t *status)
{
    if (status->in_progress)
        set_btn_visual(BTN_MODE_SYNC);
    else if (s_fail_anim == APP_REFRESH_ERR_WIFI_FAIL)
        set_btn_visual(BTN_MODE_FAIL_WIFI);
    else if (s_fail_anim == APP_REFRESH_ERR_DATA_FAIL)
        set_btn_visual(BTN_MODE_FAIL_DATA);
    else if (s_is_angry)
        set_btn_visual(BTN_MODE_ANGRY);
    else if (s_hint_btn_active)
        set_btn_visual(BTN_MODE_SYNCED);
    else
        set_btn_visual(BTN_MODE_IDLE);
}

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

static void stop_fail_anim(bool restore_normal)
{
    if (s_fail_phase_timer != NULL)
    {
        lv_timer_delete(s_fail_phase_timer);
        s_fail_phase_timer = NULL;
    }

    if (s_fail_anim == APP_REFRESH_ERR_NONE)
        return;

    s_fail_anim = APP_REFRESH_ERR_NONE;
    s_fail_phase_tick = 0;

    stop_all_pet_body_anims();
    reset_pet_body_pos();

    lv_anim_delete(s_bubble_box, anim_obj_y_cb);
    lv_anim_delete(s_bubble_box, anim_bubble_shake_cb);
    lv_obj_set_pos(s_bubble_box, BUBBLE_BASE_X, BUBBLE_BASE_Y);
    lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_BUBBLE_BG), 0);
    lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_YELLOW), 0);

    lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
    lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
    lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);
    lv_anim_delete(s_btn_label, anim_btn_recoil_cb);

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);
    lv_obj_set_style_border_color(s_card_out, lv_color_hex(COL_SKY_BORDER), 0);
    lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(COL_SKY), 0);
    lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_MUTED), 0);

    apply_wifi_header_visual();
    restore_pet_normal_face();
    start_prop_float_anim(false);
    update_delta_label();

    if (restore_normal)
    {
        app_refresh_status_t status;
        app_get_refresh_status(&status);
        sync_btn_state(&status);

        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        if (!s_is_booped)
        {
            start_pet_bob_anim(s_is_refreshing);
            trigger_bubble_pop();
        }
    }
}

static void fail_phase_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_fail_anim == APP_REFRESH_ERR_NONE)
        return;

    ++s_fail_phase_tick;
    if (s_fail_phase_tick >= FAIL_ANIM_TOTAL_TICKS)
    {
        stop_fail_anim(true);
        return;
    }

    const bool phase_alt = (s_fail_phase_tick & 1U) != 0U;

    if (s_fail_anim == APP_REFRESH_ERR_WIFI_FAIL)
    {
        /* Wi-Fi 失败：顶部状态栏与头顶道具交替闪烁“断网 ✕ / Wi-Fi”，舞台红框呼吸 */
        set_text_if_changed(s_pet_prop, phase_alt ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);

        set_text_if_changed(s_city_wifi_label,
                            phase_alt ? ("WUHAN  " LV_SYMBOL_WIFI) : ("NO WIFI  " LV_SYMBOL_CLOSE));
        lv_obj_set_style_text_color(s_city_wifi_label,
                                    lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);

        lv_obj_set_style_border_color(s_pet_zone,
                                      lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);
    }
    else if (s_fail_anim == APP_REFRESH_ERR_DATA_FAIL)
    {
        /* 数据获取失败：室外卡片橙框脉冲 + 按钮三点告警交错闪烁 + 小宠 o_O / O_o 交替眨眼 */
        const uint32_t accent = phase_alt ? COL_ERR_DATA_DIM : COL_ERR_DATA;
        lv_obj_set_style_border_color(s_card_out, lv_color_hex(accent), 0);
        lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(accent), 0);

        for (int i = 0; i < 3; i++)
        {
            const bool lit = (((uint32_t)i + s_fail_phase_tick) & 1U) == 0U;
            lv_obj_set_style_bg_color(s_btn_dots[i], lv_color_hex(lit ? COL_ERR_DATA : COL_ERR_DATA_DIM), 0);
        }

        if ((s_fail_phase_tick & 1U) == 0U)
            set_data_fail_eyes(((s_fail_phase_tick >> 1U) & 1U) != 0U);
    }
}

static void start_fail_anim(app_refresh_err_t err)
{
    if (err != APP_REFRESH_ERR_WIFI_FAIL && err != APP_REFRESH_ERR_DATA_FAIL)
        return;

    /* 清理可能存在的旧失败动效、生气彩蛋、确认提示或戳一戳状态 */
    stop_fail_anim(false);
    stop_angry_anim(false);
    stop_fresh_hint(false);
    if (s_boop_timer != NULL)
    {
        lv_timer_delete(s_boop_timer);
        s_boop_timer = NULL;
    }
    s_is_booped = false;

    s_fail_anim = err;
    s_fail_phase_tick = 0;
    stop_all_pet_body_anims();
    reset_pet_body_pos();

    if (err == APP_REFRESH_ERR_WIFI_FAIL)
    {
        /* ---- 方案 A：Wi-Fi 连接失败（珊瑚红 + 水平摇头 + 低垂叹气 + 顶部 Wi-Fi 告警） ---- */
        const lv_color_t cloud_col = lv_color_hex(COL_CLOUD_WIFI_FAIL);
        lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

        /* 失落平眼 -_- + 隐去腮红 + 倒弧撇嘴 */
        lv_obj_set_pos(s_eye_l, 14, 25);
        lv_obj_set_size(s_eye_l, 7, 2);
        lv_obj_set_style_radius(s_eye_l, 1, 0);
        lv_obj_set_pos(s_eye_r, 31, 25);
        lv_obj_set_size(s_eye_r, 7, 2);
        lv_obj_set_style_radius(s_eye_r, 1, 0);
        lv_obj_set_hidden(s_cheek_l, true);
        lv_obj_set_hidden(s_cheek_r, true);

        lv_obj_set_pos(s_mouth, 22, 31);
        lv_obj_set_size(s_mouth, 8, 5);
        lv_obj_set_style_radius(s_mouth, 4, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_TOP, 0);

        set_text_if_changed(s_pet_prop, LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(COL_ERR_WIFI), 0);
        start_prop_float_anim(false);

        lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_ERR_WIFI), 0);
        set_text_if_changed(s_city_wifi_label, "NO WIFI  " LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(s_city_wifi_label, lv_color_hex(COL_ERR_WIFI), 0);

        lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_ERR_WIFI_BG), 0);
        lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_ERR_WIFI_SOFT), 0);
        set_text_if_changed(s_bubble_label, "Wi-Fi failed!");
        trigger_bubble_shake();

        lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ERR_WIFI_SOFT), 0);
        set_text_if_changed(s_delta_label, "Check Wi-Fi link");

        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_pet_body);
        lv_anim_set_exec_cb(&a, anim_pet_wifi_shake_cb);
        lv_anim_set_values(&a, 0, 100);
        lv_anim_set_duration(&a, 560);
        lv_anim_set_path_cb(&a, lv_anim_path_linear);
        lv_anim_set_completed_cb(&a, wifi_shake_done_cb);
        lv_anim_start(&a);
    }
    else
    {
        /* ---- 方案 B：数据获取失败（琥珀橙 + 竖向惊跳回弹 + o_O 晕眩眼 + 室外卡片脉冲） ---- */
        const lv_color_t cloud_col = lv_color_hex(COL_CLOUD_DATA_FAIL);
        lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

        /* 困惑大小眼 o_O + 保留腮红 + 惊讶 O 形小嘴 */
        set_data_fail_eyes(false);
        lv_obj_set_hidden(s_cheek_l, false);
        lv_obj_set_hidden(s_cheek_r, false);

        lv_obj_set_pos(s_mouth, 23, 29);
        lv_obj_set_size(s_mouth, 6, 6);
        lv_obj_set_style_radius(s_mouth, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_FULL, 0);

        set_text_if_changed(s_pet_prop, LV_SYMBOL_WARNING);
        lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(COL_ERR_DATA), 0);
        start_prop_float_anim(true);

        lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_ERR_DATA), 0);
        lv_obj_set_style_border_color(s_card_out, lv_color_hex(COL_ERR_DATA), 0);
        lv_obj_set_style_bg_color(s_dot_out, lv_color_hex(COL_ERR_DATA), 0);

        lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_ERR_DATA_BG), 0);
        lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_ERR_DATA_SOFT), 0);
        set_text_if_changed(s_bubble_label, "Fetch failed!");
        trigger_bubble_pop();

        lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ERR_DATA_SOFT), 0);
        set_text_if_changed(s_delta_label, "Server no reply");

        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_pet_body);
        lv_anim_set_exec_cb(&a, anim_pet_data_recoil_cb);
        lv_anim_set_values(&a, 0, 100);
        lv_anim_set_duration(&a, 620);
        lv_anim_set_path_cb(&a, lv_anim_path_linear);
        lv_anim_set_completed_cb(&a, data_recoil_done_cb);
        lv_anim_start(&a);
    }

    s_fail_phase_timer = lv_timer_create(fail_phase_timer_cb, FAIL_ANIM_TICK_MS, NULL);
}

/* ==========================================================================
 * 柔和刷新确认提示与小宠生气彩蛋（"Let me breathe!"）
 * ========================================================================== */
static void hint_restore_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    s_hint_timer = NULL;

    const bool had_bubble = s_hint_bubble_active;
    s_hint_btn_active = false;
    s_hint_bubble_active = false;

    app_refresh_status_t status;
    app_get_refresh_status(&status);
    sync_btn_state(&status);

    if (had_bubble && !s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
    {
        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        trigger_bubble_pop();
    }
}

static void stop_fresh_hint(bool restore_normal)
{
    if (s_hint_timer != NULL)
    {
        lv_timer_delete(s_hint_timer);
        s_hint_timer = NULL;
    }

    const bool had_any = s_hint_btn_active || s_hint_bubble_active;
    const bool had_bubble = s_hint_bubble_active;
    s_hint_btn_active = false;
    s_hint_bubble_active = false;

    if (restore_normal && had_any)
    {
        app_refresh_status_t status;
        app_get_refresh_status(&status);
        sync_btn_state(&status);

        if (had_bubble && !s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
        {
            apply_pet_appearance(s_cur_mood, s_is_refreshing);
            trigger_bubble_pop();
        }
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

    if (bubble_text != NULL && !s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
    {
        s_hint_bubble_active = true;
        set_text_if_changed(s_bubble_label, bubble_text);
        trigger_bubble_pop();
    }
    else
    {
        s_hint_bubble_active = false;
    }

    s_hint_timer = lv_timer_create(hint_restore_timer_cb, duration_ms, NULL);
    if (s_hint_timer != NULL)
        lv_timer_set_repeat_count(s_hint_timer, 1);
}

static void set_angry_mouth(bool exhaling)
{
    if (exhaling)
    {
        /* 大口呼气 O 形嘴，呼应 "Let me breathe!" */
        lv_obj_set_pos(s_mouth, 23, 30);
        lv_obj_set_size(s_mouth, 6, 6);
        lv_obj_set_style_radius(s_mouth, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_FULL, 0);
    }
    else
    {
        /* 气鼓鼓倒弧撇嘴 */
        lv_obj_set_pos(s_mouth, 22, 31);
        lv_obj_set_size(s_mouth, 8, 5);
        lv_obj_set_style_radius(s_mouth, 4, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_TOP, 0);
    }
}

static void angry_stomp_done_cb(lv_anim_t *a)
{
    (void)a;
    if (!s_is_angry)
        return;

    /* 跺脚发脾气结束后切入鼓腮喘气动效，直到平复 */
    lv_anim_t huff;
    lv_anim_init(&huff);
    lv_anim_set_var(&huff, s_pet_body);
    lv_anim_set_exec_cb(&huff, anim_pet_angry_huff_cb);
    lv_anim_set_values(&huff, 0, 100);
    lv_anim_set_duration(&huff, 320);
    lv_anim_set_reverse_duration(&huff, 420);
    lv_anim_set_path_cb(&huff, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&huff, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&huff);
}

static void stop_angry_anim(bool restore_normal)
{
    if (s_angry_phase_timer != NULL)
    {
        lv_timer_delete(s_angry_phase_timer);
        s_angry_phase_timer = NULL;
    }

    if (!s_is_angry)
        return;

    s_is_angry = false;
    s_angry_phase_tick = 0;

    stop_all_pet_body_anims();
    reset_pet_body_pos();

    lv_anim_delete(s_bubble_box, anim_obj_y_cb);
    lv_anim_delete(s_bubble_box, anim_bubble_shake_cb);
    lv_obj_set_pos(s_bubble_box, BUBBLE_BASE_X, BUBBLE_BASE_Y);
    lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_BUBBLE_BG), 0);
    lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_YELLOW), 0);

    lv_anim_delete(s_btn_refresh, anim_btn_shake_cb);
    lv_anim_delete(s_btn_refresh, anim_obj_y_cb);
    lv_obj_set_pos(s_btn_refresh, BTN_BASE_X, BTN_BASE_Y);

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);
    lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_MUTED), 0);

    restore_pet_normal_face();
    start_prop_float_anim(false);
    update_delta_label();

    if (restore_normal)
    {
        app_refresh_status_t status;
        app_get_refresh_status(&status);
        sync_btn_state(&status);

        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        if (!s_is_booped)
        {
            start_pet_bob_anim(s_is_refreshing);
            trigger_bubble_pop();
        }
    }
}

static void angry_phase_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!s_is_angry)
        return;

    ++s_angry_phase_tick;
    if (s_angry_phase_tick >= ANGRY_ANIM_TOTAL_TICKS)
    {
        stop_angry_anim(true);
        return;
    }

    const bool phase_alt = (s_angry_phase_tick & 1U) != 0U;

    /* 头顶怒气符号 # / ! 交替闪动，舞台红框呼吸，嘴型随喘气交替 */
    set_text_if_changed(s_pet_prop, phase_alt ? "!" : "#");
    lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(phase_alt ? COL_ERR_DATA : COL_ANGRY_MAIN), 0);

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(phase_alt ? COL_ANGRY_DIM : COL_ANGRY_MAIN), 0);

    const lv_color_t cheek_col = lv_color_hex(phase_alt ? COL_CHEEK : COL_ANGRY_CHEEK);
    lv_obj_set_style_bg_color(s_cheek_l, cheek_col, 0);
    lv_obj_set_style_bg_color(s_cheek_r, cheek_col, 0);
    set_angry_mouth(phase_alt);
}

static void start_angry_anim(void)
{
    /* 防止电阻屏连击抖动在 350ms 内反复打断起手跺脚动画 */
    if (s_is_angry && lv_tick_elaps(s_angry_started_ms) < ANGRY_RETRIGGER_MS)
        return;

    stop_fail_anim(false);
    stop_fresh_hint(false);
    stop_angry_anim(false);
    if (s_boop_timer != NULL)
    {
        lv_timer_delete(s_boop_timer);
        s_boop_timer = NULL;
    }
    s_is_booped = false;

    s_is_angry = true;
    s_angry_phase_tick = 0;
    s_angry_started_ms = lv_tick_get();
    stop_all_pet_body_anims();
    reset_pet_body_pos();

    /* 涨红云朵 + \  / 怒眉 + 犀利眯眼 + 鼓腮红晕 + 撇嘴 */
    const lv_color_t cloud_col = lv_color_hex(COL_CLOUD_ANGRY);
    lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
    lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
    lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

    set_angry_brows_visible(true);
    lv_obj_set_pos(s_eye_l, 15, 23);
    lv_obj_set_size(s_eye_l, 5, 4);
    lv_obj_set_style_radius(s_eye_l, 2, 0);
    lv_obj_set_pos(s_eye_r, 32, 23);
    lv_obj_set_size(s_eye_r, 5, 4);
    lv_obj_set_style_radius(s_eye_r, 2, 0);

    lv_obj_set_pos(s_cheek_l, 8, 28);
    lv_obj_set_size(s_cheek_l, 8, 5);
    lv_obj_set_style_radius(s_cheek_l, 3, 0);
    lv_obj_set_style_bg_color(s_cheek_l, lv_color_hex(COL_ANGRY_CHEEK), 0);
    lv_obj_set_hidden(s_cheek_l, false);

    lv_obj_set_pos(s_cheek_r, 36, 28);
    lv_obj_set_size(s_cheek_r, 8, 5);
    lv_obj_set_style_radius(s_cheek_r, 3, 0);
    lv_obj_set_style_bg_color(s_cheek_r, lv_color_hex(COL_ANGRY_CHEEK), 0);
    lv_obj_set_hidden(s_cheek_r, false);

    set_angry_mouth(false);

    set_text_if_changed(s_pet_prop, "#");
    lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(COL_ANGRY_MAIN), 0);
    start_prop_float_anim(true);

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_ANGRY_MAIN), 0);

    lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_ANGRY_BG), 0);
    lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_ANGRY_SOFT), 0);
    set_text_if_changed(s_bubble_label, "Let me breathe!");
    trigger_bubble_shake();

    lv_obj_set_style_text_color(s_delta_label, lv_color_hex(COL_ANGRY_SOFT), 0);
    set_text_if_changed(s_delta_label, "Weather is fresh!");

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_body);
    lv_anim_set_exec_cb(&a, anim_pet_angry_stomp_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 480);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_set_completed_cb(&a, angry_stomp_done_cb);
    lv_anim_start(&a);

    if (s_btn_mode == BTN_MODE_ANGRY)
        trigger_btn_shake();
    else
        set_btn_visual(BTN_MODE_ANGRY);

    s_angry_phase_timer = lv_timer_create(angry_phase_timer_cb, ANGRY_ANIM_TICK_MS, NULL);
}

/* ==========================================================================
 * 戳一戳小宠彩蛋（电阻屏点击小宠舞台触发起跳 + 眯眼笑 + 趣味对话）
 * ========================================================================== */
static void boop_jump_done_cb(lv_anim_t *a)
{
    (void)a;
    if (s_fail_anim == APP_REFRESH_ERR_NONE && !s_is_angry)
        start_pet_bob_anim(s_is_refreshing);
}

static void trigger_pet_gentle_hop(void)
{
    stop_all_pet_body_anims();
    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_body);
    lv_anim_set_exec_cb(&a, anim_pet_boop_cb);
    lv_anim_set_values(&a, 0, 7);
    lv_anim_set_duration(&a, 120);
    lv_anim_set_reverse_duration(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, boop_jump_done_cb);
    lv_anim_start(&a);
}

static void boop_restore_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    s_is_booped = false;
    s_boop_timer = NULL;

    if (s_fail_anim != APP_REFRESH_ERR_NONE || s_is_angry)
        return;

    /* 恢复正常眼睛形状并回到当前温湿度情绪台词 */
    restore_pet_normal_face();
    apply_pet_appearance(s_cur_mood, s_is_refreshing);
    trigger_bubble_pop();
}

static void pet_tap_cb(lv_event_t *e)
{
    static const char *const k_boop_lines[] = {
        "Hehe! :D",
        "Tickles~",
        "Hi there!",
        "Boop! ^ ^",
    };

    if (lv_event_get_code(e) != LV_EVENT_CLICKED)
        return;

    /* 若正在播放失败动效或生气彩蛋，轻戳小宠会安抚并提前退出 */
    if (s_fail_anim != APP_REFRESH_ERR_NONE || s_is_angry)
    {
        app_refresh_status_t status;
        stop_fail_anim(false);
        stop_angry_anim(false);
        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        app_get_refresh_status(&status);
        sync_btn_state(&status);
    }

    s_hint_bubble_active = false;
    s_is_booped = true;
    const char *msg = k_boop_lines[s_boop_msg_idx % (sizeof(k_boop_lines) / sizeof(k_boop_lines[0]))];
    ++s_boop_msg_idx;
    set_text_if_changed(s_bubble_label, msg);
    trigger_bubble_pop();

    /* 开心眯眼表情 */
    lv_obj_set_pos(s_eye_l, 15, 24);
    lv_obj_set_size(s_eye_l, 6, 3);
    lv_obj_set_style_radius(s_eye_l, 3, 0);
    lv_obj_set_pos(s_eye_r, 32, 24);
    lv_obj_set_size(s_eye_r, 6, 3);
    lv_obj_set_style_radius(s_eye_r, 3, 0);

    /* 起跳 + 弹性落回，结束后无缝切回呼吸浮动 */
    stop_all_pet_body_anims();
    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_body);
    lv_anim_set_exec_cb(&a, anim_pet_boop_cb);
    lv_anim_set_values(&a, 0, 12);
    lv_anim_set_duration(&a, 150);
    lv_anim_set_reverse_duration(&a, 300);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, boop_jump_done_cb);
    lv_anim_start(&a);

    if (s_boop_timer != NULL)
    {
        lv_timer_delete(s_boop_timer);
        s_boop_timer = NULL;
    }
    s_boop_timer = lv_timer_create(boop_restore_timer_cb, 1300, NULL);
    if (s_boop_timer != NULL)
        lv_timer_set_repeat_count(s_boop_timer, 1);
}

/* ==========================================================================
 * 底部刷新按钮状态切换（就绪 / 同步中 / 柔和确认 / 生气彩蛋 / Wi-Fi失败 / 数据失败）
 * ========================================================================== */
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
        /* 柔和薄荷绿短暂确认态，无机械倒计时，按压依然鲜活有反馈 */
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
        /* 小宠生气彩蛋态：热辣红晕胶囊 + 水平轻抖 */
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
        /* Wi-Fi 失败：珊瑚红告警胶囊 + 整键水平抖动，保留轻微按压感方便随时重试 */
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
        /* 数据获取失败：琥珀橙告警胶囊 + 三点交错告警灯 + 文字竖向顿挫回弹 */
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

/* 基于数据新鲜度的自然刷新交互：不锁死按钮，新鲜期内免打外网并由小宠分级反馈 */
static void refresh_btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED)
        return;

    const app_refresh_req_result_t res = app_request_refresh();
    if (res == APP_REFRESH_REQ_STARTED)
    {
        s_fresh_tap_count = 0;
        stop_fail_anim(false);
        stop_angry_anim(false);
        stop_fresh_hint(false);
        set_btn_visual(BTN_MODE_SYNC);
        return;
    }

    if (res == APP_REFRESH_REQ_IN_PROGRESS)
    {
        /* 同步中再次轻点：复用在途请求，小宠轻跳回应避免按钮像卡死一样无反应 */
        if (!s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
        {
            trigger_pet_gentle_hop();
            trigger_bubble_pop();
        }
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
            start_angry_anim();
        }
        else if (s_fresh_tap_count == 1U)
        {
            start_fresh_hint(LV_SYMBOL_OK "  Already Fresh", "Already fresh~", FRESH_HINT_MS);
            trigger_btn_nudge();
            if (!s_is_booped && s_fail_anim == APP_REFRESH_ERR_NONE)
                trigger_pet_gentle_hop();
        }
        else
        {
            start_fresh_hint(LV_SYMBOL_OK "  Still Fresh~", "Still fresh!", FRESH_HINT_MS);
            trigger_btn_nudge();
            if (!s_is_booped && s_fail_anim == APP_REFRESH_ERR_NONE)
                trigger_pet_gentle_hop();
        }
        return;
    }

    /* APP_REFRESH_REQ_DEBOUNCED：失败后 1s 防连点抖动保护，静默吸收。 */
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

/* ==========================================================================
 * 对外显示接口
 * ========================================================================== */
void app_display_init(void)
{
    if (s_hour_label != NULL)
        return;

    lvgl_display_init();
    ui_init();

    /* 首帧绘制完成后再点亮背光，避免上电花屏 */
    lv_refr_now(NULL);
    lcd_bl_on();
}

void app_display_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, const struct tm *clock)
{
    static const char *const k_months[] = {
        "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
    };
    static const char *const k_days[] = {
        "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT",
    };

    if (s_hour_label == NULL)
        return;

    char text[48];

    /* 1. 顶部 Wi-Fi 连接状态指示颜色 */
    const EventBits_t wifi_bits = (s_wifi_event_group != NULL) ? xEventGroupGetBits(s_wifi_event_group) : 0;
    const bool wifi_now = (wifi_bits & WIFI_CONNECTED_BIT) != 0;
    const bool wifi_fail_now = (!wifi_now) && ((wifi_bits & WIFI_FAIL_BIT) != 0);
    if (wifi_now != s_wifi_online || wifi_fail_now != s_wifi_failed)
    {
        s_wifi_online = wifi_now;
        s_wifi_failed = wifi_fail_now;
        apply_wifi_header_visual();
    }

    /* 2. 时钟、秒数、冒号呼吸与日期更新 */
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
            lv_obj_set_style_text_color(s_colon_label,
                                        lv_color_hex((clock->tm_sec & 1) ? COL_MUTED : COL_YELLOW), 0);
        }
    }

    /* 3. 室内 DHT20 读数（首次直接显示，后续变动平滑数字过渡 + 进度条弹升） */
    const bool has_in = sensor_sample_valid(indoor);
    if (has_in)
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
            lv_bar_set_value(s_indoor_bar, clamp_i32(new_t, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10), LV_ANIM_ON);
        }
        else if (new_t != s_cur_in_temp_x10 || new_h != s_cur_in_humi_x10)
        {
            s_cur_in_temp_x10 = new_t;
            s_cur_in_humi_x10 = new_h;
            start_value_anim(s_indoor_temp_label, anim_in_temp_cb, s_disp_in_temp_x10, new_t);
            start_value_anim(s_indoor_humi_label, anim_in_humi_cb, s_disp_in_humi_x10, new_h);
            lv_bar_set_value(s_indoor_bar, clamp_i32(new_t, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10), LV_ANIM_ON);
        }
    }

    /* 4. 室外网络天气读数 */
    const bool has_out = (outdoor != NULL);
    if (has_out)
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
            lv_bar_set_value(s_outdoor_bar, clamp_i32(new_t * 10, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10), LV_ANIM_ON);
        }
        else if (new_t != s_cur_out_temp || new_h != s_cur_out_humi)
        {
            s_cur_out_temp = new_t;
            s_cur_out_humi = new_h;
            start_value_anim(s_outdoor_temp_label, anim_out_temp_cb, s_disp_out_temp, new_t);
            start_value_anim(s_outdoor_humi_label, anim_out_humi_cb, s_disp_out_humi, new_h);
            lv_bar_set_value(s_outdoor_bar, clamp_i32(new_t * 10, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10), LV_ANIM_ON);
        }
    }

    /* 5. 刷新态、失败动效与小宠情绪联动 */
    app_refresh_status_t refresh_status;
    app_get_refresh_status(&refresh_status);

    const bool refreshing = refresh_status.in_progress;
    const pet_mood_t next_mood = evaluate_mood(indoor, outdoor);
    const bool refresh_changed = (refreshing != s_is_refreshing);
    const bool mood_changed = (next_mood != s_cur_mood);

    s_cur_mood = next_mood;

    if (refresh_changed)
    {
        s_is_refreshing = refreshing;
        if (refreshing)
        {
            s_fresh_tap_count = 0;
            stop_fail_anim(false);
            stop_angry_anim(false);
            stop_fresh_hint(false);
            if (!s_is_booped)
                start_pet_bob_anim(true);
            apply_pet_appearance(s_cur_mood, true);
            if (!s_is_booped)
                trigger_bubble_pop();
        }
    }

    /* 刷新未进行中时，消费最新一次刷新完成事件（区分成功确认、Wi-Fi 失败与数据获取失败） */
    bool fail_just_started = false;
    if (!refreshing && refresh_status.event_seq != s_seen_refresh_seq)
    {
        s_seen_refresh_seq = refresh_status.event_seq;

        if (refresh_status.last_err == APP_REFRESH_ERR_WIFI_FAIL ||
            refresh_status.last_err == APP_REFRESH_ERR_DATA_FAIL)
        {
            s_fresh_tap_count = 0;
            start_fail_anim(refresh_status.last_err);
            fail_just_started = true;
        }
        else
        {
            s_fresh_tap_count = 0;
            stop_fail_anim(false);
            stop_angry_anim(false);
            start_fresh_hint(LV_SYMBOL_OK "  Up to date",
                             refresh_status.last_manual ? "All updated!" : NULL,
                             SYNCED_HINT_MS);
        }
    }

    if (!refreshing && !fail_just_started && s_fail_anim == APP_REFRESH_ERR_NONE && !s_is_angry)
    {
        if (refresh_changed && !s_is_booped)
            start_pet_bob_anim(false);

        if (mood_changed || refresh_changed)
        {
            apply_pet_appearance(s_cur_mood, false);
            if (!s_is_booped && !s_hint_bubble_active)
                trigger_bubble_pop();
        }
    }

    /* 6. 室内外温差摘要（失败动效或生气彩蛋期间由对应提示接管，其余时刻显示实时温差） */
    if (s_fail_anim == APP_REFRESH_ERR_NONE && !s_is_angry)
        update_delta_label();

    /* 7. 底部按钮多态联动 */
    sync_btn_state(&refresh_status);

    lv_timer_handler();
}

/* 构建第 3 版「气象灵宠 · Bit-Companion」240×320 界面 */
void ui_init(void)
{
    /* 若被重复调用，先清理旧定时器和动画，避免悬垂指针 */
    if (s_boop_timer != NULL)
    {
        lv_timer_delete(s_boop_timer);
        s_boop_timer = NULL;
    }
    if (s_fail_phase_timer != NULL)
    {
        lv_timer_delete(s_fail_phase_timer);
        s_fail_phase_timer = NULL;
    }
    if (s_angry_phase_timer != NULL)
    {
        lv_timer_delete(s_angry_phase_timer);
        s_angry_phase_timer = NULL;
    }
    if (s_hint_timer != NULL)
    {
        lv_timer_delete(s_hint_timer);
        s_hint_timer = NULL;
    }
    lv_anim_delete_all();

    s_has_indoor_val = false;
    s_has_outdoor_val = false;
    s_cur_mood = PET_MOOD_WAIT;
    s_is_refreshing = false;
    s_is_booped = false;
    s_is_angry = false;
    s_wifi_online = false;
    s_wifi_failed = false;
    s_fail_anim = APP_REFRESH_ERR_NONE;
    s_fail_phase_tick = 0;
    s_angry_phase_tick = 0;
    s_angry_started_ms = 0;
    s_seen_refresh_seq = 0;
    s_btn_mode = BTN_MODE_UNINIT;
    s_hint_btn_active = false;
    s_hint_bubble_active = false;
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

    /* 居中 240×320 坐标画布 */
    lv_obj_t *root = make_clean_obj(screen, 0, 0, 240, 320);
    lv_obj_center(root);
    lv_obj_set_style_bg_color(root, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    /* ----------------------------------------------------------------------
     * 1. 顶部状态栏（y = 6..24）
     * ---------------------------------------------------------------------- */
    s_date_label = make_label(root, "-- -- " LV_SYMBOL_BULLET " ---", 12, 7, 114, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    s_city_wifi_label = make_label(root, "WUHAN  " LV_SYMBOL_WIFI, 126, 7, 102, f12, COL_MUTED, LV_TEXT_ALIGN_RIGHT);

    /* ----------------------------------------------------------------------
     * 2. 主舞台卡片：左侧活体云朵灵宠 + 右侧情绪气泡与大时钟（y = 28..148）
     * ---------------------------------------------------------------------- */
    lv_obj_t *stage = make_clean_obj(root, 10, 28, 220, 120);
    lv_obj_set_style_bg_color(stage, lv_color_hex(COL_STAGE), 0);
    lv_obj_set_style_bg_opa(stage, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(stage, 14, 0);
    lv_obj_set_style_border_color(stage, lv_color_hex(COL_STAGE_BORDER), 0);
    lv_obj_set_style_border_width(stage, 2, 0);

    /* 左侧可点击小宠舞台（78×100 大触控区，电阻屏轻松点按） */
    s_pet_zone = make_clean_obj(stage, 8, 8, 78, 100);
    lv_obj_set_style_bg_color(s_pet_zone, lv_color_hex(COL_PET_BOX), 0);
    lv_obj_set_style_bg_opa(s_pet_zone, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_pet_zone, 11, 0);
    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);
    lv_obj_set_style_border_width(s_pet_zone, 1, 0);
    lv_obj_set_clickable(s_pet_zone, true);
    lv_obj_add_event_cb(s_pet_zone, pet_tap_cb, LV_EVENT_CLICKED, NULL);

    /* 漂浮情绪小图标（右上角） */
    s_pet_prop = make_label(s_pet_zone, "...", 52, PET_PROP_BASE_Y, 20, f12, COL_MUTED, LV_TEXT_ALIGN_CENTER);

    /* 底部弹性投影 */
    s_pet_shadow = make_clean_obj(s_pet_zone, PET_SHADOW_CX - 17, 74, 34, 5);
    lv_obj_set_style_bg_color(s_pet_shadow, lv_color_hex(COL_SHADOW), 0);
    lv_obj_set_style_bg_opa(s_pet_shadow, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_pet_shadow, LV_RADIUS_CIRCLE, 0);

    /* 纯几何圆角拼装的云朵小宠本体容器（0 图像资产，极低局部脏区） */
    s_pet_body = make_clean_obj(s_pet_zone, PET_BODY_BASE_X, PET_BODY_BASE_Y, 52, 44);
    lv_obj_set_style_bg_opa(s_pet_body, LV_OPA_TRANSP, 0);

    s_cloud_puff1 = make_clean_obj(s_pet_body, 8, 4, 22, 22);
    lv_obj_set_style_bg_color(s_cloud_puff1, lv_color_hex(COL_CLOUD_WAIT), 0);
    lv_obj_set_style_bg_opa(s_cloud_puff1, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_cloud_puff1, LV_RADIUS_CIRCLE, 0);

    s_cloud_puff2 = make_clean_obj(s_pet_body, 22, 1, 24, 24);
    lv_obj_set_style_bg_color(s_cloud_puff2, lv_color_hex(COL_CLOUD_WAIT), 0);
    lv_obj_set_style_bg_opa(s_cloud_puff2, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_cloud_puff2, LV_RADIUS_CIRCLE, 0);

    s_cloud_base = make_clean_obj(s_pet_body, 3, 14, 46, 28);
    lv_obj_set_style_bg_color(s_cloud_base, lv_color_hex(COL_CLOUD_WAIT), 0);
    lv_obj_set_style_bg_opa(s_cloud_base, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_cloud_base, 14, 0);

    /* 小宠五官：双眼、怒眉（默认隐藏）、腮红与嘴巴 */
    s_eye_l = make_clean_obj(s_pet_body, 15, 22, 5, 7);
    lv_obj_set_style_bg_color(s_eye_l, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_eye_l, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_eye_l, 3, 0);

    s_eye_r = make_clean_obj(s_pet_body, 32, 22, 5, 7);
    lv_obj_set_style_bg_color(s_eye_r, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_eye_r, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_eye_r, 3, 0);

    /* 生气彩蛋专用像素斜眉 \  /（零旋转开销，平时隐藏） */
    s_brow_l1 = make_clean_obj(s_pet_body, 13, 18, 4, 2);
    lv_obj_set_style_bg_color(s_brow_l1, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_brow_l1, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_brow_l1, 1, 0);
    lv_obj_set_hidden(s_brow_l1, true);

    s_brow_l2 = make_clean_obj(s_pet_body, 16, 20, 5, 2);
    lv_obj_set_style_bg_color(s_brow_l2, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_brow_l2, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_brow_l2, 1, 0);
    lv_obj_set_hidden(s_brow_l2, true);

    s_brow_r1 = make_clean_obj(s_pet_body, 35, 18, 4, 2);
    lv_obj_set_style_bg_color(s_brow_r1, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_brow_r1, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_brow_r1, 1, 0);
    lv_obj_set_hidden(s_brow_r1, true);

    s_brow_r2 = make_clean_obj(s_pet_body, 31, 20, 5, 2);
    lv_obj_set_style_bg_color(s_brow_r2, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_brow_r2, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_brow_r2, 1, 0);
    lv_obj_set_hidden(s_brow_r2, true);

    s_cheek_l = make_clean_obj(s_pet_body, 9, 29, 6, 4);
    lv_obj_set_style_bg_color(s_cheek_l, lv_color_hex(COL_CHEEK), 0);
    lv_obj_set_style_bg_opa(s_cheek_l, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_cheek_l, 2, 0);

    s_cheek_r = make_clean_obj(s_pet_body, 37, 29, 6, 4);
    lv_obj_set_style_bg_color(s_cheek_r, lv_color_hex(COL_CHEEK), 0);
    lv_obj_set_style_bg_opa(s_cheek_r, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_cheek_r, 2, 0);

    s_mouth = make_clean_obj(s_pet_body, 22, 29, 8, 5);
    lv_obj_set_style_bg_opa(s_mouth, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(s_mouth, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_border_width(s_mouth, 2, 0);
    lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(s_mouth, 4, 0);

    make_label(s_pet_zone, "TAP ME", 0, 82, 76, f12, COL_DIM, LV_TEXT_ALIGN_CENTER);

    /* 右侧：情绪对话气泡 + 大号时钟 + 温差提示 */
    s_bubble_box = make_clean_obj(stage, BUBBLE_BASE_X, BUBBLE_BASE_Y, 114, 22);
    lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_BUBBLE_BG), 0);
    lv_obj_set_style_bg_opa(s_bubble_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_bubble_box, 9, 0);

    s_bubble_label = lv_label_create(s_bubble_box);
    lv_label_set_text(s_bubble_label, "Waking up...");
    lv_label_set_long_mode(s_bubble_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(s_bubble_label, 106);
    lv_obj_set_style_text_font(s_bubble_label, f12, 0);
    lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_YELLOW), 0);
    lv_obj_set_style_text_align(s_bubble_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_bubble_label);

    s_hour_label = make_label(stage, "--", 92, 43, 38, f26, COL_TEXT, LV_TEXT_ALIGN_RIGHT);
    s_colon_label = make_label(stage, ":", 130, 41, 8, f26, COL_YELLOW, LV_TEXT_ALIGN_CENTER);
    s_min_label = make_label(stage, "--", 138, 43, 38, f26, COL_TEXT, LV_TEXT_ALIGN_LEFT);
    s_sec_label = make_label(stage, ":--", 177, 55, 32, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);

    s_delta_label = make_label(stage, "Auto sync " LV_SYMBOL_BULLET " 60s", 94, 83, 116, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);

    /* ----------------------------------------------------------------------
     * 3. 双悬浮栖息温湿度卡片（y = 156..256）
     * ---------------------------------------------------------------------- */
    /* 室内卡片（左侧，薄荷绿主题） */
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
    s_indoor_unit_label = make_label(card_in, "\xC2\xB0" "C", 0, 0, 0, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    lv_obj_update_layout(s_indoor_temp_label);
    lv_obj_align_to(s_indoor_unit_label, s_indoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);

    s_indoor_humi_label = make_label(card_in, LV_SYMBOL_TINT " --.-%", 9, 59, 88, f14, COL_MINT_SOFT, LV_TEXT_ALIGN_LEFT);

    s_indoor_bar = lv_bar_create(card_in);
    lv_obj_remove_style_all(s_indoor_bar);
    lv_obj_set_pos(s_indoor_bar, 9, 82);
    lv_obj_set_size(s_indoor_bar, 84, 6);
    lv_bar_set_range(s_indoor_bar, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10);
    lv_bar_set_value(s_indoor_bar, BAR_TEMP_MIN_X10, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_indoor_bar, lv_color_hex(COL_BAR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_indoor_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_indoor_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_indoor_bar, lv_color_hex(COL_MINT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_indoor_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_indoor_bar, 3, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(s_indoor_bar, 550, LV_PART_MAIN);

    /* 室外卡片（右侧，天空蓝主题） */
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
    s_outdoor_unit_label = make_label(s_card_out, "\xC2\xB0" "C", 0, 0, 0, f12, COL_MUTED, LV_TEXT_ALIGN_LEFT);
    lv_obj_update_layout(s_outdoor_temp_label);
    lv_obj_align_to(s_outdoor_unit_label, s_outdoor_temp_label, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -4);

    s_outdoor_humi_label = make_label(s_card_out, LV_SYMBOL_TINT " --%", 9, 59, 88, f14, COL_SKY_SOFT, LV_TEXT_ALIGN_LEFT);

    s_outdoor_bar = lv_bar_create(s_card_out);
    lv_obj_remove_style_all(s_outdoor_bar);
    lv_obj_set_pos(s_outdoor_bar, 9, 82);
    lv_obj_set_size(s_outdoor_bar, 84, 6);
    lv_bar_set_range(s_outdoor_bar, BAR_TEMP_MIN_X10, BAR_TEMP_MAX_X10);
    lv_bar_set_value(s_outdoor_bar, BAR_TEMP_MIN_X10, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_outdoor_bar, lv_color_hex(COL_BAR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_outdoor_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_outdoor_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_outdoor_bar, lv_color_hex(COL_SKY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_outdoor_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_outdoor_bar, 3, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(s_outdoor_bar, 550, LV_PART_MAIN);

    /* ----------------------------------------------------------------------
     * 4. 底部奶油黄胶囊刷新按钮（y = 264..310）
     * ---------------------------------------------------------------------- */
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
    apply_pet_appearance(PET_MOOD_WAIT, false);

    /* 启动常驻低开销局部微动效 */
    start_pet_bob_anim(false);
    start_pet_blink_anim();
    start_prop_float_anim(false);
}
