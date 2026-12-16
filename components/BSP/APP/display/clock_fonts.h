#ifndef CLOCK_FONTS_H
#define CLOCK_FONTS_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 4 bpp。时钟和温度的数字均为等宽，避免读数刷新时左右跳动。 */
LV_FONT_DECLARE(clock_font_time)  /* 行高 54，数字及占位符宽 35 */
LV_FONT_DECLARE(clock_font_temp)  /* 行高 30，数字宽 17 */
LV_FONT_DECLARE(clock_font_ui)    /* 行高 16，中文宽 13，数字宽 8 */

#define clock_font_small   clock_font_ui
#define clock_font_seconds clock_font_ui

#ifdef __cplusplus
}
#endif

#endif
