#include "app_main.h"
#include "app_config.h"
#include "display/app_display.h"
#include "display_cfg.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "net/app_net.h"
#include "sensor/app_sensor.h"
#include <stdlib.h>
#include <time.h>

#define APP_NET_REFRESH_BIT             BIT2
#define APP_NET_FETCHING_BIT            BIT3
#define APP_MANUAL_REFRESH_COOLDOWN_US  (10LL * 1000000LL)

/* 初值为 0，首次手动刷新可以立即触发。 */
static int64_t s_manual_refresh_until_us = 0;

bool app_refresh_in_progress(void)
{
    if (esp_timer_get_time() < s_manual_refresh_until_us)
        return true;

    const EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
    return (bits & (APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT)) != 0;
}

void app_request_refresh(void)
{
    if (app_refresh_in_progress())
        return;

    /* 只有本次点击被接受时才开始计时，连续点击不会延长冷却。 */
    s_manual_refresh_until_us = esp_timer_get_time() + APP_MANUAL_REFRESH_COOLDOWN_US;
    xEventGroupSetBits(s_wifi_event_group, APP_NET_REFRESH_BIT);
}

/* 单元素队列只保留最新快照；生产者覆盖写入，显示任务接收时复制数据。 */
static QueueHandle_t s_sensor_queue;
static QueueHandle_t s_net_queue;

static spi_device_handle_t s_touch_spi;

static void touch_debug_init(void)
{
    const gpio_config_t irq = {
        .pin_bit_mask = 1ULL << GPIO_NUM_18,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    const spi_bus_config_t bus = {
        .sclk_io_num = GPIO_NUM_12,
        .mosi_io_num = GPIO_NUM_14,
        .miso_io_num = GPIO_NUM_13,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    const spi_device_interface_config_t device = {
        .clock_speed_hz = 500000,
        .mode = 0,
        .spics_io_num = GPIO_NUM_17,
        .queue_size = 1,
    };

    esp_err_t err = gpio_config(&irq);
    if (err == ESP_OK)
    {
        err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED);
        if (err == ESP_OK)
        {
            err = spi_bus_add_device(SPI2_HOST, &device, &s_touch_spi);
            if (err != ESP_OK)
                spi_bus_free(SPI2_HOST);
        }
    }

    ESP_LOGI("touch_test", "init=%s", esp_err_to_name(err));
}

static int touch_debug_read(uint8_t command)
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
    if (gpio_get_level(GPIO_NUM_18) != 0)
    {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    /* 压力不足或 SPI 读失败时，保留上一轮的状态和坐标。 */
    data->state = lv_indev_get_state(indev);

    const int z1 = touch_debug_read(0xB0);
    const int z2 = touch_debug_read(0xC0);
    const int touch_level = (z1 < 0 || z2 < 0) ? -1 : 4095 + z1 - z2;

    static int64_t next_log_us;
    const int64_t now_us = esp_timer_get_time();
    if (now_us >= next_log_us)
    {
        next_log_us = now_us + 250000;
        ESP_LOGI("touch", "z1=%d z2=%d level=%d", z1, z2, touch_level);
    }

    if (touch_level < 400)
        return;

    const int raw_x = touch_debug_read(0xD0);
    const int raw_y = touch_debug_read(0x90);

    if (gpio_get_level(GPIO_NUM_18) != 0)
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

static void touch_indev_init(void)
{
    if (s_touch_spi == NULL)
        return;

    /* 先完成一次转换，让触控芯片回到可检测按压的状态。 */
    if (touch_debug_read(0x90) < 0)
    {
        ESP_LOGW("touch", "Initial SPI transfer failed");
        return;
    }

    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL)
    {
        ESP_LOGW("touch", "Could not create LVGL input device");
        return;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(indev, lv_display_get_default());
    lv_indev_set_read_cb(indev, touch_indev_read);
    ESP_LOGI("touch", "LVGL pointer ready");
}

static void ui_task(void *arg)
{
    (void)arg;

    sensor_sample_t sensor;
    app_net_sample_t net;
    bool has_sensor = false;
    bool has_net = false;

    app_display_init();
    touch_debug_init();
    touch_indev_init();

    for (;;)
    {
        if (xQueueReceive(s_sensor_queue, &sensor, 0) == pdTRUE)
            has_sensor = true;
        if (xQueueReceive(s_net_queue, &net, 0) == pdTRUE)
            has_net = true;

        struct tm clock;
        const struct tm *clock_ptr = NULL;

        if (has_net)
        {
            /* 以网络时间为基准，用单调时钟补偿经过的秒数。 */
            time_t now = net.utc + (esp_timer_get_time() - net.synced_at_us) / 1000000 + 8 * 3600;
            if (gmtime_r(&now, &clock) != NULL)
                clock_ptr = &clock;
        }
        app_display_poll(has_sensor ? &sensor : NULL, has_net ? &net : NULL, clock_ptr);
        TickType_t delay_ticks = pdMS_TO_TICKS(10);
        vTaskDelay(delay_ticks > 0 ? delay_ticks : 1);
    }
}

static void sensor_task(void *arg)
{
    app_sensor_init();
    TickType_t last_wake = xTaskGetTickCount();
    for (;;)
    {
        sensor_sample_t sample;
        /* 失败时不发布数据，显示任务继续保留此前的有效读数。 */
        if (app_sensor_poll(&sample))
            xQueueOverwrite(s_sensor_queue, &sample);
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_SENSOR_PERIOD_MS));
    }
}

