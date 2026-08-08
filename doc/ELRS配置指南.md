# ELRS 配置指南

本文档说明如何在 ELRS TX 模块 + EdgeTX 遥控器上配置头追输入。

ELRS V3.x 和 V4 都支持接收 Bridge 的头追数据，但工作方式和可配置性不同。请根据你的固件版本对号入座。

## 先选你的路径

| 你的 ELRS 版本 | 推荐路径 | 是否能在 EdgeTX 里看到头追输入 | 适合场景 |
|---|---|---|---|
| V4 + Backpack 1.5.2+ + EdgeTX 2.11+ | `HT Start Channel = EdgeTX` | 可以 | 需要在 EdgeTX 中混控、限幅、调试 |
| V4 | `HT Start Channel = AuxX` | 不可以 | 直接把头追输出到飞控/云台通道 |
| V3.x | 固件内置通道覆盖 | 不可以 | 旧版本可用，配置能力有限 |

```mermaid
flowchart LR
    B["HeadTracker-Bridge<br/>ESP-NOW SET_PTR"] --> BP["ELRS TX Backpack"]
    BP --> V4A["V4: HT Start Channel = EdgeTX"]
    BP --> V4B["V4: HT Start Channel = AuxX"]
    BP --> V3["V3.x: 固件内置覆盖"]
    V4A --> ETX["EdgeTX Trainer / Mixes"]
    V4B --> RF["直接发射到接收端通道"]
    V3 --> RF
```

## 绑定步骤（V3 / V4 通用）

| 步骤 | 操作 | 成功表现 |
|---|---|---|
| 1 | Bridge 上电后 120 秒内连接配置 Wi-Fi `XC-HT-XXXXXX`，浏览器打开 `10.0.0.1` | Web 配置页面可访问 |
| 2 | 遥控器进入 ELRS Lua 脚本，选择 `Backpack` → `Bind` | TX Backpack 进入绑定等待状态 |
| 3 | 回到 Bridge Web 页面，点击 `绑定 ESP-NOW` | Web ESP-NOW 状态显示 `Binding`，或串口日志出现 `Entering binding mode` |
| 4 | 等待两端自动完成绑定 | Bridge 短暂延迟后自动重启 |
| 5 | 重新打开 Bridge Web 界面 | HeadTracker 连接并开始发送后，ESP-NOW 状态显示 `Sending`，串口日志显示 peer MAC |

绑定窗口持续 2 分钟，超时未成功会自动退出绑定模式。绑定期间配置 AP 不会因为空闲自动关闭；绑定完成后，后续上电不需要重复绑定。

> **旧版说明：** 早期方案曾通过快速断电/上电进入绑定流程。当前固件已经改为 Web 页面手动开启 ESP-NOW 绑定窗口，操作更直观，也避免误触发。

## ELRS V4 配置（推荐）

### 版本要求

| 项目 | 最低版本 |
|------|---------|
| ELRS TX 固件 | V4.0 |
| TX Backpack 固件 | 1.5.2 |
| EdgeTX | 2.11 |

V4 提供了完整的 Lua 配置界面（`HT Enable`、`HT Start Channel`），以及将头追数据回传 EdgeTX 作为 Trainer 输入的能力。

### Lua 脚本设置

1. 打开 ELRS Lua 脚本 → `> Backpack`
2. 确认 Backpack 已开启（`On`）
3. 将 `HT Enable` 设为 `On`
4. 设置 `HT Start Channel`（见下方两种路径）

### V4 两种路径

| 路径 | Lua 设置 | EdgeTX 设置 | 验证位置 | 适合场景 |
|---|---|---|---|---|
| 直接通道覆盖 | `HT Start Channel = AuxX` | 无需额外配置 | 飞控 Receiver Tab / 云台响应 | 简单、低延迟，飞控直接读取 Aux 通道 |
| EdgeTX Trainer 混控 | `HT Start Channel = EdgeTX` | Trainer Mode 设为 `Master/CRSF`，Mixes 使用 `TR1`/`TR2`/`TR3` | EdgeTX Channel Monitor | 需要混控、限幅、通道映射或遥控器侧调试 |

**直接通道覆盖示例：**

1. 在 Lua 中将 `HT Start Channel` 设为你想用的起始通道（如 `Aux6` = 通道 10 起）
2. Bridge 的 3 轴数据（Pan/Tilt/Roll）会直接覆盖通道 10、11、12
3. 数据绕过 EdgeTX 混控直接发射，EdgeTX Channel Monitor 不会显示变化

**EdgeTX Trainer 混控示例：**

