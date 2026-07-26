#include <assert.h>
#include <string.h>

#include "relay_status.h"

static void no_ble_waits_for_tracker(void)
{
    relay_status_view_t view = relay_status_derive(false, true, ESPNOW_STATE_NO_PEER);

    assert(strcmp(view.code, "waiting_ble") == 0);
    assert(strcmp(view.label, "等待头追设备") == 0);
    assert(strcmp(view.action, "请打开头追设备，或在下方设备列表中选择要连接的头追。") == 0);
}

static void stale_ble_reports_input_loss(void)
{
    relay_status_view_t view = relay_status_derive(true, true, ESPNOW_STATE_SENDING);

    assert(strcmp(view.code, "input_stale") == 0);
    assert(strcmp(view.label, "输入中断") == 0);
    assert(strcmp(view.action, "请检查头追设备电源、距离或蓝牙连接状态。") == 0);
}

static void active_ble_without_peer_waits_for_output_binding(void)
{
    relay_status_view_t view = relay_status_derive(true, false, ESPNOW_STATE_NO_PEER);

    assert(strcmp(view.code, "waiting_peer") == 0);
    assert(strcmp(view.output, "未绑定") == 0);
    assert(strcmp(view.action, "请让接收端进入绑定状态，然后点击绑定 ESP-NOW。") == 0);
}

static void active_ble_and_sending_reports_forwarding(void)
{
    relay_status_view_t view = relay_status_derive(true, false, ESPNOW_STATE_SENDING);

    assert(strcmp(view.code, "forwarding") == 0);
    assert(strcmp(view.label, "正在转发") == 0);
    assert(strcmp(view.input, "接收中") == 0);
    assert(strcmp(view.relay, "转发中") == 0);
    assert(strcmp(view.output, "发送中") == 0);
    assert(strcmp(view.action, "链路就绪，可以保持当前页面或离开配置页。") == 0);
}

static void send_fail_reports_output_error(void)
{
    relay_status_view_t view = relay_status_derive(true, false, ESPNOW_STATE_SEND_FAIL);

    assert(strcmp(view.code, "output_error") == 0);
    assert(strcmp(view.label, "输出异常") == 0);
    assert(strcmp(view.action, "请检查接收端供电、距离，必要时重新绑定 ESP-NOW。") == 0);
}

int main(void)
{
    no_ble_waits_for_tracker();
    stale_ble_reports_input_loss();
    active_ble_without_peer_waits_for_output_binding();
    active_ble_and_sending_reports_forwarding();
    send_fail_reports_output_error();
    return 0;
}
