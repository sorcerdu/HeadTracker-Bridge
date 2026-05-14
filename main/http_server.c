#include "http_server.h"
#include <string.h>
#include <stdio.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "config_manager.h"
#include "channel_store.h"
#include "ble_client.h"
#include "ble_scanner.h"
#include "espnow_backpack.h"

static const char *TAG = "http_server";

#include "web_page_gen.h"

static esp_err_t root_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, INDEX_HTML, INDEX_HTML_LEN);
    return ESP_OK;
}

static esp_err_t api_status_get_handler(httpd_req_t *req)
{
    uint16_t channels[HT_NUM_CHANNELS];
    channel_store_get(channels, HT_NUM_CHANNELS);
    bool connected = ble_client_is_connected();
    bool stale = channel_store_is_stale(500000);

    /* BLE state string */
    const char *ble_state;
    if (connected && !stale) {
        ble_state = "Connected";
    } else if (connected && stale) {
        ble_state = "Data Loss";
    } else {
        ble_state = "Scanning";
    }

    /* ESP-NOW state string */
    const char *espnow_state;
    switch (espnow_backpack_get_state()) {
        case ESPNOW_STATE_NO_PEER:   espnow_state = "No Peer";   break;
        case ESPNOW_STATE_BINDING:   espnow_state = "Binding";   break;
        case ESPNOW_STATE_SENDING:   espnow_state = "Sending";   break;
        case ESPNOW_STATE_SEND_FAIL: espnow_state = "Send Fail"; break;
        default:                     espnow_state = "Unknown";   break;
    }

    char buf[384];
    int len = snprintf(buf, sizeof(buf),
        "{\"connected\":%s,\"stale\":%s,\"state\":\"%s\",\"ble_peer\":\"%s\","
        "\"espnow\":{\"state\":\"%s\",\"peer\":\"%s\"},"
        "\"channels\":[%u,%u,%u,%u,%u,%u,%u,%u]}",
        connected ? "true" : "false",
        stale ? "true" : "false",
        ble_state,
        ble_client_get_peer_str(),
        espnow_state,
        espnow_backpack_get_peer_str(),
        channels[0], channels[1], channels[2], channels[3],
        channels[4], channels[5], channels[6], channels[7]);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, len);
    return ESP_OK;
}

static esp_err_t api_config_get_handler(httpd_req_t *req)
{
    receiver_config_t cfg;
    config_manager_load(&cfg);

    char mac_str[18] = "";
    if (cfg.mac_filter_set) {
        snprintf(mac_str, sizeof(mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
                 cfg.mac_filter[0], cfg.mac_filter[1], cfg.mac_filter[2],
                 cfg.mac_filter[3], cfg.mac_filter[4], cfg.mac_filter[5]);
    }

    char buf[128];
    int len = snprintf(buf, sizeof(buf),
        "{\"output_mode\":\"%s\",\"mac_filter\":\"%s\"}",
        cfg.output_mode == OUTPUT_MODE_PPM ? "PPM" : "CRSF",
        mac_str);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, len);
    return ESP_OK;
}

static bool parse_mac(const char *str, uint8_t *out)
{
    unsigned int m[6];
    if (sscanf(str, "%02X:%02X:%02X:%02X:%02X:%02X",
               &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) out[i] = (uint8_t)m[i];
    return true;
}

/* Simple JSON string value extractor (no external JSON lib dependency) */
static bool json_get_string(const char *json, const char *key, char *out, size_t out_len)
{
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (!p) return false;
    p += strlen(pattern);
    while (*p == ' ' || *p == ':') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i < out_len - 1) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

static void restart_timer_cb(void *arg)
{
    esp_restart();
}

static esp_err_t api_config_post_handler(httpd_req_t *req)
{
    char buf[256];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    receiver_config_t cfg;
    config_manager_load(&cfg);

    char val[64];
    if (json_get_string(buf, "output_mode", val, sizeof(val))) {
        if (strcmp(val, "CRSF") == 0) {
            cfg.output_mode = OUTPUT_MODE_CRSF;
        } else {
            cfg.output_mode = OUTPUT_MODE_PPM;
        }
    }
    if (json_get_string(buf, "mac_filter", val, sizeof(val))) {
        if (strlen(val) == 0) {
            cfg.mac_filter_set = false;
            memset(cfg.mac_filter, 0, 6);
        } else if (parse_mac(val, cfg.mac_filter)) {
            cfg.mac_filter_set = true;
        }
    }

    config_manager_save(&cfg);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\",\"restarting\":true}");

    /* Delay restart to let HTTP response flush */
    esp_timer_handle_t timer;
    const esp_timer_create_args_t args = {
        .callback = restart_timer_cb,
        .name = "restart",
    };
    esp_timer_create(&args, &timer);
    esp_timer_start_once(timer, 500000);

    return ESP_OK;
}

