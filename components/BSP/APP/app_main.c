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
#define APP_WEATHER_FRESH_US            (15LL * 1000000LL)
#define APP_REFRESH_RETRY_GUARD_US      (1000LL * 1000LL)
#define APP_SENSOR_NUDGE_MIN_US         (2000LL * 1000LL)
#define APP_NET_WIFI_TIMEOUT_MS         6000U
#define APP_REFRESH_MIN_FEEDBACK_MS     450U

/* 保护刷新状态快照在 UI 任务与网络任务间的跨核读写。 */
static portMUX_TYPE s_refresh_lock = portMUX_INITIALIZER_UNLOCKED;

/* 数据新鲜度窗口（成功同步后更新）与失败后极短防连点保护窗口。 */
static int64_t s_weather_fresh_until_us = 0;
static int64_t s_retry_guard_until_us = 0;
static int64_t s_sensor_nudge_until_us = 0;
static uint32_t s_refresh_seq = 0;
static app_refresh_err_t s_refresh_last_err = APP_REFRESH_ERR_NONE;
static bool s_refresh_last_manual = false;
static TaskHandle_t s_sensor_task = NULL;

static void nudge_sensor_task_if_ready(int64_t now_us)
{
    TaskHandle_t task = NULL;
    bool should_nudge = false;

    taskENTER_CRITICAL(&s_refresh_lock);
    if (s_sensor_task != NULL && now_us >= s_sensor_nudge_until_us)
    {
        s_sensor_nudge_until_us = now_us + APP_SENSOR_NUDGE_MIN_US;
        task = s_sensor_task;
        should_nudge = true;
    }
    taskEXIT_CRITICAL(&s_refresh_lock);

    if (should_nudge)
        xTaskNotifyGive(task);
}

static void publish_refresh_result(app_refresh_err_t err, bool is_manual)
{
    const int64_t now_us = esp_timer_get_time();

    taskENTER_CRITICAL(&s_refresh_lock);
    s_refresh_last_err = err;
    s_refresh_last_manual = is_manual;
    if (err == APP_REFRESH_ERR_NONE)
    {
        /* 无论自动还是手动同步成功，均更新天气数据的新鲜度窗口。 */
        s_weather_fresh_until_us = now_us + APP_WEATHER_FRESH_US;
        s_retry_guard_until_us = 0;
    }
    else
    {
        /* 失败时不长锁按钮：清空新鲜度，仅留极短防误触保护，随时允许重试。 */
        s_weather_fresh_until_us = 0;
        s_retry_guard_until_us = now_us + APP_REFRESH_RETRY_GUARD_US;
    }
    ++s_refresh_seq;
    taskEXIT_CRITICAL(&s_refresh_lock);
}

bool app_refresh_in_progress(void)
{
    if (s_wifi_event_group == NULL)
        return false;

    const EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
    return (bits & (APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT)) != 0;
}

void app_get_refresh_status(app_refresh_status_t *out)
{
    if (out == NULL)
        return;

    const int64_t now_us = esp_timer_get_time();
    const EventBits_t bits = (s_wifi_event_group != NULL) ? xEventGroupGetBits(s_wifi_event_group) : 0;

    int64_t fresh_until_us = 0;
    uint32_t seq = 0;
    app_refresh_err_t last_err = APP_REFRESH_ERR_NONE;
    bool last_manual = false;

    taskENTER_CRITICAL(&s_refresh_lock);
    fresh_until_us = s_weather_fresh_until_us;
    seq = s_refresh_seq;
    last_err = s_refresh_last_err;
    last_manual = s_refresh_last_manual;
    taskEXIT_CRITICAL(&s_refresh_lock);

    out->in_progress = (bits & (APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT)) != 0;
    out->is_fresh = ((bits & WIFI_CONNECTED_BIT) != 0) && (now_us < fresh_until_us);
    out->last_manual = last_manual;
    out->event_seq = seq;
    out->last_err = last_err;
}

