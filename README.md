# ESP32-S3 Weather Clock

基于 **ESP32-S3 + ESP-IDF + LVGL 9** 的触控天气时钟项目，采用 FreeRTOS 多任务架构，在 2.8 英寸 ILI9341 电阻触控彩屏上实时呈现时间、室内 DHT20 温湿度、和风天气（QWeather）室外实况以及可交互的「气象灵宠 · Bit-Companion」桌面界面。

代码按 `APP`（应用业务）、`DEVICES`（设备驱动）、`PORTS`（硬件与系统适配）和 `CONFIG`（板级与参数配置）分层，便于修改接线、更换外设或扩展交互。

## 界面演示

<table>
  <tr>
    <td align="center"><img src="Pic/demo_pet_mood.gif" width="220" alt="日常微动效与情绪联动"></td>
    <td align="center"><img src="Pic/demo_refresh_angry.gif" width="220" alt="手动刷新与生气彩蛋"></td>
    <td align="center"><img src="Pic/demo_error_states.gif" width="220" alt="异常状态差异化反馈"></td>
  </tr>
  <tr>
    <td align="center"><b>日常微动效与情绪联动</b><br>待机眨眼、戳一戳、温湿度变色与数字滚动</td>
    <td align="center"><b>手动刷新与生气/安抚彩蛋</b><br>同步动画、新鲜期 3 连点怒态与戳宠安抚</td>
    <td align="center"><b>异常状态差异化反馈</b><br>Wi-Fi 失联摇头叹气 vs. 拉取失败弹跳告警</td>
  </tr>
</table>

## 核心功能

- **多任务异步架构**：应用层拆分为 `ui`、`sensor`、`net` 三个 FreeRTOS 任务，通过单元素覆盖队列（`xQueueOverwrite`）和事件组协同，网络请求与传感器采集不会阻塞界面动画与触控响应。
- **LVGL 9 交互界面（「气象灵宠 · Bit-Companion」）**：
  - 采用纯几何拼装的云朵小宠（零图片资产、极低局部重绘开销），支持呼吸浮动、待机眨眼、数字与湿度条平滑过渡以及室内外温差摘要。
  - **情绪联动**：根据室内外温湿度自动切换待机、舒适、炎热、偏冷/干燥、潮湿等配色与表情气泡。
  - **电阻触控互动**：轻戳小宠可触发开心弹跳或安抚退出异常/生气状态；点击底部按钮可手动刷新天气并顺手触发本地采样。
  - **防刷限流与彩蛋**：同步成功后进入 15 秒数据新鲜期，新鲜期内点击刷新免发外网请求，15 秒内连点 3 次触发「小宠生气」彩蛋；失败后仅保留 1 秒防误触保护，支持随时重试。
  - **差异化异常反馈**：自动区分 Wi-Fi 连接失败（珊瑚红摇头叹气）与天气接口拉取失败（琥珀橙弹跳告警）。
- **和风天气 HTTPS 数据源**：Wi-Fi STA 模式联网，使用 `esp_http_client` + `mbedtls`（启用完整根证书包）发起 HTTPS 请求，通过 `X-QW-Api-Key` 鉴权，支持 `gzip` 响应解压（`zlib`）与 `cJSON` 严格字段校验；默认每 60 秒自动更新，失败后 5 秒重试。
- **本地独立走时**：从 HTTPS 响应头 `Date` 同步 UTC 时间，并以 `esp_timer` 单调时钟实时补偿经过的秒数，固定换算为北京时间（UTC+8），支持日期、星期、时分秒逐秒刷新与冒号呼吸闪烁。
- **室内温湿度采集**：通过 I²C 读取 DHT20 传感器，默认每 60 秒采样一次（支持手动刷新提前唤醒，带 2 秒最小间隔保护），启用 CRC8 校验并在读取异常时支持运行期自动重新初始化。
- **硬件载板设计**：仓库附带各模块参考图以及载板 PCB 工程（`hardware/weatherclock-carrier/`）。

## 硬件与接线

### 主要硬件

- ESP32-S3 开发板
- 2.8 英寸、240 × 320 SPI 电阻触控屏模组（显示控制器 **ILI9341**，触控控制器 **XPT2046** 兼容）
- DHT20 I²C 温湿度传感器（7 位地址 `0x38`；代码中部分宏沿用 `AHT20` 命名）
- 可访问互联网的 2.4 GHz Wi-Fi

### 引脚定义

显示、电阻触控与传感器接线统一定义在 `components/BSP/CONFIG/board.h`，触控初始化与 LVGL 指针输入注册位于 `components/BSP/PORTS/display/lvgl_touch.c`。表中编号均为 ESP32-S3 GPIO 编号：

