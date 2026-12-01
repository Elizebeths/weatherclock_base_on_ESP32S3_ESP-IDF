#ifndef APP_DISPLAY_H
#define APP_DISPLAY_H

#include "sensor/sensor.h"
#include "net/app_net.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 仅在 UI 任务中调用。 */
void app_display_init(void);

/* NULL 表示尚无数据；已有内容继续保留。 */
void app_display_poll(const sensor_sample_t *indoor,
                      const app_net_sample_t *outdoor,
                      const struct tm *clock);

void ui_init(void);
#ifdef __cplusplus
}
#endif

#endif