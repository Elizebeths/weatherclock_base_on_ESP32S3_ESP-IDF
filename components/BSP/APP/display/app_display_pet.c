#include "display/app_display_pet.h"
#include "display/app_display_theme.h"

typedef enum
{
    PET_MOOD_WAIT = 0,
    PET_MOOD_COZY,
    PET_MOOD_HOT,
    PET_MOOD_COLD,
    PET_MOOD_HUMID,
} pet_mood_t;

static display_pet_hooks_t s_hooks;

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

static lv_timer_t *s_boop_timer;
static lv_timer_t *s_fail_phase_timer;
static lv_timer_t *s_angry_phase_timer;

static pet_mood_t s_cur_mood = PET_MOOD_WAIT;
static bool s_is_refreshing;
static bool s_is_booped;
static bool s_is_angry;
static bool s_hint_bubble_active;
static app_refresh_err_t s_fail_anim = APP_REFRESH_ERR_NONE;
static uint8_t s_fail_phase_tick;
static uint8_t s_angry_phase_tick;
static uint32_t s_angry_started_ms;
static uint8_t s_boop_msg_idx;

/* ==========================================================================
 * 小宠与气泡动画回调
 * ========================================================================== */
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

static void anim_pet_boop_cb(void *var, int32_t lift_px)
{
    (void)var;
    const int32_t shadow_w = clamp_i32(34 - lift_px, 18, 36);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y - lift_px);
    lv_obj_set_width(s_pet_shadow, shadow_w);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - shadow_w / 2);
}

static void anim_pet_wifi_shake_cb(void *var, int32_t progress)
{
    (void)var;
    const int32_t dx = sample_damped_shake(progress, 7);
    lv_obj_set_x(s_pet_body, PET_BODY_BASE_X + dx);
    lv_obj_set_y(s_pet_body, PET_BODY_BASE_Y + 1);
    lv_obj_set_width(s_pet_shadow, 36);
    lv_obj_set_x(s_pet_shadow, PET_SHADOW_CX - 18 + dx / 2);
}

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

static void anim_bubble_shake_cb(void *var, int32_t progress)
{
    (void)var;
    lv_obj_set_x(s_bubble_box, BUBBLE_BASE_X + sample_damped_shake(progress, 4));
}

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
    lv_anim_set_values(&a, urgent ? (PET_PROP_BASE_Y - 2) : PET_PROP_BASE_Y, PET_PROP_BASE_Y + 4);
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
    case PET_MOOD_COZY:
        return "Cozy & nice!";
    case PET_MOOD_HOT:
        return "Toasty out!";
    case PET_MOOD_COLD:
        return "Air is chilly~";
    case PET_MOOD_HUMID:
        return "So muggy...";
    case PET_MOOD_WAIT:
    default:
        return "Waking up...";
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
        lv_obj_set_pos(s_eye_l, 14, 21);
        lv_obj_set_size(s_eye_l, 7, 7);
        lv_obj_set_style_radius(s_eye_l, LV_RADIUS_CIRCLE, 0);

        lv_obj_set_pos(s_eye_r, 32, 24);
        lv_obj_set_size(s_eye_r, 6, 3);
        lv_obj_set_style_radius(s_eye_r, 2, 0);
    }
    else
    {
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

void display_pet_stop_fail(bool restore_normal)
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

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);

    restore_pet_normal_face();
    start_prop_float_anim(false);
    s_hooks.on_fail_ui(APP_REFRESH_ERR_NONE, 0);

    if (restore_normal)
    {
        s_hooks.on_sync_btn();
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
        display_pet_stop_fail(true);
        return;
    }

    const bool phase_alt = (s_fail_phase_tick & 1U) != 0U;

    if (s_fail_anim == APP_REFRESH_ERR_WIFI_FAIL)
    {
        set_text_if_changed(s_pet_prop, phase_alt ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);
        lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(phase_alt ? COL_ERR_WIFI_DIM : COL_ERR_WIFI), 0);
    }
    else if (s_fail_anim == APP_REFRESH_ERR_DATA_FAIL)
    {
        if ((s_fail_phase_tick & 1U) == 0U)
            set_data_fail_eyes(((s_fail_phase_tick >> 1U) & 1U) != 0U);
    }

    s_hooks.on_fail_ui(s_fail_anim, s_fail_phase_tick);
}

