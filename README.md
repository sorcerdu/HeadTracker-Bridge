# HeadTracker-Bridge

ESP32 无线接收桥，将 [HeadTracker](https://github.com/headtracker/HeadTracker) 的 BLE 头追数据转换为 PPM / CRSF 信号输出，用于连接遥控器教练口或模拟器。

## 功能

- BLE 接收 HeadTracker 通道数据（8 通道，100 Hz）
- 输出模式可选：PPM 或 CRSF（UART）
- ESP-NOW Backpack 转发，支持与 ExpressLRS TX 模块配对
- 内置 Wi-Fi AP + Web 配置界面（扫描/绑定设备、切换输出模式、通道监视）
- 自动重连已配对设备，支持最多 4 个已知设备
- Failsafe：2 秒无数据自动回中
- LED 状态指示（扫描 / 已连接 / 数据丢失）

## 支持硬件

| 芯片 | 环境名 | 默认 PPM 引脚 | 默认 CRSF TX 引脚 |
|------|--------|--------------|-------------------|
| ESP32-C3 | `esp32c3` | GPIO 10 | GPIO 3 |
| ESP32 (WROVER) | `esp32` | GPIO 25 | GPIO 17 |
| ESP32 (WROOM) | `esp32wroom` | GPIO 25 | GPIO 17 |

引脚可通过 `menuconfig` 修改。

## 快速开始

### 环境要求

- [PlatformIO](https://platformio.org/) (CLI 或 IDE 插件)
- ESP-IDF 框架（PlatformIO 自动拉取）

### 编译 & 烧录

```bash
# 默认编译 ESP32-C3
pio run

# 指定目标
pio run -e esp32wroom

# 烧录
pio run -t upload
```

### 使用

1. 上电后设备自动创建 Wi-Fi 热点 `HT-Bridge-XXXX`
2. 连接热点，浏览器访问 `192.168.4.1`
3. 在 Web 界面扫描并绑定你的 HeadTracker 设备
4. 选择输出模式（PPM / CRSF），连接到遥控器教练口

## 项目结构

```
main/
├── main.c              # 入口，初始化各模块并启动输出任务
├── ble_client.*        # BLE GATT 客户端，接收通道数据
├── ble_scanner.*       # BLE 扫描与自动连接策略
├── channel_store.*     # 通道数据存储与订阅分发
├── frame_decoder.*     # BLE 帧解码
├── ppm_output.*        # PPM 信号生成
├── crsf_output.*       # CRSF 协议输出
├── espnow_backpack.*   # ESP-NOW 转发至 ELRS TX
├── config_manager.*    # NVS 配置持久化
├── wifi_ap.*           # Wi-Fi AP 模式
├── http_server.*       # Web 配置服务器
├── led_status.*        # LED 状态指示
└── web/index.html      # Web 配置界面
```

## 许可证

GPL-3.0（与 HeadTracker 项目保持一致）