static void net_task(void *arg)
{
    /* 启动时由 app_init() 调用一次，异步连接 Wi-Fi。 */
    //app_net_init();
    for (;;)
    {
        // 判断网络连接状态，等待连接结果
        EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
        if ((bits & WIFI_CONNECTED_BIT) == 0)
        {
            vTaskDelay(pdMS_TO_TICKS(APP_NET_RETRY_MS));
            app_net_reconnect();
            continue;
        }

        const EventBits_t refresh_bits = xEventGroupSetBits(s_wifi_event_group, APP_NET_FETCHING_BIT);
        const bool manual = (refresh_bits & APP_NET_REFRESH_BIT) != 0;

        if (manual)     ESP_LOGI("net", "Manual weather refresh started");                              // 主动刷新

        app_net_sample_t sample;
        const bool success = app_net_update(&sample);
        if (success)    xQueueOverwrite(s_net_queue, &sample);
        if (manual)     ESP_LOGI("net", "Manual weather refresh %s", success ? "succeeded" : "failed"); // 主动刷新结果

        xEventGroupClearBits(s_wifi_event_group, APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT);
        xEventGroupWaitBits(s_wifi_event_group, WIFI_FAIL_BIT | APP_NET_REFRESH_BIT, pdFALSE, pdFALSE, pdMS_TO_TICKS(success ? APP_NET_PERIOD_MS : APP_NET_RETRY_MS));
    }
}

/** @brief 设置时区并创建通信队列和三个业务任务，仅在启动时调用一次。 */
void app_init(void)
{
    /* HTTP Date 按 UTC 解析；显示的北京时间通过显式偏移计算。 */
    ESP_ERROR_CHECK(setenv("TZ", "UTC0", 1) == 0 ? ESP_OK : ESP_FAIL);
    tzset();

    /* 先创建全部队列，再启动任务，确保任务运行时通信资源已就绪。 */
    s_sensor_queue = xQueueCreate(1, sizeof(sensor_sample_t));
    s_net_queue = xQueueCreate(1, sizeof(app_net_sample_t));
    ESP_ERROR_CHECK(s_sensor_queue && s_net_queue ? ESP_OK : ESP_ERR_NO_MEM);

    app_net_init();

    /* 各任务的栈大小和优先级由 app_config.h 配置，创建失败则报告错误并终止。 */
    BaseType_t ret = xTaskCreate(ui_task, "ui", APP_UI_STACK_BYTES, NULL, APP_UI_PRIORITY, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ret = xTaskCreate(sensor_task, "sensor", APP_SENSOR_STACK_BYTES, NULL, APP_SENSOR_PRIORITY, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ret = xTaskCreate(net_task, "net", APP_NET_STACK_BYTES, NULL, APP_NET_PRIORITY, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
