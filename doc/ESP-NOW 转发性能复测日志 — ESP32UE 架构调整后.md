# ESP-NOW 转发性能复测日志 — ESP32UE 架构调整后

日期：2026-07-26

## 背景

上一版性能复盘文档《ESP-NOW 转发延迟优化 — 完整回顾》记录的最终结论是：在 ESP32 BLE + Wi-Fi 共存条件下，ESP-NOW 转发稳定值约为 27Hz，TX 平均间隔约 37ms，最大间隔约 80ms。

本轮针对 ESP32-WROOM-32UE 板型做了架构调整后，重新采集串口状态日志，并对 AP 打开和 AP 关闭两种状态分别分析。由于当前固件已经引入配置热点生命周期、BLE 数据通道 ready 门控、AP 打开期间 ESP-NOW 降载等策略，因此本次数据不能简单视为旧测试的重复，而是新架构下的实测结果。

## 本轮关键改动

1. BLE 连接状态拆分为 `connected` 和 `ready`。
   - GAP 连接成功不再代表可以开始转发。
   - 只有 FFF6 通道通知订阅成功后，才进入 `ble=ready`。
   - 在 `ble=setup` 阶段，ESP-NOW 转发保持暂停。

2. 配置 AP 打开时降低 ESP-NOW 发送压力。
   - AP 打开且 BLE ready 时，ESP-NOW 限制为约 10Hz。
   - AP 打开且 peer 不可用时，仅低频探测。
   - AP 关闭后恢复飞行态高频转发。

3. 状态日志增加 `ap` 和 `ble` 字段。
   - `ap=open/closed` 用于区分配置窗口和飞行态。
   - `ble=setup/ready` 用于区分 GATT 初始化阶段和数据通道可用阶段。

## 旧文档基准

| 指标 | 旧文档最终记录 |
|---|---:|
| ESP-NOW TX 频率 | 27Hz |
| TX 平均间隔 | 37ms |
| TX 最大间隔 | 80ms |
| >100ms 长尾 | 0 |
| BLE 接收频率 | 65-69Hz |
| ESP-NOW fail | 0 |

旧文档中的关键判断是：BLE + ESP-NOW 共存时，射频分时复用会把 ESP-NOW 稳定输出限制在约 25-30Hz。

## 本轮实测数据

### 配置 AP 打开期间

配置 AP 打开时，系统目标不是最大转发性能，而是保证 Web 页面、AP、BLE 初始化和 ESP-NOW 共存稳定。

代表性日志：

```text
ap=open ble=setup | ok=0 fail=0 | ble_rx=0Hz data=STALE | tx: n=0
BLE data path ready
ap=open ble=ready | ok=189 fail=0 | ble_rx=46Hz data=ok | tx: n=100 skip=400 avg=100ms max=101ms
```

统计结果：

| 指标 | AP 打开期间 |
|---|---:|
| BLE ready 前 ESP-NOW TX | 0 |
| BLE ready 后 ESP-NOW TX | 约 10Hz |
| TX 平均间隔 | 约 99-100ms |
| TX 最大间隔 | 约 100-101ms |
| BLE 接收频率 | 约 36-50Hz |
| ESP-NOW fail | 0 |

结论：AP 打开期间的降载策略生效。BLE GATT 初始化阶段没有被 ESP-NOW 抢占，配置窗口内也没有再出现此前的 AP/Web 打开导致 BLE 反复断连问题。

### 配置 AP 关闭后的飞行态

配置 AP 在启动窗口结束后关闭，只保留 STA 用于 ESP-NOW：

```text
Wi-Fi config AP disabled; STA remains active for ESP-NOW
Config AP closed after startup window timeout
```

AP 关闭后代表性日志：

```text
ap=closed ble=ready | ok=1528 fail=0 | ble_rx=51Hz data=ok | tx: n=440 skip=60 avg=22ms max=100ms
ap=closed ble=ready | ok=2940 fail=0 | ble_rx=52Hz data=ok | tx: n=496 skip=4 avg=20ms max=40ms
ap=closed ble=ready | ok=77646 fail=0 | ble_rx=59Hz data=ok | tx: n=500 skip=0 avg=19ms max=21ms
```

统计结果：

| 指标 | AP 关闭后的飞行态 |
|---|---:|
| ESP-NOW TX 频率 | 约 49.2Hz |
| TX 平均间隔 | 约 20.1ms |
| 常态最大间隔 | 约 39-40ms |
| 偶发最大间隔 | 最高约 139ms |
| BLE 接收频率 | 约 48-60Hz，长时段约 55Hz |
| ESP-NOW fail | 0 |
| 长时稳定性 | 可持续运行到 30 分钟以上，后续日志仍保持 50Hz 级别 |

## 相对旧文档的提升

以旧文档最终记录的 27Hz / 37ms 为基准，本轮 AP 关闭后的飞行态提升如下：

| 指标 | 旧文档 | 本轮飞行态 | 变化 |
|---|---:|---:|---:|
| ESP-NOW TX 频率 | 27Hz | 约 49.2Hz | 提升约 82% |
| TX 平均间隔 | 37ms | 约 20.1ms | 降低约 46% |
| TX 最大间隔常态 | 80ms | 约 39-40ms | 常态降低约 50% |
| ESP-NOW fail | 0 | 0 | 持平 |
| BLE 接收频率 | 65-69Hz | 约 48-60Hz | 低于旧记录，但稳定 |

本轮最重要的提升不是 AP 打开期间的 10Hz，而是 AP 关闭后的飞行态已经接近 50Hz。旧文档中“ESP-NOW 稳定输出约 27Hz”的结论，在当前 ESP32UE 板型和新调度策略下已经不再成立。

## 长时间断联现象

在后续长时间运行日志中，系统曾经在约 6848s 后出现 BLE 侧掉线和重连失败：

```text
ble_scanner: Reconnecting to known device
Disconnected, reason=574
ap=closed ble=setup | ble_rx=0Hz data=STALE | tx: n=0
Connected, handle=0
Service discovery error: 7
Disconnected, reason=520
```

该现象发生前，Bridge 侧状态长期保持：

```text
ap=closed ble=ready | fail=0 | ble_rx=45-63Hz | tx: n=496-498 avg=20ms max=39-40ms
```

因此当前判断是：这次长时间断联不像 AP/Web 或 ESP-NOW 发送压力造成，原因更可能在 BLE 发射端，包括但不限于发射端供电、休眠、重启、BLE 外设端长时间运行稳定性、重连后的 GATT 服务可用性等。该问题需要后续结合 BLE 发射端代码继续排查。

## 当前结论

1. 本轮架构调整后，配置 AP 打开期间系统以稳定性优先，ESP-NOW 被限制在约 10Hz。
2. AP 关闭后，飞行态 ESP-NOW 可恢复到接近 50Hz，平均发送间隔约 20ms。
3. 相比旧文档记录的 27Hz，飞行态输出频率提升约 82%，平均间隔降低约 46%。
4. ESP-NOW 发送失败保持为 0，说明当前无线输出链路本身稳定。
5. 后续需要单独排查 BLE 发射端长时间运行后的断联和重连失败问题。

