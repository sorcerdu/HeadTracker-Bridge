# HeadTracker-Bridge

[![ESP32](https://img.shields.io/badge/ESP32-C3%20%7C%20WROOM%20%7C%20WROVER-blue)](https://www.espressif.com/) [![ESP-IDF](https://img.shields.io/badge/framework-ESP--IDF-green)](https://docs.espressif.com/projects/esp-idf/) [![PlatformIO](https://img.shields.io/badge/PlatformIO-build-orange)](https://platformio.org/) [![ELRS Backpack](https://img.shields.io/badge/ELRS-Backpack%20ESP--NOW-yellow)](https://www.expresslrs.org/) [![License](https://img.shields.io/badge/license-GPL--3.0-lightgrey)](LICENSE)

ESP32 无线接收桥，将 [HeadTracker](https://github.com/headtracker/HeadTracker) 的 BLE 头追数据转换为遥控器可用的信号。支持 ESP-NOW 无线 / CRSF / PPM 三种输出方式。

![HeadTracker-Bridge overview](doc/assets/readme/overview.svg)

## Quick Start

1. 给 Bridge 刷入固件（`pio run -t upload`，非 C3 板卡使用 `pio run -e esp32wroom -t upload`）
2. 上电，等待 LED 快闪（正在扫描 HeadTracker）
3. 上电后默认进入飞行态，同时短暂开启配置 Wi-Fi 窗口
4. 需要配置时，手机/电脑连接 Wi-Fi `XC-HT-XXXXXX`，密码 `12345678`
5. 浏览器打开 `10.0.0.1`，确认 BLE 状态为 "已连接"，通道条随头动
6. 确认输出方式（ESP-NOW 无线链路始终启用；PPM / CRSF 为本机输出模式），完成遥控器侧接入

**成功判据：**
- ✅ LED 常亮
- ✅ Web 显示 "已连接"，通道条随头部运动
- ✅ ESP-NOW 用户：状态为 "发送中"
- ✅ PPM/CRSF 用户：遥控器通道监视器中对应通道随头动

## Features

- **BLE 自动连接**：自动扫描 HeadTracker，支持多设备选择和最多 4 个已知设备记忆
- **ELRS 无线头追**：通过 ESP-NOW Backpack 发送 Pan/Tilt/Roll 三轴头追数据
- **有线协议输出**：支持 CRSF UART 和 PPM 教练口，覆盖 ELRS 与非 ELRS 使用场景
- **Web 配置界面**：上电后 120 秒内连接 `XC-HT-XXXXXX` 并访问 `10.0.0.1` 即可配置；无人访问或页面离开后会自动关闭 AP
- **链路状态监视**：页面展示 BLE 输入 → 中继器 → ESP-NOW 输出的完整转发状态，并显示项目版本号
- **Failsafe 回中**：数据丢失后自动回中，降低失控风险

## 项目背景

本项目是基于 [HeadTracker](https://github.com/headtracker/HeadTracker) 的扩展方案。HeadTracker 本身已经是一个比较成熟的头部追踪方案，支持有线和（准）无线头追。本项目在此基础上做了两件事：

1. **基于 ELRS 实现真正的无线头追** — 原方案的"无线"仍需在遥控器端外挂一个同型号开发板作为接收端，而本方案利用 ELRS TX 模块内置的 ESP Backpack，通过 ESP-NOW 直接将数据注入发射链路，无需任何额外硬件
2. **为非 ELRS 用户提供低成本无线接收端** — 原方案需要两块相同的板子（一块做发射、一块做接收），本方案仅需一块廉价 ESP32 即可完成接收与协议转换

### 前置依赖

本项目依赖 HeadTracker 项目作为头追数据源，因此你需要先完成或购买一套 HeadTracker 硬件。

关于 HeadTracker 方案的组装和使用，推荐参考 LicardoFPV 的视频介绍：[BiliBili 视频](https://www.bilibili.com/video/BV1YYSaY5E3A/)，以及他在嘉立创开源的硬件方案：[嘉立创开源地址](https://oshwhub.com/l1cardo/fpv-tou-zhui)。

### 硬件准备清单

| 你需要 | 说明 |
|--------|------|
| HeadTracker 主板（已刷固件、BLE 输出已开启） | 头追数据源，本项目不包含 |
| ESP32-C3 或 ESP32 开发板 × 1 | 运行 Bridge 固件 |
| USB 线 / 电池 | 给 Bridge 供电（即使 ESP-NOW 无线方案，Bridge 本身仍需独立供电） |
| 3.5mm 公头音频线（仅 PPM 方案） | 连接遥控器教练口 |
| 杜邦线 2 根（仅 CRSF 方案） | 连接 CRSF TX + GND |
| ELRS TX 模块（仅 ESP-NOW 方案） | 需支持 Backpack 功能 |

### 确认 HeadTracker 已就绪

在使用 Bridge 之前，确保 HeadTracker 正在 BLE 广播：

- 手机 BLE 扫描工具（如 nRF Connect）能看到名为 `HeadTracker` 的设备
- 或者：Bridge 上电后 Web 界面的设备列表中能扫描到它

如果扫描不到，请检查 HeadTracker 固件中 BLE 输出是否已启用（在 HeadTracker GUI 的 "Hardware" → "Bluetooth" 中设置）。

### 关于 Pan 轴漂移问题

HeadTracker 原项目存在 Pan 轴漂移的问题。我已经修复了该问题并提交了 MR，在正式合并之前可以使用我的分支：[sorcerdu/HeadTracker](https://github.com/sorcerdu/HeadTracker)。如果你不介意漂移问题，也可以直接使用原版固件。

## 它解决什么问题

HeadTracker 主板通过 BLE 广播头部追踪的通道数据。但大多数遥控器不具备直接接收 BLE 的能力。HeadTracker-Bridge 作为中间桥梁，接收 BLE 数据并转换为遥控器能理解的协议输出。

```mermaid
graph LR
    HT["HeadTracker<br/>(头部传感)"] -- BLE --> Bridge["HeadTracker-Bridge<br/>(ESP32 接收桥)"]
    Bridge -- "ESP-NOW<br/>(无线, 仅ELRS)" --> TX["ELRS TX 模块"]
    Bridge -- "CRSF<br/>(有线 UART)" --> RC1["遥控器/TX 模块"]
    Bridge -- "PPM<br/>(教练口 3.5mm)" --> RC2["遥控器"]
```

## 与 HeadTracker 的连接（输入端）

Bridge 通过 BLE 自动扫描并连接附近的 HeadTracker 设备：

1. **自动配对** — 首次上电，如果周围只有一个 HeadTracker，自动连接并记住它
2. **多设备选择** — 如果扫描到多个 HeadTracker，通过 Web 界面手动选择目标设备
3. **自动重连** — 已配对设备断开后自动重连，支持记忆最多 4 个已知设备
4. **无需改动 HeadTracker 固件** — 只要 HeadTracker 开启了 BLE 输出即可，无需额外配置

连接成功后，Bridge 接收 8 通道数据。HeadTracker 标称输出约 100 Hz；实际频率受 BLE/Wi-Fi 共存调度影响，也会随配置 AP 是否打开而变化。当前 ESP32UE 架构下，配置 AP 关闭后的飞行态 ESP-NOW 输出约 50 Hz，BLE 接收约 48–60 Hz；配置 AP 打开期间会优先保证 Web/BLE/ESP-NOW 共存稳定，ESP-NOW 主动降载到约 10 Hz。详细测试数据参见 [ESP-NOW 转发性能复测日志 — ESP32UE 架构调整后](doc/ESP-NOW%20转发性能复测日志%20—%20ESP32UE%20架构调整后.md)。

## 与遥控器的连接（输出端）

根据你的硬件条件和使用场景，有三种方式将数据送入遥控器：

**我该选哪种方式？**

| 你的情况 | 推荐方案 | 接线 |
|----------|---------|------|
| ELRS TX（支持 Backpack），想完全无线 | **ESP-NOW** | 无 |
| 遥控器/TX 模块有 CRSF 输入口 | **CRSF 有线** | 2 线 |
| 非 ELRS 遥控器，有 3.5mm 教练口 | **PPM 教练口** | 1 根音频线 |

### 方式一：ESP-NOW 无线转发（仅限 ELRS，免接线）

> **注意：此方式仅适用于 ExpressLRS (ELRS) 系统。** 其他协议的遥控器（如 FrSky、Crossfire、FlySky 等）请使用下方的 PPM 教练口或 CRSF 有线方式。

Bridge 利用 ELRS TX 模块内置的 ESP Backpack 功能，通过 ESP-NOW 协议将头追三轴数据（Pan/Tilt/Roll）以 MSP `SET_PTR` 指令无线发送给 TX 模块，由 TX 模块注入为 Head Tracking 输入。整个过程不需要任何物理连线。

**前提条件：**

- ELRS TX 模块固件版本 ≥ 3.x，且已启用 Backpack 功能
- TX 模块需在 ELRS Lua 脚本或 Web UI 中将 Backpack 模式设为启用
- 详细说明参考 ELRS 官方文档：[ExpressLRS Trainer Input](https://www.expresslrs.org/software/trainer-input/)

**配对流程：**

1. Bridge 上电后 120 秒内连接其配置 Wi-Fi 并打开 `10.0.0.1`
2. 在 ELRS TX 模块上进入 Backpack 绑定模式（通过 Lua 脚本：`Backpack` → `Bind`）
3. 回到 Bridge Web 页面，点击 "绑定 ESP-NOW" 打开 ESP-NOW 绑定窗口（可通过 Web 界面 ESP-NOW 状态显示 "绑定中" 或串口日志 "Entering binding mode" 确认）
4. 两端自动完成 ESP-NOW 配对，绑定成功后 Bridge 会短暂延迟并自动重启
5. 后续上电即自动连接，无需重复绑定
6. 绑定窗口超时时间为 2 分钟，超时未成功则自动退出绑定模式

> **Wi-Fi 通道限制：** Bridge 的 AP 和 ESP-NOW 固定使用 Wi-Fi channel 1（ELRS Backpack 默认通道）。如果你的 TX Backpack 修改过通道，需在代码中同步修改 `ESPNOW_WIFI_CHANNEL`。

**ELRS 端配置：**

绑定完成后，还需在 ELRS TX 端启用头追功能。V3.x 和 V4 的配置方式不同：

- **ELRS V4（推荐）：** Lua 脚本 → Backpack → `HT Enable` 设为 On，配置 `HT Start Channel`
- **ELRS V3.x：** 绑定后数据直接覆盖发射通道，无需额外配置（部分固件需在 Lua 中将 Trainer 设为 On）

详细步骤和两种版本的差异参见 [ELRS 配置指南](doc/ELRS配置指南.md)。

**适用场景：** ELRS TX / 支持 Backpack 的 TX 模块（如 BetaFPV Nano TX、HappyModel ES24TX、AxisFlying Thor 等），完全无线，无需拆机接线。

### 方式二：CRSF 有线连接

通过 UART 输出标准 CRSF 协议帧（420000 baud, 8N1），可直接连接支持 CRSF 输入的设备。

**接线：**

| Bridge 引脚 | 连接目标 |
|-------------|---------|
| CRSF TX（ESP32-C3: GPIO 3, ESP32: GPIO 17） | 遥控器/模块的 CRSF RX |
| GND | GND |

![CRSF wiring](doc/assets/readme/crsf-wiring.svg)

**适用场景：** 遥控器或 TX 模块有 CRSF 输入接口，愿意接两根线换取最低延迟和最高精度。CRSF 帧格式支持 16 通道，当前 Bridge 将 HeadTracker 的 8 通道数据填入前 8 通道，其余通道输出回中值（1500µs），分辨率 11 bit，优于 PPM。

> **注意：** ESP32 GPIO 为 3.3V 逻辑电平，接线时必须共地。不要将遥控器 5V 信号直接连接到 ESP32 GPIO。

### 方式三：PPM 教练口（通用方案）

输出标准 PPM 信号（8 通道，帧周期 22.5ms），通过 3.5mm 教练线连接遥控器教练口。这是兼容性最广的方案，**适用于所有品牌和协议的遥控器**（FrSky、Radiomaster、FlySky、Futaba、JR 等），只要遥控器有 3.5mm 教练口即可。

**接线：**

准备一根 3.5mm 公头音频线，将 Bridge 的 PPM 输出引脚焊接到音频线：

| Bridge 引脚 | 3.5mm 插头 | 说明 |
|-------------|-----------|------|
| PPM OUT（ESP32-C3: GPIO 10, ESP32: GPIO 25） | Tip（尖端） | PPM 信号 |
| GND | Sleeve（根部） | 公共地 |

![PPM wiring](doc/assets/readme/ppm-wiring.svg)

将 3.5mm 插头插入遥控器背面的教练口（Trainer Port），在遥控器中启用教练模式（Slave/Student 模式）即可接收通道数据。

**适用场景：** 非 ELRS 用户的首选方案。不挑遥控器品牌和协议，一根线解决问题。

> **注意：** ESP32 GPIO 为 3.3V 逻辑电平，PPM 信号线与遥控器必须共地。不同遥控器 3.5mm 教练口的 Tip/Sleeve 定义可能不同，接线前请核对你遥控器的手册。

### 输出方式对比

| | ESP-NOW 无线 | CRSF 有线 | PPM 教练口 |
|---|---------|------|-----|
| 接线 | 无 | 2 线 | 2 线（3.5mm） |
| 数据内容 | 3 轴 PTR（Pan/Tilt/Roll） | 8 通道（CRSF 帧 16 通道，后 8 回中） | 8 通道 |
| 分辨率 | CRSF 11 bit（经 ELRS 链路） | 11 bit | ~10 bit |
| 兼容性 | **仅 ELRS** | CRSF 设备 | **所有遥控器** |
| 输出节奏 | 中（Wi-Fi 调度 + 共存开销；AP 关闭飞行态约 50 Hz，AP 打开约 10 Hz） | 低 | 低 |
| 适合谁 | ELRS 用户，追求无线简洁 | 有 CRSF 接口的设备 | 非 ELRS 用户，通用方案 |

输出模式（PPM / CRSF）通过 Web 界面切换，保存后设备自动重启生效（PPM/CRSF 仅在启动时初始化）。ESP-NOW / ELRS Backpack 无线输出始终并行工作，不受 PPM/CRSF 选择影响。对于 ESP32-WROOM-32UE 当前硬件版本，PPM 会在 Web 页面中保留展示，但标记为不支持并以只读状态呈现，实际输出固定使用 CRSF / ESP-NOW。

> **关于 ESP-NOW 通道数据说明：** ESP-NOW 通过 ELRS Backpack SET_PTR 协议发送 3 轴头追数据（Pan/Tilt/Roll），这是 ELRS Head Tracking 的标准接口，不同于 PPM/CRSF 的完整 8 通道输出。如果你需要完整 8 通道数据输出，请使用 PPM 教练口或 CRSF 有线方式。

## 支持硬件

| 芯片 | PlatformIO 环境 | PPM 引脚 | CRSF TX 引脚 | LED |
|------|-----------------|----------|-------------|-----|
| ESP32-C3 | `esp32c3` | GPIO 10 | GPIO 3 | GPIO 8 (低有效) |
| ESP32 WROVER | `esp32` | GPIO 25 | GPIO 17 | GPIO 2 |
| ESP32 WROOM | `esp32wroom` | GPIO 25 | GPIO 17 | GPIO 2 |
| ESP32-WROOM-32UE | `esp32ue` | 不支持 | GPIO 17 | GPIO 2 |

所有引脚可通过 `pio run -e <env> -t menuconfig` → "HT Receiver Pin Configuration" 修改。

> **ESP32-WROOM-32UE 说明：** 当前外置天线版本以 CRSF 有线输出和 ESP-NOW 无线输出为目标，Web 页面仍会显示 PPM 能力位，便于理解完整功能边界，但不会允许切换到 PPM。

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

# ESP32-WROOM-32UE / 外置天线版本
pio run -e esp32ue

# 编译并烧录
pio run -t upload

# 监视串口日志
pio device monitor
```

## Web 配置界面

Bridge 默认进入飞行态，同时在上电后短暂开启配置 Wi-Fi。若 120 秒内没有访问 Web 页面，配置 AP 会自动关闭，只保留 STA 用于 ESP-NOW；若页面已打开，则在 HTTP 请求停止 120 秒后关闭 AP。ESP-NOW 绑定窗口需要在配置页面中手动开启，绑定期间 AP 不会自动关闭。AP 关闭后不影响已绑定的 ESP-NOW 飞行输出。

启动配置窗口内 Bridge 创建 Wi-Fi 热点：

- SSID: `XC-HT-XXXXXX`（后缀为设备 MAC 后 3 字节）
- 密码: `12345678`
- 访问地址: `10.0.0.1`

Web 界面功能：
- 扫描附近 HeadTracker 设备并绑定
- 忘记当前 HeadTracker 设备，并回到用户选择流程
- 切换本机输出模式（支持 PPM 的硬件显示 PPM / CRSF；ESP32-WROOM-32UE 显示 PPM 为不支持/只读），保存后设备自动重启生效
- 重置中心点（通过 BLE 发送校准指令）
- 手动开启 ESP-NOW Backpack 绑定窗口
- 查看 BLE 输入、中继器和 ESP-NOW 输出的链路状态
- 实时通道数据监视（默认显示通道 1–3，可展开查看通道 4–8）
- 查看项目版本号（版本值来自顶层 `CMakeLists.txt` 的 `PROJECT_VER`）

### 配置热点与 ESP-NOW 共存

配置 AP 和 ESP-NOW 固定工作在同一 Wi-Fi 通道。为了避免配置窗口影响 BLE 初始化和 Web 可访问性，Bridge 会先等 BLE GATT 通知订阅完成，日志出现 `ble=ready` 后才允许 ESP-NOW 发送；只有 GAP 连接成功但还在服务发现/订阅阶段时，日志会显示 `ble=setup`，此时 ESP-NOW 暂停。

配置 AP 打开期间，Bridge 会主动降低 ESP-NOW 发送压力：若近期有 ESP-NOW ACK，按约 100ms 周期发送（约 10 Hz）；若没有 ACK，则按约 1 秒周期低频探测。配置 AP 关闭后进入纯飞行态，恢复高频转发。串口状态日志会包含 `ap=open/closed`、`ble=setup/ready`、`skip`、`in_flight` 等字段，便于判断当前 AP 生命周期、BLE 数据通道和发送背压状态。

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

<details>
<summary>展开查看源码结构</summary>

```
├── main/
│   ├── main.c              # 入口与输出任务
│   ├── ble_client.*        # BLE GATT 客户端
│   ├── ble_scanner.*       # BLE 扫描与自动连接策略
│   ├── ble_connect_gate.*  # BLE 自动/手动连接互斥保护
│   ├── ble_device_memory.* # 已知 HeadTracker 设备记忆
│   ├── ble_gatt_helpers.*  # BLE GATT 发现与订阅辅助逻辑
│   ├── channel_store.*     # 通道数据存储与订阅
│   ├── frame_decoder.*     # BLE 帧解码
│   ├── ppm_output.*        # PPM 信号生成（GPTimer 硬件定时）
│   ├── crsf_output.*       # CRSF UART 输出
│   ├── espnow_backpack.*   # ESP-NOW Backpack 转发
│   ├── espnow_status.*     # ESP-NOW 状态文案与日志辅助
│   ├── espnow_tx_*.h       # ESP-NOW 发送节流与背压策略
│   ├── config_ap_lifecycle.* # 配置 AP 启动窗口与空闲关闭策略
│   ├── config_manager.*    # NVS 配置持久化
│   ├── output_*.h/c        # 输出能力、时序与 failsafe 保护
│   ├── relay_status.*      # Web 链路状态推导
│   ├── wifi_ap.*           # Wi-Fi AP
│   ├── http_server.*       # Web 配置服务器
│   ├── led_status.*        # LED 状态机
│   └── web/index.html      # Web 界面
├── test/                   # 可用 host cc 编译的策略/状态单元测试
├── platformio.ini          # PlatformIO 构建配置
├── partitions.csv          # Flash 分区表
└── sdkconfig.*             # ESP-IDF 各芯片配置
```

</details>

## 更多文档

- [ESP-NOW 转发延迟优化 — 完整回顾](doc/ESP-NOW%20转发延迟优化%20—%20完整回顾.md) — 早期性能测试数据与优化过程
- [ESP-NOW 转发性能复测日志 — ESP32UE 架构调整后](doc/ESP-NOW%20转发性能复测日志%20—%20ESP32UE%20架构调整后.md) — 当前架构下 AP 打开/关闭两种状态的复测数据
- [ELRS 配置指南](doc/ELRS配置指南.md) — ELRS Backpack + EdgeTX 端的详细配置步骤
- [常见问题 FAQ](doc/FAQ.md) — 常见故障排查

## 许可证

GPL-3.0
