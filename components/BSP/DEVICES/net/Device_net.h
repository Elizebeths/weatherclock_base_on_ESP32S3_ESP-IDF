#ifndef DEVICE_NET_H
#define DEVICE_NET_H

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define ESP_WIFI_SSID "www"
#define ESP_WIFI_PASS "www123456"
#define ESP_MAXIMUM_RETRY 5

#define ESP_WIFI_SAE_MODE WPA3_SAE_PWE_BOTH
#define H2E_IDENTIFIER ""

#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA2_PSK

/* FreeRTOS 事件组，用来表示WIFI连接状态 */
extern EventGroupHandle_t s_wifi_event_group;

/* Wi-Fi 连接状态位（应用层另在同事件组中使用 BIT2/BIT3 管理刷新流程）：
 * - WIFI_CONNECTED_BIT: 已连接到 AP 并获取 IP
 * - WIFI_FAIL_BIT: 发起连接失败或收到断开事件，由网络任务负责后续重连 */
//  定义事件组位
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1

typedef struct
{
    const char *url;
    const char *api_key;
    uint32_t timeout_ms;
} Device_http_request_t;

typedef struct
{
    int status_code;  /* HTTP 状态码 */
    size_t body_size; /* 正文长度，不包含 '\0' */
} Device_http_response_t;

/* 启动异步 Wi-Fi 连接，仅调用一次；网络任务通过事件组等待结果并处理重连。 */
void Device_net_connect(void);

/*
 * 发起 HTTP/HTTPS GET 请求（携带 X-QW-Api-Key，支持 identity/gzip 解码）。
 * body 只返回正文，不包含响应头；成功返回 200 时正文写入 body 并以 '\0' 结尾，非 200 时仅返回状态码。
 * HTTP 状态码由 out_response 返回；缓冲区不足、超时或响应不完整时返回错误，不静默截断。
 * 每次调用自行建立和关闭连接，所有失败路径均释放资源。
 */
esp_err_t Device_net_http_get_data(const Device_http_request_t *request, char *date, size_t date_capacity, char *body, size_t body_capacity, Device_http_response_t *out_response);
                                   
esp_err_t Device_net_reconnect(void);
#endif /* DEVICE_NET_H */
