#include "display/app_display.h"
#include "display/lcd_dev.h"
#include "display/lvgl_display.h"
#include "lvgl.h"
#include "app_main.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *s_time_label;
static lv_obj_t *s_indoor_temp_label;
static lv_obj_t *s_indoor_humi_label;
static lv_obj_t *s_outdoor_temp_label;
static lv_obj_t *s_outdoor_humi_label;
static lv_obj_t *s_status_label;

/* 内容不变时不更新，减少格式设置和重绘。 */
static void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

void app_display_init(void)
{
    if (s_time_label != NULL)   return;

    lvgl_display_init();
    ui_init();

    /* 首帧上屏后点亮背光。 */
    lv_refr_now(NULL);
    lcd_bl_on();
}

void app_display_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, const struct tm *clock)
{
    if (s_time_label == NULL)
        return;

    char text[96];

    if (clock != NULL)
    {
        snprintf(text, sizeof(text), "%02d:%02d", clock->tm_hour, clock->tm_min);
        set_text_if_changed(s_time_label, text);
    }

    if (sensor_sample_valid(indoor))
    {
        const long temp = (long)indoor->temp_c_x10;
        const long magnitude = temp < 0 ? -temp : temp;
        const unsigned long humi = (unsigned long)indoor->humi_rh_x10;

        /* 整数格式化保留一位小数，也正确处理 -0.5 C。 */
        snprintf(text, sizeof(text), "%s%ld.%ld",
                 temp < 0 ? "-" : "", magnitude / 10, magnitude % 10);
        set_text_if_changed(s_indoor_temp_label, text);
        snprintf(text, sizeof(text), "%lu.%lu", humi / 10, humi % 10);
        set_text_if_changed(s_indoor_humi_label, text);
    }

    if (outdoor != NULL)
    {
        snprintf(text, sizeof(text), "%d", outdoor->temp_c);
        set_text_if_changed(s_outdoor_temp_label, text);
        snprintf(text, sizeof(text), "%u", (unsigned int)outdoor->humi_rh);
        set_text_if_changed(s_outdoor_humi_label, text);
    }

    if (app_refresh_in_progress())
        set_text_if_changed(s_status_label, "Refreshing...");
    else if (sensor_sample_valid(indoor) || outdoor != NULL)
        set_text_if_changed(s_status_label, "Live readings - Auto update");
    else
        set_text_if_changed(s_status_label, "Waiting for data");

    lv_timer_handler();
}


/*
 * 创建统一样式的文本标签，返回对象指针以便后续更新内容。
 * parent 为父容器；x、y 为相对父容器内容区的像素坐标；width 为标签宽度。
 * font、color、align 分别指定字体、文字颜色和标签内部的文字对齐方式。
 */
static lv_obj_t* precision_label(lv_obj_t* parent, const char* text, int x, int y, int width, const lv_font_t* font, lv_color_t color, lv_text_align_t align)
{
    /* 标签归父容器管理；超出宽度的文字直接裁剪，不滚动显示。 */
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);
    /* 样式选择器 0 表示主部件的默认状态。 */
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

/* 采集由独立任务定时执行，按钮仅提示自动刷新方式。 */
static void precision_refresh_cb(lv_event_t *e)
{
    static bool ignore_press;
    const lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_PRESSED)
        ignore_press = app_refresh_in_progress();
    else if (code == LV_EVENT_CLICKED && !ignore_press)
        app_request_refresh();
}

