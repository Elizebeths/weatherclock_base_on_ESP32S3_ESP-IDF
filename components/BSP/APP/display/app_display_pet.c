#include "app_display_pet.h"
#include "pet_art.h"

#define PET_X 67
#define PET_Y 93
#define PET_W 106
#define PET_H 67

typedef enum
{
    IDLE,
    HAPPY,
    ANGRY,
    SHAKE,
    STARTLED,
} reaction_t;

/* 坐标以 HTML 的 106 × 67 云朵视图为原点。整数偏移不需要分配旋转图层。 */
typedef struct
{
    int8_t drift;
    int8_t x, y;
    int8_t heart_y;
    lv_opa_t heart_opa;
    bool blink;
} pose_t;

static lv_obj_t *s_pet;
static lv_timer_t *s_timer;
static void (*s_on_tap)(void);
static clock_theme_t s_theme;
static bool s_night;
static reaction_t s_reaction;
static uint32_t s_started;
static pose_t s_pose;

/* 遮罩在 Flash 常驻。只为当前条带中可见的部件提交绘制任务。 */
static void paint(lv_layer_t *layer, const pet_mask_t *mask, int x, int y, uint32_t color, lv_opa_t opacity)
{
    x += mask->x;
    y += mask->y;
    const lv_area_t dest = {x, y, x + mask->image.header.w - 1, y + mask->image.header.h - 1};
    const lv_area_t *strip = &layer->buf_area;
    if (opacity == 0 || dest.x1 > strip->x2 || dest.x2 < strip->x1 ||
        dest.y1 > strip->y2 || dest.y2 < strip->y1)
        return;

    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = &mask->image;
    dsc.recolor = lv_color_hex(color);
    dsc.opa = opacity;
    lv_draw_image(layer, &dsc, &dest);
}

static void draw_pet(lv_layer_t *layer)
{
    lv_area_t bounds;
    lv_obj_get_coords(s_pet, &bounds);
    const int x = bounds.x1;
    const int y = bounds.y1 + s_pose.drift;
    const bool happy = s_reaction == HAPPY;
    const bool angry = s_reaction == ANGRY;
    const bool offline = !happy && !angry && s_theme == CLOCK_OFFLINE;

    if (happy || (!angry && (s_theme == CLOCK_MILD || s_theme == CLOCK_HOT)))
    {
        if (s_night)
        {
            paint(layer, &pet_moon, x, y, 0xffe996, LV_OPA_COVER);
        }
        else
        {
            paint(layer, &pet_sun, x, y, 0xffa51c, LV_OPA_COVER);
            paint(layer, &pet_shine, x, y, 0xfff797, LV_OPA_COVER);
        }
        if (!happy && s_theme == CLOCK_MILD)
        {
            paint(layer, &pet_spark1, x, y, CLOCK_TEXT, LV_OPA_COVER);
            paint(layer, &pet_spark2, x, y, CLOCK_TEXT, LV_OPA_COVER);
            paint(layer, &pet_spark3, x, y, CLOCK_TEXT, LV_OPA_COVER);
        }
    }

    const int px = x + s_pose.x;
    const int py = y + s_pose.y;
    const uint32_t white = angry ? 0xffdfce : (offline ? 0xd9d9d9 : CLOCK_TEXT);
    const uint32_t blue = angry ? 0xff9b9f : (offline ? 0x98b4d6 : 0xb3d4fa);
    paint(layer, &pet_shadow, px, py, 0x164384, LV_OPA_COVER);
    paint(layer, &pet_body, px, py, white, LV_OPA_COVER);
    paint(layer, &pet_shade, px, py, blue, LV_OPA_COVER);
    paint(layer, &pet_cheek, px, py, 0xff8494, LV_OPA_COVER);
    paint(layer, &pet_cheek, px + 38, py, 0xff8494, LV_OPA_COVER);

    const uint32_t ink = 0x1d354e;
    if (happy)
    {
        paint(layer, &pet_joy, px, py, ink, LV_OPA_COVER);
        paint(layer, &pet_tongue, px, py, 0xd86b7b, LV_OPA_COVER);
        paint(layer, &pet_heart, x, y + s_pose.heart_y, 0xff5478, s_pose.heart_opa);
    }
    else if (angry)
    {
        paint(layer, &pet_frown, px, py, ink, LV_OPA_COVER);
    }
    else
    {
        switch (s_theme)
        {
        case CLOCK_HOT:
            paint(layer, &pet_heat, px, py, ink, LV_OPA_COVER);
            paint(layer, &pet_heat1, px, py, 0x3db9ff, LV_OPA_COVER);
            break;
        case CLOCK_HUMID:
            paint(layer, &pet_drips, px, py, ink, LV_OPA_COVER);
            paint(layer, &pet_drips1, px, py, 0x44cefc, LV_OPA_COVER);
            paint(layer, &pet_drips2, px, py, 0xa2ebff, LV_OPA_COVER);
            break;
        case CLOCK_COLD:
            paint(layer, &pet_chill, px, py, ink, LV_OPA_COVER);
            paint(layer, &pet_chill1, px, py, CLOCK_TEXT, LV_OPA_COVER);
            break;
        case CLOCK_OFFLINE:
            paint(layer, &pet_sad, px, py, ink, LV_OPA_COVER);
            break;
        case CLOCK_WAIT:
            paint(layer, &pet_wait, px, py, ink, LV_OPA_COVER);
            break;
        case CLOCK_FAILED:
            paint(layer, &pet_surprise, px, py, ink, LV_OPA_COVER);
            break;
        case CLOCK_MILD:
            paint(layer, s_pose.blink ? &pet_blink : &pet_smile, px, py, ink, LV_OPA_COVER);
            break;
        }
    }
}

