#include "net/app_net.h"
#include "net/Device_net.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qweather_local.h"
#include "cJSON.h"
#include <math.h>

static const char *TAG = "app_net";


static const Device_http_request_t request = {
    .url = "https://" QWEATHER_HOST "/weather/v1/current/30.59/114.31",
    .api_key = QWEATHER_API_KEY,
    .timeout_ms = 8000,
};

static bool app_net_parse_date(const char *date, time_t *out)
{
    char month[4], zone[4];
    int day, year, hour, minute, second, used = 0;
    if (sscanf(date, "%*3s, %2d %3s %4d %2d:%2d:%2d %3s %n",
               &day, month, &year, &hour, &minute, &second, zone, &used) != 7 ||
        used == 0 || date[used] != '\0' || strcmp(zone, "GMT") != 0 ||
        year < 1970 || year > 9999 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
        return false;

    const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int month_index = 0;
    while (month_index < 12 && strcmp(month, months[month_index]) != 0)
        ++month_index;
    if (month_index == 12)
        return false;

    struct tm utc = {.tm_year = year - 1900, .tm_mon = month_index, .tm_mday = day,
                     .tm_hour = hour, .tm_min = minute, .tm_sec = second, .tm_isdst = 0};
    /* app_init() 已固定 TZ=UTC0；mktime 会规范化非法日期，需检查规范化结果。 */
    time_t epoch = mktime(&utc);
    if (epoch == (time_t)-1 || utc.tm_year != year - 1900 ||
        utc.tm_mon != month_index || utc.tm_mday != day)
        return false;

    *out = epoch;
    return true;
}

static bool app_net_parse_weather(const char *body, size_t body_size, app_net_sample_t *out)
{
    cJSON *root = cJSON_ParseWithLengthOpts(body, body_size + 1, NULL, true);
    if (!root)
        return false;

    const cJSON *temperature = cJSON_GetObjectItemCaseSensitive(root, "temperature");
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(temperature, "value");
    const cJSON *unit = cJSON_GetObjectItemCaseSensitive(temperature, "unit");
    const cJSON *humidity = cJSON_GetObjectItemCaseSensitive(root, "humidity");

    bool valid = cJSON_IsNumber(value) && cJSON_IsString(unit) && strcmp(unit->valuestring, "\xC2\xB0" "C") == 0 &&
                 cJSON_IsNumber(humidity) && value->valuedouble >= -100.0 && value->valuedouble <= 100.0 && humidity->valuedouble >= 0.0 && humidity->valuedouble <= 1.0;

    if (valid)
    {
        out->temp_c = (int)lround(value->valuedouble);
        out->humi_rh = (uint8_t)lround(humidity->valuedouble * 100.0);
    }

    cJSON_Delete(root);
    return valid;
}

void app_net_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    Device_net_connect();
}

void app_net_reconnect(void)
{   
    if (!(xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT))
    {
        /* 清除旧失败状态；连接调用立即失败时重新置位，以便继续重试。 */
        xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
        if (Device_net_reconnect() != ESP_OK)   xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
    }
    
}

bool app_net_update(app_net_sample_t *out)
{
    const size_t json_capacity = 4096;
    char *body = malloc(json_capacity);
    char date[64];
    if (!body)
    {
        ESP_LOGW(TAG, "Could not allocate weather JSON buffer");
        return false;
    }

    Device_http_response_t response = {0};
    app_net_sample_t sample = {0};
    esp_err_t ret = Device_net_http_get_data(&request, date, sizeof(date), body, json_capacity, &response);

    bool valid = false;
    if (ret != ESP_OK || response.status_code != 200)
    {
        ESP_LOGW(TAG, "QWeather HTTP=%d, err=%s", response.status_code, esp_err_to_name(ret));
    }
    else if (!app_net_parse_weather(body, response.body_size, &sample))
    {
        ESP_LOGW(TAG, "QWeather HTTP=200, weather JSON parse failed");
    }
    else if (!app_net_parse_date(date, &sample.utc))
    {
        ESP_LOGW(TAG, "QWeather HTTP=200, missing or invalid Date");
    }
    else
    {
        // 前面所有解析都通过，数据有效
        valid = true;
    }

    free(body);
    if (!valid) return false;

    sample.synced_at_us = esp_timer_get_time();
    *out = sample;
    ESP_LOGI(TAG, "QWeather HTTP=200, %d C, %u%%", sample.temp_c, (unsigned)sample.humi_rh);
    return true;
}