| 外设 | 引脚丝印或信号 | ESP32-S3 GPIO | 说明 |
| --- | --- | --- | --- |
| LCD 显示 | `VCC` / `GND` | `3V3` / `GND` | 供电电压以实际模组规格为准，各模块需共地 |
| LCD 显示 | `SCK` | GPIO4 | 显示 SPI 时钟（`BOARD_SPI_LCD_INDEX = 2`，对应 `SPI3_HOST`） |
| LCD 显示 | `SDI(MOSI)` | GPIO5 | 显示 SPI 数据输出 |
| LCD 显示 | `RESET` | GPIO6 | 屏幕硬件复位 |
| LCD 显示 | `DC` | GPIO7 | 命令/数据选择 |
| LCD 显示 | `CS` | GPIO15 | 屏幕片选 |
| LCD 显示 | `LED` | GPIO16 | 背光控制，默认高电平点亮（`BOARD_TFT_BL_ACTIVE_HIGH = 1`） |
| LCD 显示 | `SDO(MISO)` | 留空（`-1`） | 当前仅向屏幕写入数据 |
| 电阻触控 | `T_CLK` | GPIO12 | 触控 SPI 时钟（`BOARD_SPI_TOUCH_INDEX = 1`，对应 `SPI2_HOST`，500 kHz） |
| 电阻触控 | `T_DO` (MISO) | GPIO13 | 触控 SPI 数据输入 |
| 电阻触控 | `T_DIN` (MOSI) | GPIO14 | 触控 SPI 数据输出 |
| 电阻触控 | `T_CS` | GPIO17 | 触控片选 |
| 电阻触控 | `T_IRQ` | GPIO18 | 触控按压中断输入（内部上拉，低电平有效） |
| DHT20 | `SCL` | GPIO10 | I²C0 时钟（100 kHz） |
| DHT20 | `SDA` | GPIO11 | I²C0 数据 |
| 板载外设（预留） | LED / BOOT 按键 | GPIO2 / GPIO0 | 驱动保留在 `APP/LED` 与 `APP/KEY`，当前主流程未启用 |

屏幕自带的 SD 卡座引脚（`SD_SCK`、`SD_MISO`、`SD_MOSI`、`SD_CS`）当前未启用，可留空。所有 GPIO 均为 3.3 V 电平。载板与模块参考资料见 `hardware/` 及 [引脚定义.jpg](Pic/引脚定义.jpg)。

## 开发环境与依赖

- **ESP-IDF**：当前 `sdkconfig` 由 **ESP-IDF 6.1.0** 生成，目标芯片为 `esp32s3`。建议使用相同或相近版本构建。
- **托管组件依赖**（`components/BSP/idf_component.yml`，构建时由 IDF Component Manager 自动拉取）：
  - `lvgl/lvgl` (`==9.6.0~1`)
  - `espressif/cjson` (`^1.7.19`)
  - `espressif/zlib` (`^1.4`)
- **Flash 与分区配置**：当前 `sdkconfig` 配置为 **2 MB Flash**、`partitions_singleapp_large.csv`（大单应用分区）、**未启用 PSRAM**，并启用了 mbedTLS 默认完整根证书包（用于 HTTPS 校验）。仓库附带可选的 `partitions-16MiB.csv`，当前默认未启用。

## 配置说明

### 1. 和风天气 API 凭据（编译必需）

为避免密钥提交到仓库，`components/BSP/APP/net/qweather_local.h` 已被 `.gitignore` 忽略。克隆代码后需**手动新建该文件**，填入你在和风天气控制台获取的专属 API Host 与 API Key：

```c
#ifndef QWEATHER_LOCAL_H
#define QWEATHER_LOCAL_H

#define QWEATHER_HOST    "your-api-host.qweatherapi.com"
#define QWEATHER_API_KEY "your-qweather-api-key"

#endif
```

### 2. Wi-Fi 连接信息

编辑 `components/BSP/DEVICES/net/Device_net.h`：

```c
#define ESP_WIFI_SSID "your-wifi-ssid"
#define ESP_WIFI_PASS "your-wifi-password"
#define ESP_MAXIMUM_RETRY 5
```

当前为源码编译期配置，尚未提供配网页面。

### 3. 位置、城市名与时区

- **天气查询坐标**：编辑 `components/BSP/APP/net/app_net.c` 中的 `request.url`，将经纬度替换为目标城市（默认 `30.59/114.31` 对应武汉）：
  ```c
  .url = "https://" QWEATHER_HOST "/weather/v1/current/30.59/114.31",
  ```
