#include "display/lvgl_touch.h"

#include "board.h"
#include "display_cfg.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"

static const char *TAG = "touch";
static spi_device_handle_t s_touch_spi;

static void touch_hw_init(void)
{
    const gpio_config_t irq = {
        .pin_bit_mask = 1ULL << BOARD_TOUCH_IRQ_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    const spi_bus_config_t bus = {
        .sclk_io_num = BOARD_TOUCH_SCK_GPIO,
        .mosi_io_num = BOARD_TOUCH_MOSI_GPIO,
        .miso_io_num = BOARD_TOUCH_MISO_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    const spi_device_interface_config_t device = {
        .clock_speed_hz = 500000,
        .mode = 0,
        .spics_io_num = BOARD_TOUCH_CS_GPIO,
        .queue_size = 1,
    };

    esp_err_t err = gpio_config(&irq);
    if (err == ESP_OK)
    {
        err = spi_bus_initialize((spi_host_device_t)BOARD_SPI_TOUCH_INDEX, &bus, SPI_DMA_DISABLED);
        if (err == ESP_OK)
        {
            err = spi_bus_add_device((spi_host_device_t)BOARD_SPI_TOUCH_INDEX, &device, &s_touch_spi);
            if (err != ESP_OK)
                spi_bus_free((spi_host_device_t)BOARD_SPI_TOUCH_INDEX);
        }
    }

    ESP_LOGI(TAG, "init=%s", esp_err_to_name(err));
}

static int touch_spi_read(uint8_t command)
{
    spi_transaction_t t = {
        .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
        .length = 24,
        .tx_data = {command, 0, 0},
    };

    if (spi_device_polling_transmit(s_touch_spi, &t) != ESP_OK)
        return -1;

    return (((t.rx_data[1] << 8) | t.rx_data[2]) >> 3) & 0x0fff;
}

static void touch_indev_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    if (gpio_get_level(BOARD_TOUCH_IRQ_GPIO) != 0)
    {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    /* 压力不足或 SPI 读失败时，保留上一轮的状态和坐标。 */
    data->state = lv_indev_get_state(indev);

    const int z1 = touch_spi_read(0xB0);
    const int z2 = touch_spi_read(0xC0);
    const int touch_level = (z1 < 0 || z2 < 0) ? -1 : 4095 + z1 - z2;

    static int64_t next_log_us;
    const int64_t now_us = esp_timer_get_time();
    if (now_us >= next_log_us)
    {
        next_log_us = now_us + 250000;
        ESP_LOGI(TAG, "z1=%d z2=%d level=%d", z1, z2, touch_level);
    }

    if (touch_level < 400)
        return;

    const int raw_x = touch_spi_read(0xD0);
    const int raw_y = touch_spi_read(0x90);

    if (gpio_get_level(BOARD_TOUCH_IRQ_GPIO) != 0)
    {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    if (raw_x < 0 || raw_y < 0)
        return;

    const int raw_left = 565;
    const int raw_right = 3570;
    const int raw_top = 3604;
    const int raw_bottom = 346;

    /* 校准红点的横向范围是 20 到 219，纵向是 20 到 299。 */
    const int x = 20 + (raw_x - raw_left) * 199 / (raw_right - raw_left);
    const int y = 20 + (raw_top - raw_y) * 279 / (raw_top - raw_bottom);

    data->point.x = LV_CLAMP(0, x, (int)DISPLAY_WIDTH - 1);
    data->point.y = LV_CLAMP(0, y, (int)DISPLAY_HEIGHT - 1);
    data->state = LV_INDEV_STATE_PRESSED;
}

void lvgl_touch_init(void)
{
    if (s_touch_spi != NULL)
        return;

    touch_hw_init();
    if (s_touch_spi == NULL)
        return;

    /* 先完成一次转换，让触控芯片回到可检测按压的状态。 */
    if (touch_spi_read(0x90) < 0)
    {
        ESP_LOGW(TAG, "Initial SPI transfer failed");
        return;
    }

    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL)
    {
        ESP_LOGW(TAG, "Could not create LVGL input device");
        return;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(indev, lv_display_get_default());
    lv_indev_set_read_cb(indev, touch_indev_read);
    ESP_LOGI(TAG, "LVGL pointer ready");
}