app_refresh_req_result_t app_request_refresh(void)
{
    if (s_wifi_event_group == NULL)
        return APP_REFRESH_REQ_DEBOUNCED;

    const EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
    if ((bits & (APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT)) != 0)
        return APP_REFRESH_REQ_IN_PROGRESS;

    const int64_t now_us = esp_timer_get_time();
    const bool wifi_connected = (bits & WIFI_CONNECTED_BIT) != 0;
    app_refresh_req_result_t result = APP_REFRESH_REQ_STARTED;

    taskENTER_CRITICAL(&s_refresh_lock);
    if (wifi_connected && now_us < s_weather_fresh_until_us)
    {
        result = APP_REFRESH_REQ_FRESH;
    }
    else if (now_us < s_retry_guard_until_us)
    {
        result = APP_REFRESH_REQ_DEBOUNCED;
    }
    taskEXIT_CRITICAL(&s_refresh_lock);

    if (result == APP_REFRESH_REQ_FRESH)
    {
        /* 外网数据仍新鲜时不发 HTTP 请求，但可顺手刷新一次本地 DHT20（带 2s 保护）。 */
        nudge_sensor_task_if_ready(now_us);
        return APP_REFRESH_REQ_FRESH;
    }

    if (result != APP_REFRESH_REQ_STARTED)
        return result;

    nudge_sensor_task_if_ready(now_us);
    xEventGroupSetBits(s_wifi_event_group, APP_NET_REFRESH_BIT);
    return APP_REFRESH_REQ_STARTED;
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
    (void)arg;
    app_sensor_init();
    for (;;)
    {
        const int64_t now_us = esp_timer_get_time();
        taskENTER_CRITICAL(&s_refresh_lock);
        s_sensor_nudge_until_us = now_us + APP_SENSOR_NUDGE_MIN_US;
        taskEXIT_CRITICAL(&s_refresh_lock);

        sensor_sample_t sample;
        /* 失败时不发布数据，显示任务继续保留此前的有效读数。 */
        if (app_sensor_poll(&sample))
            xQueueOverwrite(s_sensor_queue, &sample);

        /* 支持定时采集，也允许手动刷新时提前唤醒做一次本地采样。 */
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(APP_SENSOR_PERIOD_MS));
    }
}