/* 构建新版温湿度界面，时间及读数由 app_display_poll() 更新。 */
void ui_init(void)
{
    /* 界面配色：背景、正文、次要文字、分隔线和按钮背景。 */
    const lv_color_t bg = lv_color_hex(0xF9FAFB);
    const lv_color_t ink = lv_color_hex(0x252A30);
    const lv_color_t muted = lv_color_hex(0x59616B);
    const lv_color_t line = lv_color_hex(0xD8DCE1);
    const lv_color_t dark = lv_color_hex(0x343B45);

    /* 小字用于状态和说明，标题与读数使用较大字号。 */
    const lv_font_t* small = &lv_font_montserrat_12;
    const lv_font_t* title = &lv_font_montserrat_16;
    const lv_font_t* value = &lv_font_montserrat_26;

    /* 在当前活动屏幕上重建界面。 */
    lv_obj_t* screen = lv_screen_active();

    /* 清除原界面和主题布局，使用固定像素坐标 */
    lv_obj_clean(screen); /* 删除屏幕上已有的所有子对象。 */
    lv_obj_remove_style_all(screen);
    lv_obj_set_style_bg_color(screen, bg, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0); /* 背景完全不透明。 */
    lv_obj_set_scrollable(screen, false);

    /* 以居中的 240×320 容器作为坐标基准，所有控件均放置在其内部。 */
    lv_obj_t* root = lv_obj_create(screen);
    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, 240, 320);
    lv_obj_center(root);
    lv_obj_set_style_bg_color(root, bg, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(root, false);

    /* 水平分隔线：顶部、表头、两行数据、底部 */
    const int line_y[] = {26, 107, 172, 236, 295};

    for (unsigned int i = 0; i < sizeof(line_y) / sizeof(line_y[0]); i++)
    {
        lv_obj_t* separator = lv_obj_create(root);
        lv_obj_remove_style_all(separator);

        /* 首尾分隔线贯穿容器，其余左右留白 12 像素；表头下方线加粗加深。 */
        bool full_width = (i == 0 || i == 4);
        lv_obj_set_pos(separator, full_width ? 0 : 12, line_y[i]);
        lv_obj_set_size(separator, full_width ? 240 : 216, i == 1 ? 2 : 1);
        lv_obj_set_style_bg_color(separator, i == 1 ? ink : line, 0);
        lv_obj_set_style_bg_opa(separator, LV_OPA_COVER, 0);
        lv_obj_set_scrollable(separator, false);
    }

    /* 顶部状态栏：时间左，Wi-Fi、电量右 */
    s_time_label = precision_label(root, "--:--", 12, 6, 60, small, ink, LV_TEXT_ALIGN_LEFT);
    lv_obj_t* label_wifi = precision_label(root, LV_SYMBOL_WIFI, 151, 6, 18, small, ink, LV_TEXT_ALIGN_CENTER);
    lv_obj_t* label_battery = precision_label(root, "--% " LV_SYMBOL_BATTERY_3, 174, 6, 54, small, ink, LV_TEXT_ALIGN_RIGHT);

    /* 标题与更新时间 */
    precision_label(root, "Climate monitor", 12, 39, 216, title, ink, LV_TEXT_ALIGN_LEFT);

    s_status_label = precision_label(root, "Waiting for data", 12, 62, 216, small, muted, LV_TEXT_ALIGN_LEFT);

    /* 表头：数值单位在此统一标注；\xC2\xB0 是度数符号的 UTF-8 编码。 */
    precision_label(root,"Temp \xC2\xB0 C",68, 88, 80, small, muted, LV_TEXT_ALIGN_RIGHT);
    precision_label(root, "RH %", 156, 88, 72, small, muted, LV_TEXT_ALIGN_RIGHT);

    /* 室内数据行：名称居左，温度和相对湿度分别在各自列内右对齐。 */
    precision_label(root, "Indoor", 12, 133, 54, small, ink, LV_TEXT_ALIGN_LEFT);
    s_indoor_temp_label = precision_label(root, "--.-", 68, 125, 80, value, ink, LV_TEXT_ALIGN_RIGHT);
    s_indoor_humi_label = precision_label(root, "--.-", 156, 125, 72, value, ink, LV_TEXT_ALIGN_RIGHT);

    /* 室外数据行：沿用室内数据行的列宽与对齐方式。 */
    precision_label(root, "Outdoor", 12, 197, 54, small, ink, LV_TEXT_ALIGN_LEFT);
    s_outdoor_temp_label = precision_label(root, "--", 68, 189, 80, value, ink, LV_TEXT_ALIGN_RIGHT);
    s_outdoor_humi_label = precision_label(root, "--", 156, 189, 72, value, ink, LV_TEXT_ALIGN_RIGHT);

    /* 刷新按钮：清除主题样式后，自行设置位置、尺寸、圆角及背景色。 */
    lv_obj_t* btn_refresh = lv_button_create(root);
    lv_obj_remove_style_all(btn_refresh);
    lv_obj_set_pos(btn_refresh, 12, 253);
    lv_obj_set_size(btn_refresh, 216, 32);
    lv_obj_set_style_radius(btn_refresh, 2, 0);
    lv_obj_set_style_bg_color(btn_refresh, dark, 0);
    lv_obj_set_style_bg_opa(btn_refresh, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn_refresh, lv_color_hex(0xB9DBFF), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(btn_refresh, lv_color_white(), LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(btn_refresh, lv_color_hex(0x142C4A), LV_STATE_PRESSED);
    lv_obj_set_scrollable(btn_refresh, false);
    /* 仅处理点击事件，并将状态标签作为用户数据交给回调。 */
    lv_obj_add_event_cb(btn_refresh, precision_refresh_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn_refresh, precision_refresh_cb, LV_EVENT_PRESSED, NULL);

    /* 将刷新图标和文字合并为一个标签，并在按钮中居中。 */
    lv_obj_t* refresh_text = lv_label_create(btn_refresh);
    lv_label_set_text(refresh_text, LV_SYMBOL_REFRESH "  Refresh");
    lv_obj_set_style_text_font(refresh_text, small, 0);
    lv_obj_center(refresh_text);

    // /* 底部页面指示：仅作静态展示，当前没有绑定页面切换行为。 */
    // precision_label(root, "Climate", 48, 301, 52, small, muted, LV_TEXT_ALIGN_LEFT);

    // /* 第一页指示为深色长圆点，其他两页为浅色小圆点。 */
    // for (int i = 0; i < 3; i++)
    // {
    //     lv_obj_t* dot = lv_obj_create(root);
    //     lv_obj_remove_style_all(dot);
    //     lv_obj_set_pos(dot, 108 + i * 14, 306);
    //     lv_obj_set_size(dot, i == 0 ? 12 : 4, 4);
    //     lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    //     lv_obj_set_style_bg_color(dot, i == 0 ? ink : line, 0);
    //     lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    //     lv_obj_set_scrollable(dot, false);
    // }

    // precision_label(root, "1 / 3", 154, 301, 38, small, muted, LV_TEXT_ALIGN_RIGHT);

    /* Wi-Fi 和电量尚未接入状态更新。 */
    (void)label_wifi;
    (void)label_battery;
}