- **界面城市名称**：顶部状态栏与刷新提示中的城市名目前位于 `components/BSP/APP/display/app_display.c`（如 `WUHAN`、`Updating Wuhan...`），切换城市时请同步修改。
- **时区**：`app_init()` 将系统时区固定为 `UTC0`，`ui_task()` 在渲染时统一偏移 `+8 * 3600` 秒显示北京时间，暂未实现动态时区或夏令时配置。

### 4. 触控校准与运行参数

- **触控校准**：若不同批次触控屏出现点击偏移或灵敏度差异，可调整 `components/BSP/PORTS/display/lvgl_touch.c` 中 `touch_indev_read()` 的压力阈值（默认 `touch_level < 400` 忽略）及四边原始 ADC 映射值（`raw_left` / `raw_right` / `raw_top` / `raw_bottom`）。
- **常用配置文件**：

| 文件 | 配置内容 |
| --- | --- |
| `components/BSP/CONFIG/board.h` | 显示 SPI、触控 SPI/IRQ、I²C 引脚、控制器编号、背光极性与传感器地址 |
| `components/BSP/CONFIG/display_cfg.h` | 屏幕分辨率（240 × 320）与面板显存偏移 |
| `components/BSP/CONFIG/app_config.h` | SPI（10 MHz）/ I²C（100 kHz）频率、DHT20 时序、采样周期（60 s）、网络更新周期（60 s）、重试周期（5 s）及任务栈/优先级 |
| `components/BSP/PORTS/display/lvgl_display.c` | LVGL 部分渲染缓冲区大小（默认 20 行，即 `240 × 20 × 2 = 9600 B`） |

## 编译与烧录

先进入已激活 ESP-IDF 环境的终端（例如执行本机 ESP-IDF 目录下的 `export.sh`），完成上述和风天气凭据与 Wi-Fi 配置后运行：

```bash
git clone https://github.com/Elizebeths/weatherclock_base_on_ESP32S3_ESP-IDF.git
cd weatherclock_base_on_ESP32S3_ESP-IDF

# 1. 创建 components/BSP/APP/net/qweather_local.h
# 2. 按需修改 Device_net.h（Wi-Fi）、app_net.c（经纬度）和 board.h（接线）
idf.py build
idf.py -p YOUR_SERIAL_PORT flash monitor
```

串口名请按本机实际设备替换（例如 macOS 的 `/dev/cu.usbmodem...` 或 Linux 的 `/dev/ttyACM0`），监视器按 `Ctrl+]` 退出。

如需使用附带的 16 MiB 分区表，请先确认开发板实际 Flash 容量为 16 MB，再通过 `idf.py menuconfig` 将 Flash size 改为 `16 MB`，并将分区表设为 Custom partition table（填写 `partitions-16MiB.csv`）。当前固件未启用 OTA，也未挂载数据分区。

## 软件架构与运行机制

![ESP32-S3 天气时钟 — FreeRTOS 多任务架构与跨任务数据流](Pic/架构与数据流.drawio.svg)

`main/main.c` 仅调用 `app_init()`，由 `components/BSP/APP/app_main.c` 完成通信队列初始化、异步启动 Wi-Fi，并创建 3 个 FreeRTOS 任务：

| 任务 | 优先级 | 栈大小 | 职责 |
| --- | --- | --- | --- |
| `ui` | 3 | 8192 B | 初始化 LVGL 显示与 XPT2046 触控输入；每 10 ms 非阻塞读取最新传感器/网络快照、基于单调时钟推进本地时间并驱动 `lv_timer_handler()` |
| `sensor` | 2 | 3072 B | 初始化并周期性读取 DHT20（默认 60 s），通过 `xQueueOverwrite` 发布最新有效读数；支持手动刷新经 `xTaskNotifyGive` 提前唤醒（带 2 s 保护） |
| `net` | 1 | 6144 B | 等待 Wi-Fi 事件组或手动刷新位，处理断线重连、和风天气 HTTPS 拉取与错误归因，并通过队列和状态锁将结果快照与刷新状态同步给 UI 任务 |

跨任务协作与底层驱动关键实现约定：