static void net_task(void *arg)
{
    (void)arg;
    /* 避免后台无网定时重试每 5 秒重复触发 UI 断网动画；手动刷新不受此标志限制。 */
    bool wifi_fail_reported = false;

    for (;;)
    {
        EventBits_t bits = xEventGroupWaitBits(
            s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT | APP_NET_REFRESH_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

        const bool manual = (bits & APP_NET_REFRESH_BIT) != 0;

        /* 1. Wi-Fi 未连接时的处理路径 */
        if ((bits & WIFI_CONNECTED_BIT) == 0)
        {
            if (manual)
            {
                const int64_t start_us = esp_timer_get_time();
                xEventGroupSetBits(s_wifi_event_group, APP_NET_FETCHING_BIT);
                ESP_LOGI("net", "Manual weather refresh started (reconnecting Wi-Fi)");

                /* 若此前已处于失败态则主动发起重连；若连接正在进行中则直接等待其结果。 */
                if ((xEventGroupGetBits(s_wifi_event_group) & WIFI_FAIL_BIT) != 0)
                    app_net_reconnect();

                bits = xEventGroupWaitBits(
                    s_wifi_event_group,
                    WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                    pdFALSE,
                    pdFALSE,
                    pdMS_TO_TICKS(APP_NET_WIFI_TIMEOUT_MS));

                if ((bits & WIFI_CONNECTED_BIT) == 0)
                {
                    const int64_t elapsed_ms = (esp_timer_get_time() - start_us) / 1000;
                    if (elapsed_ms < (int64_t)APP_REFRESH_MIN_FEEDBACK_MS)
                        vTaskDelay(pdMS_TO_TICKS((uint32_t)(APP_REFRESH_MIN_FEEDBACK_MS - elapsed_ms)));

                    ESP_LOGW("net", "Manual weather refresh failed (wifi)");
                    wifi_fail_reported = true;
                    /* 先发布失败结果再清刷新位，确保 UI 无缝切入失败动效。 */
                    publish_refresh_result(APP_REFRESH_ERR_WIFI_FAIL, true);
                    xEventGroupClearBits(s_wifi_event_group, APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT);
                    continue;
                }
            }
            else
            {
                if ((bits & WIFI_FAIL_BIT) != 0)
                {
                    if (!wifi_fail_reported)
                    {
                        wifi_fail_reported = true;
                        ESP_LOGW("net", "Wi-Fi connection failed");
                        publish_refresh_result(APP_REFRESH_ERR_WIFI_FAIL, false);
                    }

                    const EventBits_t wake = xEventGroupWaitBits(
                        s_wifi_event_group,
                        WIFI_CONNECTED_BIT | APP_NET_REFRESH_BIT,
                        pdFALSE,
                        pdFALSE,
                        pdMS_TO_TICKS(APP_NET_RETRY_MS));

                    if ((wake & (WIFI_CONNECTED_BIT | APP_NET_REFRESH_BIT)) == 0)
                        app_net_reconnect();
                }
                continue;
            }
        }

        /* Wi-Fi 已连接，复位一次性断网提示标记。 */
        wifi_fail_reported = false;

        /* 2. Wi-Fi 已连接，发起天气与时间数据拉取 */
        const int64_t start_us = esp_timer_get_time();
        const EventBits_t refresh_bits = xEventGroupSetBits(s_wifi_event_group, APP_NET_FETCHING_BIT);
        const bool is_manual = manual || ((refresh_bits & APP_NET_REFRESH_BIT) != 0);

        if (is_manual)
            ESP_LOGI("net", "Manual weather refresh started");

        app_net_sample_t sample;
        const bool success = app_net_update(&sample);
        if (success)
        {
            xQueueOverwrite(s_net_queue, &sample);
            if (is_manual)
            {
                const int64_t elapsed_ms = (esp_timer_get_time() - start_us) / 1000;
                if (elapsed_ms < (int64_t)APP_REFRESH_MIN_FEEDBACK_MS)
                    vTaskDelay(pdMS_TO_TICKS((uint32_t)(APP_REFRESH_MIN_FEEDBACK_MS - elapsed_ms)));
                ESP_LOGI("net", "Manual weather refresh succeeded");
            }
            publish_refresh_result(APP_REFRESH_ERR_NONE, is_manual);
        }
        else
        {
            /* 若拉取中途发生 Wi-Fi 掉线则归因为 Wi-Fi 失败，否则归因为数据获取失败。 */
            const bool wifi_up = (xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT) != 0;
            const app_refresh_err_t err = wifi_up ? APP_REFRESH_ERR_DATA_FAIL : APP_REFRESH_ERR_WIFI_FAIL;
            if (!wifi_up)
                wifi_fail_reported = true;

            const int64_t elapsed_ms = (esp_timer_get_time() - start_us) / 1000;
            if (elapsed_ms < (int64_t)APP_REFRESH_MIN_FEEDBACK_MS)
                vTaskDelay(pdMS_TO_TICKS((uint32_t)(APP_REFRESH_MIN_FEEDBACK_MS - elapsed_ms)));

            ESP_LOGW("net", "%s weather refresh failed (%s)",
                     is_manual ? "Manual" : "Auto",
                     err == APP_REFRESH_ERR_WIFI_FAIL ? "wifi" : "data");
            publish_refresh_result(err, is_manual);
        }

        xEventGroupClearBits(s_wifi_event_group, APP_NET_REFRESH_BIT | APP_NET_FETCHING_BIT);
        xEventGroupWaitBits(
            s_wifi_event_group,
            WIFI_FAIL_BIT | APP_NET_REFRESH_BIT,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(success ? APP_NET_PERIOD_MS : APP_NET_RETRY_MS));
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

    ret = xTaskCreate(sensor_task, "sensor", APP_SENSOR_STACK_BYTES, NULL, APP_SENSOR_PRIORITY, &s_sensor_task);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ret = xTaskCreate(net_task, "net", APP_NET_STACK_BYTES, NULL, APP_NET_PRIORITY, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
