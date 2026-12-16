#include "sky_art.h"

#include <stdint.h>

enum { SKY_WIDTH = 240, SKY_HEIGHT = 320 };

typedef struct
{
    uint32_t sky, air, horizon, hill, base;
} palette_t;

/* 与 weather-clock-apple.html 的五种天空配色对应。背景与云朵表情独立。 */
static const palette_t day_colors[] = {
    [CLOCK_MILD]    = {0x1756ac, 0x54b0f3, 0xc5e9ff, 0x447fbd, 0x092957},
    [CLOCK_HOT]     = {0x963d57, 0xf88354, 0xffe8ac, 0xb25c68, 0x4e203d},
    [CLOCK_HUMID]   = {0x154965, 0x5095ad, 0xc9ebed, 0x4c8996, 0x093948},
    [CLOCK_COLD]    = {0x37478c, 0x879fdf, 0xf4e8fc, 0x798ac9, 0x172e61},
    [CLOCK_OFFLINE] = {0x344459, 0x8b9bb2, 0xd5dfef, 0x607893, 0x192d45},
};

static const palette_t night_colors[] = {
    [CLOCK_MILD]    = {0x091939, 0x28497d, 0x7b98cc, 0x244379, 0x08132a},
    [CLOCK_HOT]     = {0x091939, 0x663d66, 0xffc896, 0x6a3b5f, 0x08132a},
    [CLOCK_HUMID]   = {0x091939, 0x24516a, 0x579da2, 0x174557, 0x08132a},
    [CLOCK_COLD]    = {0x091939, 0x414589, 0xb3baff, 0x424e8a, 0x08132a},
    [CLOCK_OFFLINE] = {0x091939, 0x364861, 0x9aa6bb, 0x353f52, 0x08132a},
};

/* 每段覆盖 [x1, end)。离线生成的坐标及遮罩由所有昼夜场景共用。 */
enum { ART_CLOUD, ART_STAR, ART_HILL, ART_LAKE, ART_PANEL, ART_WHITE, ART_SHADE };
typedef struct
{
    uint8_t x1, end;
    uint8_t material : 3;
    uint8_t alpha : 5;
} sky_span_t;

#include "sky_art_data.inc"

_Static_assert(sizeof(sky_rows) / sizeof(sky_rows[0]) == SKY_HEIGHT + 1, "Sky height mismatch");

/* t 取 0..256。红蓝两路分别保留 8 位进位空间，一起计算。 */
static inline uint32_t mix_rgb(uint32_t a, uint32_t b, uint32_t t)
{
    const uint32_t rb = ((a & 0xff00ff) * (256 - t) + (b & 0xff00ff) * t + 0x800080) >> 8;
    const uint32_t g = ((a & 0x00ff00) * (256 - t) + (b & 0x00ff00) * t + 0x008000) >> 8;
    return (rb & 0xff00ff) | (g & 0x00ff00);
}

static uint32_t sky_color(const palette_t *p, int y)
{
    if (y < 80)
        return mix_rgb(p->sky, p->air, y * 82 / 80);
    if (y < 128)
        return mix_rgb(p->sky, p->air, 82 + (y - 80) * 174 / 48);
    return mix_rgb(p->air, p->horizon, (y - 128) * 256 / 54);
}

/* 在最终量化前按屏幕坐标抖动。以绝对位置取样，局部重绘不会移动纹理。 */
static inline uint16_t rgb565(uint32_t color, int x, int y)
{
    static const uint8_t dither[4][4] = {
        {0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2},
    };
    const unsigned d = dither[y & 3][x & 3];
    const unsigned r = color >> 16, g = (color >> 8) & 255, b = color & 255;
    return (uint16_t)((((r - (r >> 5) + d) >> 3) << 11) |
                      (((g - (g >> 6) + (d >> 1)) >> 2) << 5) |
                      ((b - (b >> 5) + d) >> 3));
}

static void draw_row(uint16_t *dst, int left, int right, int y, const palette_t *p, bool night)
{
    /* 仅由 UI 任务调用。保留一行 RGB888 工作区，避免占用 UI 任务栈或分配整屏。 */
    static uint32_t row[SKY_WIDTH];
    const int depth = LV_CLAMP(0, y - 152, 146);
    const uint32_t lake = mix_rgb(p->hill, p->base, depth * 256 / 146);
    const uint32_t background = y < 175 ? sky_color(p, y) : lake;
    const uint32_t colors[] = {
        [ART_CLOUD] = 0xfcfdff,
        [ART_STAR] = 0xf5faff,
        [ART_HILL] = p->hill,
        [ART_LAKE] = lake,
        /* 以平滑湖面渐变代替实时背景滤波，叠加 66% 深色玻璃。 */
        [ART_PANEL] = mix_rgb(lake, p->base, 169),
        [ART_WHITE] = 0xffffff,
        [ART_SHADE] = 0x00112e,
    };

    for (int x = left; x <= right; ++x)
        row[x] = background;

    for (unsigned i = sky_rows[y]; i < sky_rows[y + 1]; ++i)
    {
        const sky_span_t s = sky_spans[i];
        if (s.end <= left || s.x1 > right || (s.material == ART_STAR && !night))
            continue;
        const uint32_t fg = colors[s.material];
        uint32_t alpha = s.alpha * 256 / 31;
        if (s.material == ART_CLOUD)
            alpha = alpha * (night ? 84 : 230) / 256;
        const int end = LV_MIN(s.end, right + 1);
        for (int x = LV_MAX(left, s.x1); x < end; ++x)
            row[x] = mix_rgb(row[x], fg, alpha);
    }

    for (int x = left; x <= right; ++x)
        *dst++ = rgb565(row[x], x, y);
}

void sky_art_draw(lv_layer_t *layer, const lv_area_t *bounds, clock_theme_t theme, bool night)
{
    if (!layer || !bounds || !layer->draw_buf || layer->color_format != LV_COLOR_FORMAT_RGB565)
        return;

    if (theme == CLOCK_FAILED)
        theme = CLOCK_OFFLINE;
    if ((unsigned)theme > CLOCK_OFFLINE)
        theme = CLOCK_MILD;
    const palette_t *palette = night ? &night_colors[theme] : &day_colors[theme];

    /* LVGL 单线程软件绘制。当前裁剪区与条带都是绝对坐标，条带宽度随脏区而变。 */
    const lv_area_t *clip = &layer->_clip_area;
    const lv_area_t *buf = &layer->buf_area;
    const int x1 = LV_MAX3(clip->x1, buf->x1, bounds->x1);
    const int y1 = LV_MAX3(clip->y1, buf->y1, bounds->y1);
    const int x2 = LV_MIN4(clip->x2, buf->x2, bounds->x2, bounds->x1 + SKY_WIDTH - 1);
    const int y2 = LV_MIN4(clip->y2, buf->y2, bounds->y2, bounds->y1 + SKY_HEIGHT - 1);
    if (x1 > x2 || y1 > y2)
        return;

    for (int y = y1; y <= y2; ++y)
    {
        uint16_t *dst = lv_draw_layer_go_to_xy(layer, x1 - buf->x1, y - buf->y1);
        if (dst)
            draw_row(dst, x1 - bounds->x1, x2 - bounds->x1, y - bounds->y1, palette, night);
    }
}
