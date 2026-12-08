#include "display/lvgl_display.h"

#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"

#include "display/lcd_dev.h"
#include "display/lvgl_touch.h"
#include "display_cfg.h"

#define DRAW_BUF_LINES 20U
#define DRAW_BUF_BYTES (DISPLAY_WIDTH * DRAW_BUF_LINES * 2U)

static const char *TAG = "lvgl_display";
static lv_display_t *s_display;

/* 静态缓冲区，满足 LVGL 的地址对齐要求。 */
_Alignas(LV_DRAW_BUF_ALIGN) static uint8_t s_draw_buf[DRAW_BUF_BYTES];

/* LVGL 需要毫秒时间；ESP-IDF 返回的是微秒。 */
static uint32_t tick_get_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* LVGL 每绘制完一块区域，就调用这里发送像素。 */
static void flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *px_map)
{
    /* LVGL 的区域终点包含在内，宽高需要加 1。 */
    const uint16_t width = (uint16_t)(area->x2 - area->x1 + 1);
    const uint16_t height = (uint16_t)(area->y2 - area->y1 + 1);

    /*
     * ESP32-S3 为小端存储，而 lcd_dev_blit() 要求高字节在前。
     * 参数单位是像素数量，不是字节数量。
     */
    lv_draw_sw_rgb565_swap(px_map, (uint32_t)width * height);

    const lcd_err_t err = lcd_dev_blit((uint16_t)area->x1, (uint16_t)area->y1, width, height, px_map);

    if (err != LCD_OK)
    {
        ESP_LOGE(TAG, "Flush failed: %s", lcd_err_str(err));
    }

    /*
     * 当前 lcd_dev_blit() 是同步接口，返回时不再使用本缓冲区。
     * 即使发送失败，也要释放 LVGL 的刷新等待状态。
     */
    lv_display_flush_ready(display);
}

void lvgl_display_init(void)
{
    if (s_display != NULL)
    {
        return;
    }

    /* 初始化现有 GPIO、SPI、面板并清屏，背光保持关闭。 */
    const lcd_err_t err = lcd_dev_init();
    if (err != LCD_OK)
    {
        ESP_LOGE(TAG, "LCD init failed: %s", lcd_err_str(err));
        ESP_ERROR_CHECK(ESP_FAIL);
    }

    lv_init();
    lv_tick_set_cb(tick_get_ms);

    s_display = lv_display_create(DISPLAY_WIDTH, DISPLAY_HEIGHT);
    ESP_ERROR_CHECK(s_display != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    lv_display_set_color_format(s_display, LV_COLOR_FORMAT_RGB565);

    lv_display_set_buffers(s_display, s_draw_buf, NULL, sizeof(s_draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_display_set_flush_cb(s_display, flush_cb);
    lvgl_touch_init();
}