static void start_reaction(reaction_t reaction)
{
    s_started = lv_tick_get();
    s_reaction = reaction;
    s_pose = (pose_t){0};
    if (s_timer != NULL)
    {
        lv_timer_set_period(s_timer, reaction == IDLE ? 80 : 40);
        lv_timer_reset(s_timer);
    }
    lv_obj_invalidate(s_pet);
}

/* 固定时间轴，渲染繁忙时跳过中间姿势，避免动作被拉长。 */
static void animate(lv_timer_t *timer)
{
    (void)timer;
    const uint32_t t = lv_tick_elaps(s_started);
    pose_t next = {0};
    switch (s_reaction)
    {
    case HAPPY:
    case STARTLED:
    {
        if (t >= 1000)
        {
            start_reaction(IDLE);
            return;
        }
        static const int8_t bounce[] = {0, 1, 2, 0, -3, -6, -8, -9, -10, -9, -8, -6, -3, 0, 1, 0, -1, -2, -1, 0};
        if (t / 40 < sizeof(bounce))
            next.y = bounce[t / 40];
        if (s_reaction == HAPPY)
        {
            next.heart_y = 8 - (int)(t * 17 / 1000);
            next.heart_opa = t < 350 ? t * 255 / 350 : (t < 650 ? 255 : (1000 - t) * 255 / 350);
        }
        break;
    }
    case ANGRY:
    case SHAKE:
    {
        if (t >= (s_reaction == ANGRY ? CLOCK_ANGRY_MS : 800U))
        {
            start_reaction(IDLE);
            return;
        }
        static const int8_t shake[] = {0, -2, -3, -3, -2, 0, 2, 3, 3, 2};
        if (t < 800)
            next.x = shake[(t / 40) % sizeof(shake)];
        break;
    }
    case IDLE:
    {
        /* ±1.5 像素的呼吸效果量化为 5 个高度，避免每帧重复绘制。 */
        static const int8_t positions[] = {0, 1, 1, 2, 2, 2, 1, 1, 0, -1, -1, -2, -2, -2, -1, -1};
        next.drift = positions[(t % 4500) * sizeof(positions) / 4500];
        next.blink = s_theme == CLOCK_MILD && t % 5000 >= 2220 && t % 5000 < 2380;
        break;
    }
    }

    if (s_pose.drift != next.drift || s_pose.x != next.x || s_pose.y != next.y ||
        s_pose.heart_y != next.heart_y || s_pose.heart_opa != next.heart_opa)
    {
        lv_obj_invalidate(s_pet);
    }
    else if (s_pose.blink != next.blink)
    {
        /* 眨眼只擦除眼部，保留嘴部和两侧星光。 */
        lv_area_t bounds;
        lv_obj_get_coords(s_pet, &bounds);
        const int y = bounds.y1 + next.drift;
        const lv_area_t eyes = {bounds.x1 + 33, y + 33, bounds.x1 + 68, y + 41};
        lv_obj_invalidate_area(s_pet, &eyes);
    }
    s_pose = next;
}

static void pet_event(lv_event_t *event)
{
    switch (lv_event_get_code(event))
    {
    case LV_EVENT_REFR_EXT_DRAW_SIZE:
        lv_event_set_ext_draw_size(event, 4);
        break;
    case LV_EVENT_DRAW_MAIN:
        draw_pet(lv_event_get_layer(event));
        break;
    case LV_EVENT_CLICKED:
        if (s_on_tap != NULL)
            s_on_tap();
        break;
    case LV_EVENT_DELETE:
        if (s_timer != NULL)
            lv_timer_delete(s_timer);
        s_timer = NULL;
        s_pet = NULL;
        break;
    default:
        break;
    }
}

void display_pet_init(lv_obj_t *parent, void (*on_tap)(void))
{
    if (s_pet != NULL)
        lv_obj_delete(s_pet);
    s_on_tap = on_tap;
    s_theme = CLOCK_WAIT;
    s_night = false;
    s_pet = lv_obj_create(parent);
    lv_obj_remove_style_all(s_pet);
    lv_obj_set_pos(s_pet, PET_X, PET_Y);
    lv_obj_set_size(s_pet, PET_W, PET_H);
    lv_obj_set_clickable(s_pet, true);
    lv_obj_set_scrollable(s_pet, false);
    lv_obj_add_event_cb(s_pet, pet_event, LV_EVENT_ALL, NULL);
    lv_obj_refresh_ext_draw_size(s_pet);
    s_timer = lv_timer_create(animate, 80, NULL);
    start_reaction(IDLE);
}

void display_pet_set(clock_theme_t theme, bool night)
{
    if (s_theme == theme && s_night == night)
        return;
    const bool changed = s_theme != theme;
    s_theme = theme;
    s_night = night;
    if (changed && theme == CLOCK_OFFLINE)
        start_reaction(SHAKE);
    else if (changed && theme == CLOCK_FAILED)
        start_reaction(STARTLED);
    else if (changed && (s_reaction == SHAKE || s_reaction == STARTLED))
        start_reaction(IDLE);
    else
        lv_obj_invalidate(s_pet);
}

void display_pet_react(bool angry)
{
    start_reaction(angry ? ANGRY : HAPPY);
}
