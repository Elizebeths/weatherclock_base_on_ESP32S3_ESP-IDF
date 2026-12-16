#ifndef APP_DISPLAY_PET_H
#define APP_DISPLAY_PET_H

#include "app_display_theme.h"
#include "lvgl.h"
#include <stdbool.h>

/* 仅在 UI 任务调用。表盘处理点击含义，云朵负责显示与局部动画。 */
void display_pet_init(lv_obj_t *parent, void (*on_tap)(void));
void display_pet_set(clock_theme_t theme, bool night);
void display_pet_react(bool angry);

#endif
