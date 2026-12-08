#ifndef APP_DISPLAY_PET_H
#define APP_DISPLAY_PET_H

#include "app_main.h"
#include "lvgl.h"
#include "net/app_net.h"
#include "sensor/sensor.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    void (*on_sync_btn)(void);
    void (*on_stop_hint)(void);
    void (*on_fail_ui)(app_refresh_err_t err, uint8_t tick); /* APP_REFRESH_ERR_NONE 表示恢复正常 */
    void (*on_angry_ui)(bool active);
} display_pet_hooks_t;

void display_pet_init(lv_obj_t *stage, const display_pet_hooks_t *hooks);
void display_pet_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, bool refreshing, bool fail_just_started);

void display_pet_start_fail(app_refresh_err_t err);
void display_pet_stop_fail(bool restore_normal);
void display_pet_start_angry(void);
void display_pet_stop_angry(bool restore_normal);

void display_pet_gentle_hop(bool pop_bubble);
void display_pet_set_hint_bubble(const char *text);
void display_pet_clear_hint_bubble(bool restore_normal);

bool display_pet_is_angry(void);
app_refresh_err_t display_pet_fail_state(void);

#endif
