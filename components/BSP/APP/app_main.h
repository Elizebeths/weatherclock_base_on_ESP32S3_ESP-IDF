/** @file app_main.h
 *  @brief L3 应用装配：创建数据队列及显示、传感器、网络任务。
 */
#ifndef APP_MAIN_H
#define APP_MAIN_H
#include <stdbool.h>

/** @brief 启动应用，仅由 app_main() 调用一次；各任务自行初始化所属模块。 */
void app_init(void);

void app_request_refresh(void);
bool app_refresh_in_progress(void);

#endif /* APP_MAIN_H */
