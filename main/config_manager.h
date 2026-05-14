#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    OUTPUT_MODE_PPM = 0,
    OUTPUT_MODE_CRSF = 1
} output_mode_t;

typedef struct {
    output_mode_t output_mode;
    uint8_t mac_filter[6];
    bool mac_filter_set;
} receiver_config_t;

/* ------------------------------------------------------------------ */
/* Known BLE devices (auto-pairing)                                    */
/* ------------------------------------------------------------------ */

#define MAX_KNOWN_DEVICES 4

typedef struct {
    uint8_t count;
    uint8_t macs[MAX_KNOWN_DEVICES][6];
} known_device_list_t;

/**
 * Initialize the config manager. Opens the NVS namespace "ht_recv".
 * Must be called after nvs_flash_init().
 */
void config_manager_init(void);

/**
 * Load configuration from NVS into the provided struct.
 * Uses defaults on read failure: output_mode=PPM, mac_filter_set=false.
 */
void config_manager_load(receiver_config_t *cfg);

/**
 * Save configuration to NVS. Logs errors on failure but does not abort.
 */
void config_manager_save(const receiver_config_t *cfg);

/* ------------------------------------------------------------------ */
/* Known BLE devices                                                    */
/* ------------------------------------------------------------------ */

void config_manager_load_known_devices(known_device_list_t *list);
void config_manager_save_known_devices(const known_device_list_t *list);
bool config_manager_add_known_device(const uint8_t mac[6]);
bool config_manager_remove_known_device(const uint8_t mac[6]);
bool config_manager_is_known_device(const uint8_t mac[6]);

/* ------------------------------------------------------------------ */
/* ESP-NOW backpack: peer MAC                                           */
/* ------------------------------------------------------------------ */

/**
 * Save the paired TX peer MAC to NVS.
 */
void config_manager_save_peer_mac(const uint8_t mac[6]);

/**
 * Load the paired TX peer MAC from NVS.
 * Returns true if a valid (non-zero) MAC was found, false otherwise.
 */
bool config_manager_load_peer_mac(uint8_t mac[6]);

/* ------------------------------------------------------------------ */
/* ESP-NOW backpack: boot counter (used for binding trigger)            */
/* ------------------------------------------------------------------ */

/**
 * Return the current boot counter value (0 if never set).
 */
uint8_t config_manager_get_boot_count(void);

/**
 * Persist a new boot counter value.
 */
void config_manager_set_boot_count(uint8_t count);

/**
 * Reset the boot counter to 0 and commit.
 */
void config_manager_reset_boot_count(void);

#endif /* CONFIG_MANAGER_H */
