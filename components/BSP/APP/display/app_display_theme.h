#ifndef APP_DISPLAY_THEME_H
#define APP_DISPLAY_THEME_H

/* 前五种场景与天空调色表顺序相同。等候与请求失败有独立的云朵表情。 */
typedef enum
{
    CLOCK_MILD = 0,
    CLOCK_HOT,
    CLOCK_HUMID,
    CLOCK_COLD,
    CLOCK_OFFLINE,
    CLOCK_WAIT,
    CLOCK_FAILED,
} clock_theme_t;

#define CLOCK_CITY          "武汉"
#define CLOCK_DAY_START     6
#define CLOCK_NIGHT_START   18
#define CLOCK_TEXT          0xFFFFFFU
#define CLOCK_SUBTEXT       0xE1EFFFU
#define CLOCK_DROP          0xB6E6FFU
#define CLOCK_TRACK_START   0x67CDFFU
#define CLOCK_TRACK_END     0xC4EEFFU
#define CLOCK_ANGRY_MS      2400U

#endif
