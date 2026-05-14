#include "config_manager.h"

#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "config_mgr";
static const char *NVS_NAMESPACE = "ht_recv";

static nvs_handle_t s_nvs_handle;

void config_manager_init(void)
{
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &s_nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS namespace: %s", esp_err_to_name(err));
    }
}

void config_manager_load(receiver_config_t *cfg)
{
    /* Set defaults first */
    cfg->output_mode = OUTPUT_MODE_PPM;
    memset(cfg->mac_filter, 0, sizeof(cfg->mac_filter));
    cfg->mac_filter_set = false;

    /* Read output_mode */
    uint8_t mode = 0;
    if (nvs_get_u8(s_nvs_handle, "output_mode", &mode) == ESP_OK) {
        cfg->output_mode = (output_mode_t)mode;
    }

    /* Read mac_filter */
    size_t mac_len = sizeof(cfg->mac_filter);
    nvs_get_blob(s_nvs_handle, "mac_filter", cfg->mac_filter, &mac_len);

    /* Read mac_set */
    uint8_t mac_set = 0;
    if (nvs_get_u8(s_nvs_handle, "mac_set", &mac_set) == ESP_OK) {
        cfg->mac_filter_set = (mac_set != 0);
    }
}

void config_manager_save(const receiver_config_t *cfg)
{
    esp_err_t err;

    err = nvs_set_u8(s_nvs_handle, "output_mode", (uint8_t)cfg->output_mode);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save output_mode: %s", esp_err_to_name(err));
    }

    err = nvs_set_blob(s_nvs_handle, "mac_filter", cfg->mac_filter, sizeof(cfg->mac_filter));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save mac_filter: %s", esp_err_to_name(err));
    }

    err = nvs_set_u8(s_nvs_handle, "mac_set", cfg->mac_filter_set ? 1 : 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save mac_set: %s", esp_err_to_name(err));
    }

    err = nvs_commit(s_nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to commit NVS: %s", esp_err_to_name(err));
    }
}

/* ------------------------------------------------------------------ */
/* ESP-NOW peer MAC                                                     */
/* ------------------------------------------------------------------ */

void config_manager_save_peer_mac(const uint8_t mac[6])
{
    esp_err_t err = nvs_set_blob(s_nvs_handle, "peer_mac", mac, 6);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save peer_mac: %s", esp_err_to_name(err));
        return;
    }
    err = nvs_commit(s_nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to commit peer_mac: %s", esp_err_to_name(err));
    }
}

bool config_manager_load_peer_mac(uint8_t mac[6])
{
    size_t len = 6;
    esp_err_t err = nvs_get_blob(s_nvs_handle, "peer_mac", mac, &len);
    if (err != ESP_OK || len != 6) {
        return false;
    }
    /* Treat all-zero as "not set" */
    for (int i = 0; i < 6; i++) {
        if (mac[i] != 0) return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Boot counter                                                         */
/* ------------------------------------------------------------------ */

uint8_t config_manager_get_boot_count(void)
{
    uint8_t count = 0;
    nvs_get_u8(s_nvs_handle, "boot_cnt", &count);
    return count;
}

void config_manager_set_boot_count(uint8_t count)
{
    esp_err_t err = nvs_set_u8(s_nvs_handle, "boot_cnt", count);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save boot_cnt: %s", esp_err_to_name(err));
        return;
    }
    nvs_commit(s_nvs_handle);
}

void config_manager_reset_boot_count(void)
{
    config_manager_set_boot_count(0);
}

/* ------------------------------------------------------------------ */
/* Known BLE devices                                                    */
/* ------------------------------------------------------------------ */

void config_manager_load_known_devices(known_device_list_t *list)
{
    memset(list, 0, sizeof(*list));
    size_t len = sizeof(*list);
    esp_err_t err = nvs_get_blob(s_nvs_handle, "known_devs", list, &len);
    if (err != ESP_OK || list->count > MAX_KNOWN_DEVICES) {
        list->count = 0;
    }
}

void config_manager_save_known_devices(const known_device_list_t *list)
{
    esp_err_t err = nvs_set_blob(s_nvs_handle, "known_devs", list, sizeof(*list));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save known_devs: %s", esp_err_to_name(err));
        return;
    }
    nvs_commit(s_nvs_handle);
}

bool config_manager_add_known_device(const uint8_t mac[6])
{
    known_device_list_t list;
    config_manager_load_known_devices(&list);

    /* Check if already exists */
    for (int i = 0; i < list.count; i++) {
        if (memcmp(list.macs[i], mac, 6) == 0) {
            return false;
        }
    }

    /* If full, remove oldest (index 0) */
    if (list.count >= MAX_KNOWN_DEVICES) {
        memmove(list.macs[0], list.macs[1], 6 * (MAX_KNOWN_DEVICES - 1));
        list.count = MAX_KNOWN_DEVICES - 1;
    }

    memcpy(list.macs[list.count], mac, 6);
    list.count++;
    config_manager_save_known_devices(&list);
    ESP_LOGI(TAG, "Added known device %02X:%02X:%02X:%02X:%02X:%02X (%d total)",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], list.count);
    return true;
}

bool config_manager_remove_known_device(const uint8_t mac[6])
{
    known_device_list_t list;
    config_manager_load_known_devices(&list);

    for (int i = 0; i < list.count; i++) {
        if (memcmp(list.macs[i], mac, 6) == 0) {
            /* Shift remaining entries forward */
            for (int j = i; j < list.count - 1; j++) {
                memcpy(list.macs[j], list.macs[j + 1], 6);
            }
            list.count--;
            config_manager_save_known_devices(&list);
            return true;
        }
    }
    return false;
}

bool config_manager_is_known_device(const uint8_t mac[6])
{
    known_device_list_t list;
    config_manager_load_known_devices(&list);

    for (int i = 0; i < list.count; i++) {
        if (memcmp(list.macs[i], mac, 6) == 0) {
            return true;
        }
    }
    return false;
}