void display_pet_start_fail(app_refresh_err_t err)
{
    if (err != APP_REFRESH_ERR_WIFI_FAIL && err != APP_REFRESH_ERR_DATA_FAIL)
        return;

    display_pet_stop_fail(false);
    display_pet_stop_angry(false);
    s_hooks.on_stop_hint();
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
        const lv_color_t cloud_col = lv_color_hex(COL_CLOUD_WIFI_FAIL);
        lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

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
        lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_ERR_WIFI_BG), 0);
        lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_ERR_WIFI_SOFT), 0);
        set_text_if_changed(s_bubble_label, "Wi-Fi failed!");
        trigger_bubble_shake();

        s_hooks.on_fail_ui(APP_REFRESH_ERR_WIFI_FAIL, 0);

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
        const lv_color_t cloud_col = lv_color_hex(COL_CLOUD_DATA_FAIL);
        lv_obj_set_style_bg_color(s_cloud_puff1, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_puff2, cloud_col, 0);
        lv_obj_set_style_bg_color(s_cloud_base, cloud_col, 0);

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
        lv_obj_set_style_bg_color(s_bubble_box, lv_color_hex(COL_ERR_DATA_BG), 0);
        lv_obj_set_style_text_color(s_bubble_label, lv_color_hex(COL_ERR_DATA_SOFT), 0);
        set_text_if_changed(s_bubble_label, "Fetch failed!");
        trigger_bubble_pop();

        s_hooks.on_fail_ui(APP_REFRESH_ERR_DATA_FAIL, 0);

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
 * 小宠生气彩蛋（"Let me breathe!"）
 * ========================================================================== */
static void set_angry_mouth(bool exhaling)
{
    if (exhaling)
    {
        lv_obj_set_pos(s_mouth, 23, 30);
        lv_obj_set_size(s_mouth, 6, 6);
        lv_obj_set_style_radius(s_mouth, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_side(s_mouth, LV_BORDER_SIDE_FULL, 0);
    }
    else
    {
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

void display_pet_stop_angry(bool restore_normal)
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

    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);

    restore_pet_normal_face();
    start_prop_float_anim(false);
    s_hooks.on_angry_ui(false);

    if (restore_normal)
    {
        s_hooks.on_sync_btn();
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
        display_pet_stop_angry(true);
        return;
    }

    const bool phase_alt = (s_angry_phase_tick & 1U) != 0U;

    set_text_if_changed(s_pet_prop, phase_alt ? "!" : "#");
    lv_obj_set_style_text_color(s_pet_prop, lv_color_hex(phase_alt ? COL_ERR_DATA : COL_ANGRY_MAIN), 0);
    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(phase_alt ? COL_ANGRY_DIM : COL_ANGRY_MAIN), 0);

    const lv_color_t cheek_col = lv_color_hex(phase_alt ? COL_CHEEK : COL_ANGRY_CHEEK);
    lv_obj_set_style_bg_color(s_cheek_l, cheek_col, 0);
    lv_obj_set_style_bg_color(s_cheek_r, cheek_col, 0);
    set_angry_mouth(phase_alt);
}

void display_pet_start_angry(void)
{
    if (s_is_angry && lv_tick_elaps(s_angry_started_ms) < ANGRY_RETRIGGER_MS)
        return;

    display_pet_stop_fail(false);
    s_hooks.on_stop_hint();
    display_pet_stop_angry(false);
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

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_pet_body);
    lv_anim_set_exec_cb(&a, anim_pet_angry_stomp_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 480);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_set_completed_cb(&a, angry_stomp_done_cb);
    lv_anim_start(&a);

    s_hooks.on_angry_ui(true);
    s_angry_phase_timer = lv_timer_create(angry_phase_timer_cb, ANGRY_ANIM_TICK_MS, NULL);
}

/* ==========================================================================
 * 戳一戳小宠彩蛋
 * ========================================================================== */
static void boop_jump_done_cb(lv_anim_t *a)
{
    (void)a;
    if (s_fail_anim == APP_REFRESH_ERR_NONE && !s_is_angry)
        start_pet_bob_anim(s_is_refreshing);
}

void display_pet_gentle_hop(bool pop_bubble)
{
    if (s_is_booped || s_is_angry || s_fail_anim != APP_REFRESH_ERR_NONE)
        return;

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

    if (pop_bubble)
        trigger_bubble_pop();
}

static void boop_restore_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    s_is_booped = false;
    s_boop_timer = NULL;

    if (s_fail_anim != APP_REFRESH_ERR_NONE || s_is_angry)
        return;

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

    if (s_fail_anim != APP_REFRESH_ERR_NONE || s_is_angry)
    {
        display_pet_stop_fail(false);
        display_pet_stop_angry(false);
        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        s_hooks.on_sync_btn();
    }

    s_hint_bubble_active = false;
    s_is_booped = true;
    const char *msg = k_boop_lines[s_boop_msg_idx % (sizeof(k_boop_lines) / sizeof(k_boop_lines[0]))];
    ++s_boop_msg_idx;
    set_text_if_changed(s_bubble_label, msg);
    trigger_bubble_pop();

    lv_obj_set_pos(s_eye_l, 15, 24);
    lv_obj_set_size(s_eye_l, 6, 3);
    lv_obj_set_style_radius(s_eye_l, 3, 0);
    lv_obj_set_pos(s_eye_r, 32, 24);
    lv_obj_set_size(s_eye_r, 6, 3);
    lv_obj_set_style_radius(s_eye_r, 3, 0);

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
 * 对外接口
 * ========================================================================== */
