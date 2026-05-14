# HeadTracker-Bridge

ESP32 无线接收桥，将 [HeadTracker](https://github.com/headtracker/HeadTracker) 的 BLE 头追数据转换为遥控器可用的信号，支持多种输出方式。

## 它解决什么问题

HeadTracker 主板通过 BLE 广播头部追踪的通道数据。但大多数遥控器不具备直接接收 BLE 的能力。HeadTracker-Bridge 作为中间桥梁，接收 BLE 数据并转换为遥控器能理解的协议输出。

```
┌──────────────┐     BLE      ┌───────────────────┐    PPM/CRSF/ESP-NOW    ┌──────────────┐
│  HeadTracker │ ──────────── │ HeadTracker-Bridge │ ────────────────────── │    遥控器     │
│   (头部传感)  │              │   (ESP32 接收桥)    │                        │  (教练口/TX)  │
└──────────────┘              └───────────────────┘                        └──────────────┘
```

## 与 HeadTracker 的连接（输入端）

Bridge 通过 BLE 自动扫描并连接附近的 HeadTracker 设备：

1. **自动配对** — 首次上电，如果周围只有一个 HeadTracker，自动连接并记住它
2. **多设备选择** — 如果扫描到多个 HeadTracker，通过 Web 界面手动选择目标设备
3. **自动重连** — 已配对设备断开后自动重连，支持记忆最多 4 个已知设备
4. **无需改动 HeadTracker 固件** — 只要 HeadTracker 开启了 BLE 输出即可，无需额外配置

连接成功后，Bridge 以 100 Hz 频率接收 8 通道数据。

## 与遥控器的连接（输出端）

根据你的硬件条件和使用场景，有三种方式将数据送入遥控器：

### 方式一：ESP-NOW 无线转发（仅限 ELRS，免接线）

> **注意：此方式仅适用于 ExpressLRS (ELRS) 系统。** 其他协议的遥控器（如 FrSky、Crossfire、FlySky 等）请使用下方的 PPM 教练口或 CRSF 有线方式。

Bridge 利用 ELRS TX 模块内置的 ESP Backpack 功能，通过 ESP-NOW 协议将通道数据无线发送给 TX 模块，由 TX 模块注入为 Trainer 输入通道。整个过程不需要任何物理连线。

**前提条件：**

- ELRS TX 模块固件版本 ≥ 3.x，且已启用 Backpack 功能
- TX 模块需在 ELRS Lua 脚本或 Web UI 中将 Backpack 模式设为启用
- 详细说明参考 ELRS 官方文档：[ExpressLRS Trainer Input](https://www.expresslrs.org/software/trainer-input/)

**配对流程：**

1. 在 ELRS TX 模块上进入 Backpack 绑定模式（通过 Lua 脚本：`Backpack` → `Bind`）
2. 将 Bridge 在 30 秒内快速重启 3 次，Bridge 进入绑定模式（LED 快闪）
3. 两端自动完成 ESP-NOW 配对，绑定成功后 Bridge 自动重启
4. 后续上电即自动连接，无需重复绑定
5. 绑定窗口超时时间为 2 分钟，超时未成功则自动退出绑定模式

**ELRS 端配置：**

绑定完成后，还需在 ELRS TX 端启用 Trainer 功能：
- 打开 ELRS Lua 脚本 → `Other Devices` → 选择你的 TX 模块
- 将 `Trainer` 设为 `On` 或指定通道映射
- 此时 TX 模块会将 Bridge 发来的通道数据作为教练输入混入发射通道

**适用场景：** 商品遥控器 + ELRS 外置 TX 模块（如 BetaFPV Nano TX、HappyModel ES24TX、AxisFlying Thor 等），完全无线，无需拆机接线。

### 方式二：CRSF 有线连接

通过 UART 输出标准 CRSF 协议帧（420000 baud, 8N1），可直接连接支持 CRSF 输入的设备。

**接线：**

| Bridge 引脚 | 连接目标 |
|-------------|---------|
| CRSF TX（ESP32-C3: GPIO 3, ESP32: GPIO 17） | 遥控器/模块的 CRSF RX |
| GND | GND |

**适用场景：** 遥控器或 TX 模块有 CRSF 输入接口，愿意接两根线换取最低延迟和最高精度（CRSF 支持 16 通道，分辨率优于 PPM）。

### 方式三：PPM 教练口（通用方案）

输出标准 PPM 信号（8 通道，帧周期 22.5ms），通过 3.5mm 教练线连接遥控器教练口。这是兼容性最广的方案，**适用于所有品牌和协议的遥控器**（FrSky、Radiomaster、FlySky、Futaba、JR 等），只要遥控器有 3.5mm 教练口即可。

**接线：**

准备一根 3.5mm 公头音频线，将 Bridge 的 PPM 输出引脚焊接到音频线：

| Bridge 引脚 | 3.5mm 插头 | 说明 |
|-------------|-----------|------|
| PPM OUT（ESP32-C3: GPIO 10, ESP32: GPIO 25） | Tip（尖端） | PPM 信号 |
| GND | Sleeve（根部） | 公共地 |

将 3.5mm 插头插入遥控器背面的教练口（Trainer Port），在遥控器中启用教练模式（Slave/Student 模式）即可接收通道数据。

**适用场景：** 非 ELRS 用户的首选方案。不挑遥控器品牌和协议，一根线解决问题。

### 输出方式对比

| | ESP-NOW 无线 | CRSF 有线 | PPM 教练口 |
|---|---------|------|-----|
| 接线 | 无 | 2 线 | 2 线（3.5mm） |
| 通道数 | 8 | 16 | 8 |
| 分辨率 | 取决于 ELRS 速率 | 11 bit | ~10 bit |
| 兼容性 | **仅 ELRS** | CRSF 设备 | **所有遥控器** |
| 延迟 | 中（WiFi 调度开销） | 低 | 低 |
| 适合谁 | ELRS 用户，追求无线简洁 | 有 CRSF 接口的设备 | 非 ELRS 用户，通用方案 |

输出模式（PPM / CRSF）通过 Web 界面切换。ESP-NOW 转发始终并行工作，不受 PPM/CRSF 选择影响——也就是说，你可以同时使用 ESP-NOW 无线 + PPM/CRSF 有线输出。

## 支持硬件

| 芯片 | PlatformIO 环境 | PPM 引脚 | CRSF TX 引脚 | LED | 按钮 |
|------|-----------------|----------|-------------|-----|------|
| ESP32-C3 | `esp32c3` | GPIO 10 | GPIO 3 | GPIO 8 (低有效) | GPIO 9 |
| ESP32 WROVER | `esp32` | GPIO 25 | GPIO 17 | GPIO 2 | GPIO 0 |
| ESP32 WROOM | `esp32wroom` | GPIO 25 | GPIO 17 | GPIO 2 | GPIO 0 |

所有引脚可通过 `idf.py menuconfig` → "HT Receiver Pin Configuration" 修改。

## 编译 & 烧录

### 环境要求

- [PlatformIO](https://platformio.org/) (CLI 或 VS Code / CLion 插件)
- ESP-IDF 框架（PlatformIO 自动拉取，无需手动安装）

### 命令

```bash
# 默认编译 ESP32-C3
pio run

# 指定目标芯片
pio run -e esp32wroom

# 编译并烧录
pio run -t upload

# 监视串口日志
pio device monitor
```

## Web 配置界面

上电后 Bridge 自动创建 Wi-Fi 热点：

- SSID: `XC-HT-XXXXXX`（后缀为设备 MAC 后 3 字节）
- 密码: `12345678`
- 访问地址: `10.0.0.1`

Web 界面功能：
- 扫描附近 HeadTracker 设备并绑定
- 切换输出模式（PPM / CRSF）
- 实时通道数据监视
- 查看 ESP-NOW Backpack 状态

## LED 状态指示

| LED 行为 | 含义 |
|----------|------|
| 快闪（2Hz） | 正在扫描 HeadTracker |
| 常亮 | 已连接，数据正常 |
| 慢闪（1Hz） | 已连接但数据丢失 |

## Failsafe 机制

- 500ms 无数据：LED 切换为数据丢失状态
- 2 秒无数据：所有通道自动回中（1500µs），防止舵机/模型失控

## 项目结构

```
├── main/
│   ├── main.c              # 入口与输出任务
│   ├── ble_client.*        # BLE GATT 客户端
│   ├── ble_scanner.*       # BLE 扫描与自动连接策略
│   ├── channel_store.*     # 通道数据存储与订阅
│   ├── frame_decoder.*     # BLE 帧解码
│   ├── ppm_output.*        # PPM 信号生成（RMT 外设）
│   ├── crsf_output.*       # CRSF UART 输出
│   ├── espnow_backpack.*   # ESP-NOW Backpack 转发
│   ├── config_manager.*    # NVS 配置持久化
│   ├── wifi_ap.*           # Wi-Fi AP
│   ├── http_server.*       # Web 配置服务器
│   ├── led_status.*        # LED 状态机
│   └── web/index.html      # Web 界面
├── platformio.ini          # PlatformIO 构建配置
├── partitions.csv          # Flash 分区表
└── sdkconfig.*             # ESP-IDF 各芯片配置
```

## 许可证

GPL-3.0
