#ifndef APP_NET_H
#define APP_NET_H
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef struct
{
    const char *city; /* 例如 Wuhan */
    uint32_t timeout_ms;
} App_weather_request_t;

/* 一次成功响应的完整快照，通过队列复制给显示任务。 */
typedef struct
{
    int temp_c;
    uint8_t humi_rh;
    time_t utc;
    int64_t synced_at_us;
} app_net_sample_t;

/* 历史天气文本拉取接口声明（已由 app_net_update() 替代，当前无实现）。 */
esp_err_t app_net_data_fetch(const App_weather_request_t *request, char *text, size_t text_capacity, size_t *out_text_size);

/* 启动异步 Wi-Fi 连接（不等待联网），由 app_init() 在启动阶段调用一次。 */
void app_net_init(void);
/* 以下接口由网络任务调用；请求、状态码及字段均有效才写入 out，失败时保留调用方旧数据。 */
bool app_net_update(app_net_sample_t *out);

void app_net_reconnect(void);

#endif