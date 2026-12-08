/** @file app_main.h
 *  @brief L3 应用装配：创建数据队列及显示、传感器、网络任务。
 */
#ifndef APP_MAIN_H
#define APP_MAIN_H
#include <stdbool.h>
#include <stdint.h>

/** @brief 刷新失败原因分类（当前仅区分 Wi-Fi 连接失败与天气数据获取失败）。 */
typedef enum
{
    APP_REFRESH_ERR_NONE = 0,
    APP_REFRESH_ERR_WIFI_FAIL,
    APP_REFRESH_ERR_DATA_FAIL,
} app_refresh_err_t;

/** @brief 手动点击刷新按钮的即时响应结果。 */
typedef enum
{
    APP_REFRESH_REQ_STARTED = 0, /* 已触发真正的网络刷新请求 */
    APP_REFRESH_REQ_IN_PROGRESS, /* 当前已在刷新中，沿用在途请求 */
    APP_REFRESH_REQ_FRESH,       /* 天气数据仍在新鲜窗口内，免打外网 */
    APP_REFRESH_REQ_DEBOUNCED,   /* 失败后极短防连点保护期内 */
} app_refresh_req_result_t;

/** @brief 刷新运行态与最近一次结束结果快照（供 UI 任务轮询消费）。 */
typedef struct
{
    bool wifi_connected;        /* Wi-Fi 是否已连接并获取 IP */
    bool wifi_failed;           /* Wi-Fi 未连接且处于失败态 */
    bool in_progress;           /* 当前是否正在执行重连或网络拉取 */
    bool is_fresh;              /* 天气数据是否仍处于新鲜窗口内 */
    bool last_manual;           /* 最近一次结束的刷新是否由手动点击触发 */
    uint32_t event_seq;         /* 每次刷新结束（成功或失败）递增的序号 */
    app_refresh_err_t last_err; /* 最近一次刷新结束的结果 */
} app_refresh_status_t;

/** @brief 启动应用，仅由 app_main() 调用一次；初始化网络并创建任务，显示与传感器由各自任务初始化。 */
void app_init(void);

app_refresh_req_result_t app_request_refresh(void);
bool app_refresh_in_progress(void);
void app_get_refresh_status(app_refresh_status_t *out);

#endif /* APP_MAIN_H */