static esp_err_t api_button_post_handler(httpd_req_t *req)
{
    char buf[32];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    char cmd[4];
    if (json_get_string(buf, "cmd", cmd, sizeof(cmd))) {
        if (cmd[0] == 'R' || cmd[0] == 'L') {
            ble_client_send_button(cmd[0]);
        }
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\"}");
    return ESP_OK;
}

/* ------------------------------------------------------------------ */
/* Device management endpoints                                          */
/* ------------------------------------------------------------------ */

static esp_err_t api_devices_get_handler(httpd_req_t *req)
{
    scan_result_list_t results;
    ble_scanner_get_results(&results);

    known_device_list_t known;
    config_manager_load_known_devices(&known);

    char buf[768];
    int pos = 0;

    pos += snprintf(buf + pos, sizeof(buf) - pos,
        "{\"scanning\":%s,\"waiting_user\":%s,\"scan_results\":[",
        ble_scanner_is_scanning() ? "true" : "false",
        ble_scanner_is_waiting_user() ? "true" : "false");

    for (int i = 0; i < results.count && pos < (int)sizeof(buf) - 80; i++) {
        if (i > 0) buf[pos++] = ',';
        pos += snprintf(buf + pos, sizeof(buf) - pos,
            "{\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"rssi\":%d,\"known\":%s}",
            results.items[i].mac[0], results.items[i].mac[1],
            results.items[i].mac[2], results.items[i].mac[3],
            results.items[i].mac[4], results.items[i].mac[5],
            results.items[i].rssi,
            results.items[i].is_known ? "true" : "false");
    }

    pos += snprintf(buf + pos, sizeof(buf) - pos, "],\"known_devices\":[");

    for (int i = 0; i < known.count && pos < (int)sizeof(buf) - 40; i++) {
        if (i > 0) buf[pos++] = ',';
        pos += snprintf(buf + pos, sizeof(buf) - pos,
            "\"%02X:%02X:%02X:%02X:%02X:%02X\"",
            known.macs[i][0], known.macs[i][1], known.macs[i][2],
            known.macs[i][3], known.macs[i][4], known.macs[i][5]);
    }

    pos += snprintf(buf + pos, sizeof(buf) - pos, "]}");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, pos);
    return ESP_OK;
}

static esp_err_t api_connect_post_handler(httpd_req_t *req)
{
    char buf[64];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    char mac_str[20];
    uint8_t mac[6];
    if (!json_get_string(buf, "mac", mac_str, sizeof(mac_str)) || !parse_mac(mac_str, mac)) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"status\":\"error\",\"msg\":\"invalid mac\"}");
        return ESP_OK;
    }

    ble_scanner_connect_by_mac(mac);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\"}");
    return ESP_OK;
}

static esp_err_t api_forget_post_handler(httpd_req_t *req)
{
    char buf[64];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    buf[received] = '\0';

    char mac_str[20];
    uint8_t mac[6];
    if (json_get_string(buf, "mac", mac_str, sizeof(mac_str)) && parse_mac(mac_str, mac)) {
        config_manager_remove_known_device(mac);
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\"}");
    return ESP_OK;
}

void http_server_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 10;
    httpd_handle_t server = NULL;

    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return;
    }

    const httpd_uri_t uri_root = {
        .uri = "/", .method = HTTP_GET, .handler = root_get_handler
    };
    const httpd_uri_t uri_status = {
        .uri = "/api/status", .method = HTTP_GET, .handler = api_status_get_handler
    };
    const httpd_uri_t uri_config_get = {
        .uri = "/api/config", .method = HTTP_GET, .handler = api_config_get_handler
    };
    const httpd_uri_t uri_config_post = {
        .uri = "/api/config", .method = HTTP_POST, .handler = api_config_post_handler
    };
    const httpd_uri_t uri_button = {
        .uri = "/api/button", .method = HTTP_POST, .handler = api_button_post_handler
    };
    const httpd_uri_t uri_devices = {
        .uri = "/api/devices", .method = HTTP_GET, .handler = api_devices_get_handler
    };
    const httpd_uri_t uri_connect = {
        .uri = "/api/connect", .method = HTTP_POST, .handler = api_connect_post_handler
    };
    const httpd_uri_t uri_forget = {
        .uri = "/api/forget", .method = HTTP_POST, .handler = api_forget_post_handler
    };

    httpd_register_uri_handler(server, &uri_root);
    httpd_register_uri_handler(server, &uri_status);
    httpd_register_uri_handler(server, &uri_config_get);
    httpd_register_uri_handler(server, &uri_config_post);
    httpd_register_uri_handler(server, &uri_button);
    httpd_register_uri_handler(server, &uri_devices);
    httpd_register_uri_handler(server, &uri_connect);
    httpd_register_uri_handler(server, &uri_forget);

    ESP_LOGI(TAG, "HTTP server started");
}
