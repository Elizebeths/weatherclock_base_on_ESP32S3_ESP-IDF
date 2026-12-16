# ESP32-S3 Weather Clock

一台基于 **ESP32-S3、ESP-IDF 和 LVGL 9** 的触屏天气时钟。2.8 英寸彩屏上同时显示北京时间、室内外温湿度和温差。屏幕上的云朵「气象灵宠 · Bit-Companion」会随温湿度变换表情，轻点它还会跳起来。

[界面演示](#界面演示) · [硬件与接线](#硬件与接线) · [快速开始](#快速开始) · [常见问题](#常见问题) · [软件架构](#软件架构) · [配置与扩展](#配置与扩展)

<p align="center">
  <a href="Pic/实物图.png"><img src="Pic/实物图.png" width="384" alt="天气时钟实物，载板左上是 DHT20，左下是 ESP32-S3，右侧触屏显示武汉天气"></a>
  <br>
  <em>实物图为初代（旧版）UI 效果：室内 18.8 °C，室外 3 °C，屏幕上的「In +15.8° vs out」表示室内比室外暖 15.8 °C。</em>
</p>

## 界面演示

### 新版 UI（Apple 人机交互指南风格）

新版 UI 依据 **Apple 人机交互指南（Apple Human Interface Guidelines）** 使用 **Codex** 完成视觉与交互重构。以下演示动图基于本地 HTML 交互原型按 240 × 320 表盘比例模拟录制，对应布局、配色与交互已同步实现至固件 LVGL 9 界面。

<table>
  <tr>
    <th>场景与昼夜</th>
    <th>刷新与安抚</th>
    <th>离线重连与夜间</th>
  </tr>
  <tr>
    <td align="center"><img src="Pic/demo_apple_scenes.gif" width="220" alt="新版 UI 轻点云朵弹跳冒爱心，并随温湿度切换舒适、炎热、潮湿、寒冷与夜间星空场景"></td>
    <td align="center"><img src="Pic/demo_apple_refresh_angry.gif" width="220" alt="新版 UI 点击右下角刷新键更新天气，15 秒内连点 3 次惹怒云朵，轻点云朵安抚"></td>
    <td align="center"><img src="Pic/demo_apple_offline_night.gif" width="220" alt="新版 UI 断网时切换离线灰蓝天空并保留室外读数，点刷新键重连恢复，并展示夜间星空弯月模式"></td>
  </tr>
</table>

- **全中文气象表盘**：顶部展示定位城市、中文日期/星期与 Wi-Fi 状态；主视图采用等宽圆角数字时钟搭配秒数环形进度圈；中部为室内/室外半透明读数板及湿度进度条；底部展示室内外温差、同步状态与圆形玻璃刷新键。
- **情景天空与昼夜切换**：天空渐变、山脊云层与云朵表情会随室内外温湿度自动在**舒适、炎热、潮湿、寒冷、离线**间切换；固件按北京时间自动区分昼夜（默认 06:00–18:00 为日间太阳，其余时段自动切换为夜间星空与弯月）。
- **刷新与互动彩蛋**：室内温湿度由 DHT20 采集，室外实况来自和风天气（QWeather），默认每 **60 秒** 更新一次。点击右下角刷新键可手动刷新；同步成功后的 **15 秒** 内再点会跳过天气请求并提示「已是最新天气」，15 秒内**连点 3 次**会惹怒云朵（「轻点云朵哄哄它」），轻点云朵即可安抚。

### 旧版 UI 说明（初代深色卡片风格）

以下保留初代深色卡片英文界面的演示与说明，对应上方实物图展示的版本：

<table>
  <tr>
    <th>日常互动</th>
    <th>刷新与安抚</th>
    <th>网络异常</th>
  </tr>
  <tr>
    <td align="center"><img src="Pic/demo_pet_mood.gif" width="220" alt="云朵眨眼和弹跳，温湿度数字平滑滚动"></td>
    <td align="center"><img src="Pic/demo_refresh_angry.gif" width="220" alt="手动刷新天气，连续点击惹怒云朵，再轻点云朵安抚它"></td>
    <td align="center"><img src="Pic/demo_error_states.gif" width="220" alt="Wi-Fi 连接失败时云朵摇头，天气获取失败时弹跳告警"></td>
  </tr>
</table>

- 室内温湿度由 DHT20 采集，室外实况来自和风天气（QWeather），两者默认每 **60 秒** 各更新一次。
- 点底部的 `Refresh Weather` 可刷新天气并提前采样。同步成功后的 **15 秒** 内，如果 Wi-Fi 仍在线，再点按钮会跳过天气请求，只尝试更新室内读数。两次采样至少间隔 2 秒。
- 在这 15 秒内**连点 3 次刷新按钮**，云朵就会生气。轻点云朵可以安抚它。

## 硬件与接线

- [ESP32-S3 开发板](hardware/EPS32S3.jpg)
- [2.8 英寸电阻触控屏](hardware/触控屏50mm*81.7mm.jpg)，分辨率 240 × 320，显示控制器为 ILI9341，触控控制器兼容 XPT2046
- [DHT20 温湿度传感器](hardware/DHT20.jpg)，采用 I²C 接口
- 如需制作图中的载板，可参考 [PCB 工程](hardware/weatherclock-carrier/WeatherClock-Carrier.epro)、[底板图](hardware/weatherclock-carrier/底版.pdf) 和 [电源模块](hardware/电源模块.jpg)

下表按载板的 **H3（屏幕）** 和 **H4（传感器）** 排针顺序排列。接线时请对照[屏幕引脚图](Pic/引脚定义.jpg)和模组丝印。GPIO 编号来自 [board.h](components/BSP/CONFIG/board.h)。

> **供电提醒**　载板将屏幕 VCC 接到 5 V，DHT20 VIN 接到 3.3 V。更换屏幕前请确认模组支持该供电电压。GPIO 信号使用 3.3 V，各模块共地。

| 载板引脚 | 模组丝印 | 主控引脚或电源 | 用途 |
| --- | --- | --- | --- |
| H3-1 | `VCC` | `+5V` | 屏幕模组供电 |
| H3-2 | `GND` | `GND` | 地 |
| H3-3 | `CS` | GPIO15 | 显示片选 |
| H3-4 | `RESET` | GPIO6 | 屏幕复位 |
| H3-5 | `DC` | GPIO7 | 命令与数据切换 |
| H3-6 | `SDI(MOSI)` | GPIO5 | 主控向屏幕发送数据 |
| H3-7 | `SCK` | GPIO4 | 显示 SPI 时钟，10 MHz |
| H3-8 | `LED` | GPIO16 | 背光控制，默认高电平点亮 |
| H3-9 | `SDO(MISO)` | 留空 | 固件仅向屏幕写入数据 |
| H3-10 | `T_CLK` | GPIO12 | 触控 SPI 时钟，500 kHz |
| H3-11 | `T_CS` | GPIO17 | 触控片选 |
| H3-12 | `T_DIN` | GPIO14 | 主控向触控芯片发送数据 |
| H3-13 | `T_DO` | GPIO13 | 主控读取触控数据 |
| H3-14 | `T_IRQ` | GPIO18 | 按压检测，内部上拉、低电平有效 |
| H4-1 | `VIN` | `+3V3` | 传感器供电 |
| H4-2 | `GND` | `GND` | 地 |
| H4-3 | `SCL` | GPIO10 | I²C 时钟，100 kHz |
| H4-4 | `SDA` | GPIO11 | I²C 数据，DHT20 地址为 `0x38` |

显示和触控分别使用 `SPI3_HOST` 和 `SPI2_HOST`，DHT20 使用 I²C0。屏幕上独立的 4 个 SD 卡引脚可留空。

## 快速开始

准备好可联网的 **2.4 GHz Wi-Fi**、和风天气的 **API Host** 和 **API Key**。Wi-Fi 和城市都在编译时配置，当前界面不支持配网或切换城市。

### 1. 克隆项目

在已激活 **ESP-IDF 6.1.0** 环境的终端中运行以下命令。

```bash
git clone https://github.com/Elizebeths/weatherclock_base_on_ESP32S3_ESP-IDF.git
cd weatherclock_base_on_ESP32S3_ESP-IDF
```

仓库的 [sdkconfig](sdkconfig) 已选定 `esp32s3`，并启用了界面所需的 LVGL 字体和 HTTPS 根证书包。首次构建时，IDF Component Manager 会根据[组件清单](components/BSP/idf_component.yml)和[依赖锁定文件](dependencies.lock)下载 LVGL `9.6.0~1`、cJSON `1.7.19~2` 和 zlib `1.4.0`。

### 2. 配置和风天气

新建 `components/BSP/APP/net/qweather_local.h`，将下面两个占位值换成和风天气控制台分配的凭据。**Host 只填域名**，省略 `https://`、路径和末尾的斜杠。

```c
#ifndef QWEATHER_LOCAL_H
#define QWEATHER_LOCAL_H

#define QWEATHER_HOST    "your-api-host.qweatherapi.com"
#define QWEATHER_API_KEY "your-qweather-api-key"

#endif
```

### 3. 配置 Wi-Fi

编辑 [Device_net.h](components/BSP/DEVICES/net/Device_net.h) 中已有的两个宏，其他配置保持不变。

```c
#define ESP_WIFI_SSID "your-wifi-ssid"
#define ESP_WIFI_PASS "your-wifi-password"
```

> **提交前请检查凭据。** [`.gitignore`](.gitignore) 已忽略 `qweather_local.h`，但 Git 会跟踪 `Device_net.h`。请勿提交个人 Wi-Fi 名称和密码。

### 4. 更换城市（可选）

默认查询武汉，显示北京时间（UTC+8）。换城市时需要同时改两处。

在 [app_net.c](components/BSP/APP/net/app_net.c) 的 `request.url` 中按 **纬度/经度** 的顺序替换 `30.59/114.31`。

```c
.url = "https://" QWEATHER_HOST "/weather/v1/current/30.59/114.31",
```

再到 [app_display_theme.h](components/BSP/APP/display/app_display_theme.h) 中修改 `CLOCK_CITY`（默认为 `"武汉"`）。如果新城市包含当前内置字库未收录的汉字，需同步补充 [clock_fonts.c](components/BSP/APP/display/clock_fonts.c) 中的字形子集（旧版英文 UI 需在 `app_display.c` 中替换 `WUHAN` 和 `Updating Wuhan...`）。修改坐标不会自动更改显示时区。

### 5. 编译、烧录并查看串口

将 `YOUR_SERIAL_PORT` 替换为开发板的实际串口，例如 macOS 的 `/dev/cu.usbmodem101` 或 Linux 的 `/dev/ttyACM0`。按 `Ctrl+]` 退出串口监视器。

```bash
idf.py build
idf.py -p YOUR_SERIAL_PORT flash monitor
```

**每次上电后，首次成功获取天气时才会显示时间。** 室内温湿度可以先显示，此时屏幕会提示 `等待室外天气…`（旧版 UI 为 `Waiting weather...`）。校时后即使断网，时钟也会继续走时，室外卡片保留上一次有效读数。

| 串口日志中的关键字 | 运行状态 |
| --- | --- |
| `touch: LVGL pointer ready` | 触控输入已注册 |
| `sensor: T=` 和 `RH=` | 已读到室内温湿度 |
| `wifi station: got ip:` | Wi-Fi 已获取 IP 地址 |
| `app_net: QWeather HTTP=200` 后跟温度和湿度 | 天气数据和校时信息均已通过校验 |

## 常见问题

| 现象 | 排查方法 |
| --- | --- |
| 编译提示找不到 `qweather_local.h` | 确认已在 `components/BSP/APP/net/` 下创建凭据文件，文件名和扩展名与示例一致。 |
| 屏幕不亮或画面偏移 | 核对 H3 接线、[背光极性](components/BSP/CONFIG/board.h) 和 [面板分辨率与偏移](components/BSP/CONFIG/display_cfg.h)。 |
| 触控无响应或位置偏移 | 先核对 H3 的 10–14 脚，再查看 `touch` 日志中的 `z1`、`z2` 和 `level`。压力阈值和坐标校准见[配置与扩展](#配置与扩展)。 |
| `等待传感器…`（旧版 `Waiting sensor...`）或室内读数一直为 `--.-` | 查看 `sensor` 日志，检查 DHT20 供电、SCL（GPIO10）、SDA（GPIO11）和地址 `0x38`。 |
| `网络连接失败` / `离线`（旧版 `Wi-Fi Failed`），云朵摇头 | 核对 2.4 GHz 网络、SSID 和密码。默认认证门槛为 `WIFI_AUTH_WPA2_PSK`。 |
| `天气获取失败`（旧版 `Fetch Failed`），云朵告警 | 查看 `app_net` 日志。请求失败时先核对 Host、API Key 和网络。即使 HTTP 返回 200，天气 JSON 解析失败或缺少有效的 `Date` 响应头也会导致本次同步失败。 |

刷新失败后，后台默认等待 5 秒再试。想手动重试，可在 1 秒后点底部按钮。轻点云朵会结束告警动画，不会重新发起请求。

## 软件架构

[main.c](main/main.c) 调用 [app_init()](components/BSP/APP/app_main.c)，创建通信队列，异步启动 Wi-Fi，再启动三个 FreeRTOS 任务。

![FreeRTOS 任务、队列与硬件驱动之间的数据流](Pic/架构与数据流.drawio.svg)

| 任务 | 优先级 | 栈大小 | 职责 |
| --- | --- | --- | --- |
| `ui` | 3 | 8192 B | 读取最新数据，更新时钟、动画和触控，每轮调用 `lv_timer_handler()` 后延时约 10 ms |
| `sensor` | 2 | 3072 B | 读取 DHT20 并校验 CRC8，定时采样或由手动刷新提前唤醒 |
| `net` | 1 | 6144 B | 处理 Wi-Fi 重连、和风天气 HTTPS 请求、响应校验和失败重试 |

`sensor` 和 `net` 各用一个长度为 1 的队列，通过 `xQueueOverwrite` 写入最新有效数据。`ui` 读取队列时无需等待网络或传感器。事件组传递 Wi-Fi 和刷新状态，`s_refresh_lock` 保护跨任务共享的刷新结果和时间戳。

<details>
<summary>查看校时、传感器和显示驱动的实现细节</summary>

- [网络客户端](components/BSP/DEVICES/net/Device_net.c) 用 `X-QW-Api-Key` 鉴权，通过 mbedTLS 根证书包校验 HTTPS 连接，支持 gzip 解压。原始响应体上限为 4096 B，解码后的 JSON 缓冲区为 4096 B，含字符串结束符。
- [天气解析](components/BSP/APP/net/app_net.c) 同时校验气温、湿度和 HTTP `Date`。UI 从上次同步的 UTC 时间起，用 `esp_timer_get_time()` 计算经过的秒数，再加 8 小时显示北京时间。
- 如果 DHT20 初始化失败，[传感器模块](components/BSP/APP/sensor/app_sensor.c)会在下次采样时重试初始化。单次读取失败时，界面保留上次有效读数。
- [显示适配层](components/BSP/PORTS/display/lvgl_display.c) 使用 20 行 RGB565 局部缓冲区（9600 B），首帧绘制后点亮背光。[显示 SPI 驱动](components/BSP/PORTS/bus/spi_port.c) 通过 64 B 缓冲区分块同步发送，未启用 DMA。传输超时后，驱动会在复用缓冲区前回收未完成的事务。

</details>

<details>
<summary>查看目录结构</summary>

```text
.
├── main/main.c                     # 应用入口
├── components/BSP/
│   ├── APP/                        # 任务调度、界面、气象灵宠、采样和天气请求
│   ├── CONFIG/                     # 板级引脚、显示参数和任务配置
│   ├── DEVICES/                    # ILI9341、DHT20、Wi-Fi 和 HTTPS 驱动
│   ├── PORTS/                      # 总线、GPIO、系统及 LVGL 显示与触控适配
│   └── idf_component.yml           # 组件依赖声明
├── hardware/weatherclock-carrier/  # 载板 PCB 工程和底板图
├── Pic/                            # 实物图、新旧版 UI 交互演示、引脚图和架构图
├── sdkconfig                       # ESP-IDF 项目配置
├── dependencies.lock               # 依赖版本
└── partitions-16MiB.csv            # 可选分区表
```

</details>

## 配置与扩展

| 想调整的内容 | 代码入口 |
| --- | --- |
| 引脚、总线编号、背光极性和 DHT20 地址 | [board.h](components/BSP/CONFIG/board.h)，地址宏沿用 `BOARD_AHT20_I2C_ADDR7` |
| 采样、天气更新和重试周期 | [app_config.h](components/BSP/CONFIG/app_config.h) 中的 `APP_SENSOR_PERIOD_MS`、`APP_NET_PERIOD_MS` 和 `APP_NET_RETRY_MS` |
| 时区和手动刷新间隔 | [app_main.c](components/BSP/APP/app_main.c) 中的 `ui_task()`、`APP_WEATHER_FRESH_US` 和 `APP_REFRESH_RETRY_GUARD_US` |
| 界面布局、云朵动效、昼夜与配色 | [app_display.c](components/BSP/APP/display/app_display.c)、[app_display_pet.c](components/BSP/APP/display/app_display_pet.c)、[app_display_theme.h](components/BSP/APP/display/app_display_theme.h)、[sky_art.c](components/BSP/APP/display/sky_art.c) |
| 触控灵敏度和坐标校准 | [lvgl_touch.c](components/BSP/PORTS/display/lvgl_touch.c) 的 `touch_indev_read()` 在 `touch_level < 400` 时保留上次状态。`raw_left` / `raw_right` 对应 x = 20 / 219，`raw_top` / `raw_bottom` 对应 y = 20 / 299 |
| 屏幕尺寸与渲染缓冲区 | [display_cfg.h](components/BSP/CONFIG/display_cfg.h) 设置分辨率和偏移，实际缓冲行数由 [lvgl_display.c](components/BSP/PORTS/display/lvgl_display.c) 的 `DRAW_BUF_LINES` 控制 |

默认配置为 **2 MB Flash**、`partitions_singleapp_large.csv` 单应用分区，未启用 PSRAM。若开发板配备 16 MB Flash，可在 `idf.py menuconfig` 中将 Flash size 改为 `16 MB`，选择自定义分区表并填写 [`partitions-16MiB.csv`](partitions-16MiB.csv)。当前固件不挂载其中的 `vfs` 和 `storage` 分区，也未启用 OTA。

## 许可证

本项目采用 [GNU GPL v3](LICENSE) 许可证。
