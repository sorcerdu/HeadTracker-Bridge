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

- 你还没有完成绑定。Bridge 上电后 120 秒内连接 `XC-HT-XXXXXX`，打开 `10.0.0.1`，在 Web 页面点击"绑定 ESP-NOW"
- 确认 ELRS TX 模块已进入 Backpack Bind 模式
- 如果启动配置 AP 已经关闭，需要给 Bridge 重新上电并在 120 秒窗口内进入 Web 页面

### 绑定后状态显示 "Send Fail"

- 确认 TX Backpack 的 Wi-Fi 通道与 Bridge 一致（默认都是 channel 1）
- 确认 TX 模块 Backpack 功能已启用且未处于关闭状态
- 确认 HeadTracker 已连接且通道数据在 Web 页面中会随头动；当前固件会等 BLE 数据通道 ready 后才发送 ESP-NOW
- 尝试重新绑定

### ESP-NOW 频率显示 10 Hz 或 50 Hz 左右，正常吗？

- 正常。配置 AP 打开期间会优先保证 Web/BLE/ESP-NOW 共存稳定，ESP-NOW 主动降载到约 10 Hz
- 配置 AP 关闭后的飞行态会恢复高频转发，ESP32UE 复测中约为 50 Hz。详见 [ESP32UE 架构调整后复测日志](ESP-NOW%20转发性能复测日志%20—%20ESP32UE%20架构调整后.md)

## PPM / CRSF 相关

### PPM 接入遥控器没反应

- 确认接线正确：PPM 信号接 Tip，GND 接 Sleeve（不同遥控器可能不同，请查手册）
- 确认遥控器已启用教练模式（Trainer/Slave/Student）
- 确认 Bridge 输出模式设为 PPM（Web 界面查看）
- ESP32-WROOM-32UE 当前硬件版本不支持 PPM 输出，Web 页面会将 PPM 标记为不支持/只读

### CRSF 接入没有数据

- 确认 Bridge TX 连接到遥控器/模块的 RX
- 确认波特率匹配（Bridge 输出 420000 baud）
- 确认 Bridge 输出模式设为 CRSF

## 其他

### Web 界面打不开

- 确认已连接到 `XC-HT-XXXXXX` Wi-Fi 热点
- 确认访问地址是 `10.0.0.1`（不是 192.168.x.x）
- 配置 AP 只在上电后短暂开启；如果 120 秒内没有访问 Web 页面，AP 会自动关闭。重新上电后再连接热点
- 尝试清除浏览器缓存或换一个浏览器

### LED 一直快闪不停

- LED 快闪 = 正在扫描 HeadTracker。说明 BLE 未连接成功
- 参考上方"扫描不到 HeadTracker"排查