- **跨任务通信**：`s_sensor_queue` 与 `s_net_queue` 均为长度 1 的覆盖队列（`xQueueOverwrite` / 非阻塞读）；`s_wifi_event_group` 负责协调 `WIFI_CONNECTED_BIT`、`WIFI_FAIL_BIT`、`APP_NET_REFRESH_BIT` 与 `APP_NET_FETCHING_BIT`；`s_refresh_lock`（`portMUX`）保护 15 s 新鲜窗、1 s 失败防抖、2 s 传感器唤醒保护与刷新事件序号。
- **UI 分层与显示/触控链路**：`APP/display/` 拆分为 `app_display.c`（主界面布局、时间与温湿度/湿度条更新协调）、`app_display_pet.c/.h`（灵宠状态机、情绪与异常动效）和 `app_display_theme.h`（配色 Token）。渲染链路为 `app_display` → LVGL 9（20 行局部渲染缓冲）→ `lvgl_display.c`（RGB565 字节交换，并统一调用 `lvgl_touch_init()` 注册 XPT2046 指针输入）→ `lcd_dev` / `panel_ili9341` → `spi_port`。首帧渲染完成后再点亮背光，避免上电花屏。
- **SPI 同步传输与超时恢复**：显示 SPI 当前禁用 DMA，使用 64 B 常驻中转缓冲分块同步发送；若某次事务超时，驱动层在下一次发送或切换 CS/DC 前调用 `spi_port_wait_idle()` 回收未完成事务，避免缓冲区复用冲突。
- **传感器自愈**：`dht20_init()` 内部负责初始化 I²C 与首次上电等待；运行中若初始化失败，`app_sensor_poll()` 会在后续周期自动重试初始化。

## 目录结构

```text
.
├── CMakeLists.txt                   # ESP-IDF 工程入口
├── CMakePresets.json                # 开发与生产构建预设
├── sdkconfig                        # ESP32-S3 工程配置（含 LVGL 与 mbedTLS 选项）
├── dependencies.lock                # IDF Component Manager 依赖锁定文件
├── partitions-16MiB.csv             # 可选 16 MiB 分区表（当前未启用）
├── Pic/
│   ├── demo_*.gif                   # README 界面演示 GIF
│   ├── 架构与数据流.drawio.svg       # FreeRTOS 多任务架构与跨任务数据流图
│   └── 引脚定义.jpg                  # 接线引脚参考图
├── hardware/
│   ├── weatherclock-carrier/        # 载板 PCB 工程（.epro）与机械底板图
│   └── *.jpg                        # 开发板、屏幕、传感器与电源模块实物图
├── main/
│   └── main.c                       # app_main() 入口
└── components/
    ├── BSP/
    │   ├── idf_component.yml        # LVGL / cJSON / zlib 组件依赖声明
    │   ├── APP/                     # 应用层（任务编排、UI/灵宠/主题、传感器、网络、预留 LED/KEY）
    │   ├── CONFIG/                  # 板级引脚、显示几何与运行参数配置
    │   ├── DEVICES/                 # 设备层（ILI9341 面板、DHT20 驱动、Wi-Fi/HTTPS 客户端）
    │   └── PORTS/                   # 平台适配层（SPI/I2C/GPIO/OS/时间及 LVGL 显示/触控桥接）
    └── Middlewares/                 # 中间件预留目录
```

## 调试提示与当前限制

- **编译报错找不到 `qweather_local.h`**：该文件不随仓库分发，请先按「配置说明」在 `components/BSP/APP/net/` 下手动创建。
- **屏幕不亮或画面偏移**：核对 `board.h` 的 LCD 接线与背光极性（`BOARD_TFT_BL_ACTIVE_HIGH`），以及 `display_cfg.h` 中的分辨率和面板偏移。
- **触控无响应或位置不准**：核对 `T_CLK`、`T_DO`、`T_DIN`、`T_CS`、`T_IRQ` 接线（GPIO12/13/14/17/18），结合串口 `touch` 日志检查 `z1`/`z2`/`level` 数值并微调 `components/BSP/PORTS/display/lvgl_touch.c` 中的校准参数。
- **天气拉取失败**：确认 2.4 GHz Wi-Fi 连通性、和风天气专属 Host 与 API Key 有效、响应体未超出 4096 B 缓冲上限，且 `sdkconfig` 中已开启 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE`。
- **室内温湿度显示占位符**：查看串口 `sensor` 日志，确认 DHT20 供电、I²C（GPIO10/11）接线及 `0x38` 地址。
- **当前限制**：
  - Wi-Fi、和风天气凭据与查询经纬度为编译期硬编码配置，暂不支持配网或界面切换城市；
  - 显示 SPI 仍采用 64 B 缓冲同步 FIFO 传输，尚未启用异步 DMA 刷屏；
  - `display_cfg.h` 中仍保留部分迁移 LVGL 前的旧刷新宏定义（如 `DISPLAY_STRIP_LINES`），实际局部缓冲由 `lvgl_display.c` 控制；
  - 板载 LED 与 BOOT 按键模块未接入当前交互流程。

## 许可证

仓库包含 [GNU GPL v3](LICENSE) 许可证，使用与分发请遵守相应条款。
