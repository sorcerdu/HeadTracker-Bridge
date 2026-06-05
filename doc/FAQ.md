# 常见问题 FAQ

## BLE 相关

### 扫描不到 HeadTracker

- 确认 HeadTracker 已上电且 BLE 输出已启用（HeadTracker GUI → Hardware → Bluetooth）
- 确认 Bridge 和 HeadTracker 距离在 10 米以内
- 尝试重启 Bridge，等待 LED 快闪（扫描中）
- 用手机 BLE 扫描工具（如 nRF Connect）验证 HeadTracker 是否在广播

### BLE Connected 但通道不动

- 确认 HeadTracker 固件中通道映射已配置（至少 Tilt/Roll/Pan 输出到前 3 通道）
- 在 Web 界面观察通道原始值是否有变化，可能是校准问题导致变化量太小
- 尝试在 Web 界面点击"重置中心点"

## ESP-NOW 相关

### ESP-NOW 状态一直显示 "No Peer"

- 你还没有完成绑定。在 30 秒内快速重启 Bridge 3 次进入绑定模式
- 确认 ELRS TX 模块已进入 Backpack Bind 模式

### 绑定后状态显示 "Send Fail"

- 确认 TX Backpack 的 Wi-Fi 通道与 Bridge 一致（默认都是 channel 1）
- 确认 TX 模块 Backpack 功能已启用且未处于关闭状态
- 尝试重新绑定

### ESP-NOW 频率只有 ~27 Hz，正常吗？

- 正常。这是 ESP32 单天线 BLE + Wi-Fi 共存的物理限制。详见 [延迟优化文档](ESP-NOW%20转发延迟优化%20—%20完整回顾.md)
- 对于头追场景（人头运动带宽 ~10 Hz），27 Hz 是足够的

## PPM / CRSF 相关

### PPM 接入遥控器没反应

- 确认接线正确：PPM 信号接 Tip，GND 接 Sleeve（不同遥控器可能不同，请查手册）
- 确认遥控器已启用教练模式（Trainer/Slave/Student）
- 确认 Bridge 输出模式设为 PPM（Web 界面查看）

### CRSF 接入没有数据

- 确认 Bridge TX 连接到遥控器/模块的 RX
- 确认波特率匹配（Bridge 输出 420000 baud）
- 确认 Bridge 输出模式设为 CRSF

## 其他

### Web 界面打不开

- 确认已连接到 `XC-HT-XXXXXX` Wi-Fi 热点
- 确认访问地址是 `10.0.0.1`（不是 192.168.x.x）
- 尝试清除浏览器缓存或换一个浏览器

### LED 一直快闪不停

- LED 快闪 = 正在扫描 HeadTracker。说明 BLE 未连接成功
- 参考上方"扫描不到 HeadTracker"排查
