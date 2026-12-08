#ifndef APP_DISPLAY_THEME_H
#define APP_DISPLAY_THEME_H

#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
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

/* 湿度进度条映射量程（单位：0.1 %RH，对应 0.0% ~ 100.0%） */
#define BAR_HUMI_MIN_X10   (0)
#define BAR_HUMI_MAX_X10   (1000)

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

/* ==========================================================================
 * 通用工具与基础动画曲线
 * ========================================================================== */
static inline void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

static inline lv_obj_t *make_clean_obj(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static inline lv_obj_t *make_label(lv_obj_t *parent, const char *text, int32_t x, int32_t y, int32_t w,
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

static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline void anim_obj_y_cb(void *var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}

/* 3 轮衰减水平抖动曲线（0..100 进度，首尾严格归零避免坐标漂移） */
static inline int32_t sample_damped_shake(int32_t progress, int32_t amp)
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
static inline int32_t sample_recoil_bounce(int32_t progress, int32_t peak)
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

#endif