void display_pet_set_hint_bubble(const char *text)
{
    if (text != NULL && !s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
    {
        s_hint_bubble_active = true;
        set_text_if_changed(s_bubble_label, text);
        trigger_bubble_pop();
    }
    else
    {
        s_hint_bubble_active = false;
    }
}

void display_pet_clear_hint_bubble(bool restore_normal)
{
    const bool had_bubble = s_hint_bubble_active;
    s_hint_bubble_active = false;

    if (restore_normal && had_bubble && !s_is_booped && !s_is_angry && s_fail_anim == APP_REFRESH_ERR_NONE)
    {
        apply_pet_appearance(s_cur_mood, s_is_refreshing);
        trigger_bubble_pop();
    }
}

bool display_pet_is_angry(void) { return s_is_angry; }

app_refresh_err_t display_pet_fail_state(void) { return s_fail_anim; }

void display_pet_poll(const sensor_sample_t *indoor, const app_net_sample_t *outdoor, bool refreshing, bool fail_just_started)
{
    const pet_mood_t next_mood = evaluate_mood(indoor, outdoor);
    const bool refresh_changed = (refreshing != s_is_refreshing);
    const bool mood_changed = (next_mood != s_cur_mood);

    s_cur_mood = next_mood;

    if (refresh_changed)
    {
        s_is_refreshing = refreshing;
        if (refreshing)
        {
            display_pet_stop_fail(false);
            display_pet_stop_angry(false);
            s_hooks.on_stop_hint();
            if (!s_is_booped)
                start_pet_bob_anim(true);
            apply_pet_appearance(s_cur_mood, true);
            if (!s_is_booped)
                trigger_bubble_pop();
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
}

void display_pet_init(lv_obj_t *stage, const display_pet_hooks_t *hooks)
{
    s_hooks = *hooks;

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

    s_cur_mood = PET_MOOD_WAIT;
    s_is_refreshing = false;
    s_is_booped = false;
    s_is_angry = false;
    s_hint_bubble_active = false;
    s_fail_anim = APP_REFRESH_ERR_NONE;
    s_fail_phase_tick = 0;
    s_angry_phase_tick = 0;
    s_angry_started_ms = 0;

    const lv_font_t *f12 = &lv_font_montserrat_12;

    s_pet_zone = make_clean_obj(stage, 8, 8, 78, 100);
    lv_obj_set_style_bg_color(s_pet_zone, lv_color_hex(COL_PET_BOX), 0);
    lv_obj_set_style_bg_opa(s_pet_zone, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_pet_zone, 11, 0);
    lv_obj_set_style_border_color(s_pet_zone, lv_color_hex(COL_PET_BORDER), 0);
    lv_obj_set_style_border_width(s_pet_zone, 1, 0);
    lv_obj_set_clickable(s_pet_zone, true);
    lv_obj_add_event_cb(s_pet_zone, pet_tap_cb, LV_EVENT_CLICKED, NULL);

    s_pet_prop = make_label(s_pet_zone, "...", 52, PET_PROP_BASE_Y, 20, f12, COL_MUTED, LV_TEXT_ALIGN_CENTER);

    s_pet_shadow = make_clean_obj(s_pet_zone, PET_SHADOW_CX - 17, 74, 34, 5);
    lv_obj_set_style_bg_color(s_pet_shadow, lv_color_hex(COL_SHADOW), 0);
    lv_obj_set_style_bg_opa(s_pet_shadow, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_pet_shadow, LV_RADIUS_CIRCLE, 0);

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

    s_eye_l = make_clean_obj(s_pet_body, 15, 22, 5, 7);
    lv_obj_set_style_bg_color(s_eye_l, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_eye_l, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_eye_l, 3, 0);

    s_eye_r = make_clean_obj(s_pet_body, 32, 22, 5, 7);
    lv_obj_set_style_bg_color(s_eye_r, lv_color_hex(COL_FACE_INK), 0);
    lv_obj_set_style_bg_opa(s_eye_r, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_eye_r, 3, 0);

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

    apply_pet_appearance(PET_MOOD_WAIT, false);
    start_pet_bob_anim(false);
    start_pet_blink_anim();
    start_prop_float_anim(false);
}