1. 在 Lua 中将 `HT Start Channel` 设为 `EdgeTX`
2. EdgeTX → Model Setup → Trainer → Mode 设为 `Master/CRSF`
3. 在 Mixes 中将 `TR1`、`TR2`、`TR3` 作为源映射到你需要的输出通道

> **通道数量提醒：** 直接覆盖高位 Aux 通道时，确保当前 Packet Rate 和 Switch Mode 能发送足够多的通道（如 12ch 或 16/2 模式）。

## ELRS V3.x 配置

### 版本要求

| 项目 | 最低版本 |
|------|---------|
| ELRS TX 固件 | 3.0 |
| TX Backpack 固件 | 随 ELRS 3.x 一起刷入 |

### 工作方式

V3.x 的 Backpack 已经能接收 Bridge 的头追数据。配对完成后，数据直接覆盖 TX 模块发射的通道——行为类似 V4 的"直接通道覆盖"路径，但没有 Lua 脚本中的 `HT Enable` / `HT Start Channel` 配置界面。

### 设置

V3.x 不需要额外的 Lua 配置。绑定成功后数据即开始注入。

如果你的 TX 模块 Lua 脚本中有 `Other Devices` → TX 模块 → `Trainer` 选项，将其设为 `On`。

### 局限性

- 没有 `HT Enable` 开关，无法在 Lua 中临时关闭头追
- 没有 `HT Start Channel` 配置，通道覆盖位置由 Backpack 固件决定
- **不支持 EdgeTX Trainer 回传**——数据直接覆盖发射通道，不经过 EdgeTX 混控，EdgeTX Channel Monitor 中看不到头追数据的变化
- 灵活性有限，无法在 EdgeTX 中做限幅或混控

> **升级建议：** V3.x 能用，但可配置性和可观测性有限。如果条件允许，建议升级到 ELRS V4 + Backpack 1.5.2 以获得完整的配置界面和 EdgeTX Trainer 回传能力。

## 验证

不同版本和路径的验证方式不同，不要只盯着 EdgeTX Channel Monitor。

| 路径 | EdgeTX Channel Monitor | 正确验证方式 |
|---|---|---|
| V4 EdgeTX Trainer | 会显示变化 | 看 `TR1`/`TR2`/`TR3` 或最终混控输出 |
| V4 直接通道覆盖 | 不会显示头追变化 | 在飞控端（如 Betaflight Receiver Tab）看对应通道，或观察云台响应 |
| V3.x 直接覆盖 | 不会显示头追变化 | 在飞控端看通道变化，或观察云台响应 |

排查顺序：

1. 确认 Bridge Web 界面 BLE 状态为已连接，通道条会随头动
2. 确认 Bridge Web 界面 ESP-NOW 状态为 `Sending`
3. 如果状态还不是 `Sending`，看串口日志：`ble=setup` 表示 BLE 仅完成 GAP 连接，Bridge 仍在等待 GATT 通知订阅；出现 `ble=ready` 后才会放行 ESP-NOW 发送
4. 确认 TX Backpack 已启用，且绑定成功
5. V4 检查 `HT Enable` / `HT Start Channel`
6. 检查通道模式是否发送了足够多的通道
7. 到飞控端或云台端确认实际输出

## 运行状态说明

Bridge 默认进入飞行态，同时在上电后提供一个 120 秒配置 AP 窗口。配置页面无人访问时 AP 会自动关闭；页面保持打开时 AP 保持开启；绑定 ESP-NOW 时 AP 也会保持开启。

配置 AP 打开期间，Bridge 为了保证 Web 页面、BLE 初始化和 ESP-NOW 共存稳定，会降低 ESP-NOW 发送压力：BLE 还在 `setup` 阶段时暂停 ESP-NOW；BLE `ready` 后，若近期有 ESP-NOW ACK，按约 100ms 周期发送；若没有 ACK，则按约 1 秒周期低频探测。AP 关闭后的飞行态会恢复高频转发，ESP32UE 复测中约为 50 Hz。

## Wi-Fi 通道说明

Bridge 固定使用 Wi-Fi channel 1（ELRS Backpack 默认通道）。如果你的 TX Backpack 使用了非默认通道，需要修改 Bridge 代码中 `wifi_ap.c` 的 `ESPNOW_WIFI_CHANNEL` 宏并重新编译。

## 参考链接

- [ELRS 官方 Trainer Input 文档](https://www.expresslrs.org/software/trainer-input/)
- [ELRS TX Backpack 设置](https://www.expresslrs.org/hardware/backpack/backpack-tx-setup/)
