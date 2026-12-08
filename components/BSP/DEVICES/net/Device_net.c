#include "net/Device_net.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include <string.h>
#include <stdio.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "zlib.h"
#include <stdlib.h>
#include <strings.h>

//#include <errno.h>
//#include <netdb.h>
//#include <sys/socket.h>

static const char *TAG = "wifi station";
EventGroupHandle_t s_wifi_event_group;// bit0: connected, bit1: fail, bit2: manual refresh, bit3: fetching

static void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    // 判断事件类型
    // WIFI 事件：STA 启动后发起连接，断开后发布失败状态
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        // STA 启动完成，开始连接到指定的 AP
        if (esp_wifi_connect() != ESP_OK)   xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        /* 网络任务负责延时重连，回调仅发布状态。 */
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
    }
    // IP事件
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void Device_net_connect()
{
    s_wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(s_wifi_event_group != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(esp_netif_init());

    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // 注册事件处理程序
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &instance_got_ip));

    wifi_sta_config_t sta_config = {
        .ssid = ESP_WIFI_SSID,
        .password = ESP_WIFI_PASS,
        .threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD,
        .sae_pwe_h2e = ESP_WIFI_SAE_MODE,
        .sae_h2e_identifier = H2E_IDENTIFIER,
        .disable_wpa3_compatible_mode = 0,
    };
    wifi_config_t wifi_config = {.sta = sta_config};
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi_init_station finished.");
}

esp_err_t Device_net_reconnect(void)
{
    return esp_wifi_connect();
}

// 天气数据请求的响应头所需要的字段，Date 和 Content-Encoding
typedef struct
{
    char *date;
    size_t date_capacity;
    char encoding[32];
} weather_headers_t;

static esp_err_t weather_header_event(esp_http_client_event_t *event)
{
    // 解析响应头，提取 Date 和 Content-Encoding 字段
    if (event->event_id != HTTP_EVENT_ON_HEADER)
        return ESP_OK;

    weather_headers_t *headers = event->user_data;
    if (strcasecmp(event->header_key, "Date") == 0)
    {
        snprintf(headers->date, headers->date_capacity, "%s", event->header_value);
    }
    else if (strcasecmp(event->header_key, "Content-Encoding") == 0)
    {
        snprintf(headers->encoding, sizeof(headers->encoding), "%s", event->header_value);
    }

    return ESP_OK;
}

// 把响应解压成 JSON 文本
static esp_err_t weather_decode(const char *encoding, const char *raw, size_t raw_size, char *body, size_t body_capacity, size_t *body_size)
{
    // 根据响应头中的不同的 Content-Encoding 进行解码
    // identity 表示明文文本，直接拷贝即可
    if (encoding[0] == '\0' || strcasecmp(encoding, "identity") == 0)
    {
        if (raw_size >= body_capacity)
            return ESP_ERR_INVALID_SIZE;

        memcpy(body, raw, raw_size);
        *body_size = raw_size;
    }
    // gzip 表示 Gzip 压缩，需要使用 zlib 解压
    else if (strcasecmp(encoding, "gzip") == 0)
    {
        z_stream stream = {
            .next_in   = (Bytef *)raw,           // 从 raw 开始读取压缩数据
            .avail_in  = (uInt)raw_size,         // 可以读多少字节
            .next_out  = (Bytef *)body,          // 把解压结果写进 body
            .avail_out = (uInt)(body_capacity - 1), // 最多可以写多少字节
        };

        // 解压，16为Gzip的头和尾
        if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK)  // 准备内部状态
            return ESP_FAIL;
        int result = inflate(&stream, Z_FINISH);            // 开始解压，Z_FINISH 表示解压到结束
        
        // 取出长度，清理解压器
        size_t decoded_size = stream.total_out;
        inflateEnd(&stream);

        if (result != Z_STREAM_END)
            return ESP_FAIL;

        *body_size = decoded_size;
    }
    // 其他编码方式不支持
    else
    {
        return ESP_ERR_NOT_SUPPORTED;
    }

    body[*body_size] = '\0';
    return ESP_OK;
}

// 读取响应正文，解码后写入 body，返回 HTTP 状态码和正文长度
static esp_err_t weather_read_response(esp_http_client_handle_t client, const weather_headers_t *headers, char *body, size_t body_capacity, Device_http_response_t *response)
{
    const int raw_limit = 4096;

    // 获取响应头中的 Content-Length，判断是否超过缓冲区限制
    int64_t content_length = esp_http_client_fetch_headers(client);
    if (content_length < 0)
        return ESP_FAIL;

    if (content_length > raw_limit)
    return ESP_ERR_INVALID_SIZE;

    // 获取 HTTP 状态码，非 200 直接返回
    response->status_code = esp_http_client_get_status_code(client);
    if (response->status_code != 200)
        return ESP_OK;

    // 多读一个字节，用来判断正文是否超过上限。
    char *raw = malloc(raw_limit + 1);
    if (!raw)
        return ESP_ERR_NO_MEM;

    // 客户端读取响应正文，放入 raw 返回实际读取的字节数
    int received = esp_http_client_read_response(client, raw, raw_limit + 1);
    esp_err_t ret;

    if (received > raw_limit)   
        ret = ESP_ERR_INVALID_SIZE;
    else if (received <= 0 || !esp_http_client_is_complete_data_received(client))
        ret = ESP_FAIL;
    else
        ret = weather_decode(headers->encoding, raw, (size_t)received, body, body_capacity, &response->body_size);

    free(raw);
    return ret;
}

// https的总请求
esp_err_t Device_net_http_get_data(const Device_http_request_t *request, char *date, size_t date_capacity, char *body, size_t body_capacity, Device_http_response_t *out_response)
{
    if (!request || !request->url || !request->api_key || !date || date_capacity == 0 || !body || body_capacity < 2 || !out_response)
        return ESP_ERR_INVALID_ARG;

    *out_response = (Device_http_response_t){0};
    date[0] = '\0';
    body[0] = '\0';

    weather_headers_t headers = {
        .date = date,
        .date_capacity = date_capacity,
    };

    const esp_http_client_config_t config = {
        .url = request->url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = (int)request->timeout_ms,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .disable_auto_redirect = true,
        .event_handler = weather_header_event,
        .user_data = &headers,
    };

    // 创建客户端
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client)
        return ESP_ERR_NO_MEM;

    // 设置请求头，加入Key和Gzip请求头
    esp_err_t ret = esp_http_client_set_header(client, "X-QW-Api-Key", request->api_key);
    if (ret == ESP_OK)
        ret = esp_http_client_set_header(client, "Accept-Encoding", "gzip");
    if (ret == ESP_OK)
        ret = esp_http_client_open(client, 0);  // 建立连接，发送请求
    if (ret == ESP_OK)
        ret = weather_read_response(client, &headers, body, body_capacity, out_response);

    esp_http_client_cleanup(client);
    return ret;
}