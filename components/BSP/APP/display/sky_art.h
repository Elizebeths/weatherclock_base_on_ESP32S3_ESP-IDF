#ifndef SKY_ART_H
#define SKY_ART_H

#include <stdbool.h>
#include "lvgl.h"
#include "app_display_theme.h"

/* 在表盘的 LV_EVENT_DRAW_MAIN 中调用。bounds 是 240×320 表盘的绝对坐标。
 * 直接写当前 RGB565 条带，由 LVGL 继续绘制其上的文字、云朵与按钮图标。 */
void sky_art_draw(lv_layer_t *layer, const lv_area_t *bounds, clock_theme_t theme, bool night);

#endif
