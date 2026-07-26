#include "relay_status.h"

relay_status_view_t relay_status_derive(bool ble_connected,
                                        bool ble_stale,
                                        espnow_state_t espnow_state)
{
    if (!ble_connected) {
        return (relay_status_view_t){
            .state = RELAY_STATE_WAITING_BLE,
            .code = "waiting_ble",
            .label = "等待头追设备",
            .input = "未连接",
            .relay = "等待输入",
            .output = espnow_state == ESPNOW_STATE_NO_PEER ? "未绑定" : "待命",
            .action = "请打开头追设备，或在下方设备列表中选择要连接的头追。",
        };
    }

    if (ble_stale) {
        return (relay_status_view_t){
            .state = RELAY_STATE_INPUT_STALE,
            .code = "input_stale",
            .label = "输入中断",
            .input = "数据丢失",
            .relay = "暂停转发",
            .output = espnow_state == ESPNOW_STATE_NO_PEER ? "未绑定" : "待命",
            .action = "请检查头追设备电源、距离或蓝牙连接状态。",
        };
    }

    switch (espnow_state) {
        case ESPNOW_STATE_NO_PEER:
            return (relay_status_view_t){
                .state = RELAY_STATE_WAITING_PEER,
                .code = "waiting_peer",
                .label = "等待接收端绑定",
                .input = "接收中",
                .relay = "等待输出",
                .output = "未绑定",
                .action = "请让接收端进入绑定状态，然后点击绑定 ESP-NOW。",
            };
        case ESPNOW_STATE_BINDING:
            return (relay_status_view_t){
                .state = RELAY_STATE_BINDING,
                .code = "binding",
                .label = "正在绑定接收端",
                .input = "接收中",
                .relay = "绑定中",
                .output = "等待接收端",
                .action = "正在等待接收端绑定，保持接收端处于绑定状态。",
            };
        case ESPNOW_STATE_SEND_FAIL:
            return (relay_status_view_t){
                .state = RELAY_STATE_OUTPUT_ERROR,
                .code = "output_error",
                .label = "输出异常",
                .input = "接收中",
                .relay = "转发受阻",
                .output = "发送失败",
                .action = "请检查接收端供电、距离，必要时重新绑定 ESP-NOW。",
            };
        case ESPNOW_STATE_SENDING:
            return (relay_status_view_t){
                .state = RELAY_STATE_FORWARDING,
                .code = "forwarding",
                .label = "正在转发",
                .input = "接收中",
                .relay = "转发中",
                .output = "发送中",
                .action = "链路就绪，可以保持当前页面或离开配置页。",
            };
        default:
            return (relay_status_view_t){
                .state = RELAY_STATE_OUTPUT_ERROR,
                .code = "unknown",
                .label = "链路异常",
                .input = "接收中",
                .relay = "状态未知",
                .output = "未知",
                .action = "请刷新页面或重启中继器后再检查链路状态。",
            };
    }
}
