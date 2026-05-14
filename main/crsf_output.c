#include "crsf_output.h"
#include "channel_store.h"

#include "driver/uart.h"
#include "esp_log.h"

#include <string.h>

static const char *TAG = "crsf_output";

#define CRSF_SYNC_BYTE      0xC8
#define CRSF_FRAME_TYPE_RC  0x16
#define CRSF_NUM_CHANNELS   16
#define CRSF_CHANNEL_CENTER 992
#define CRSF_CHANNEL_MIN    172
#define CRSF_CHANNEL_MAX    1811
#define CRSF_CRC_POLY       0xD5
#define CRSF_FRAME_LEN      24   /* type(1) + payload(22) + crc(1) */
#define CRSF_PAYLOAD_SIZE   22
#define CRSF_TOTAL_FRAME    26   /* sync(1) + len(1) + type(1) + payload(22) + crc(1) */

#define CRSF_UART_NUM       UART_NUM_1
#define CRSF_UART_BAUD      420000
#define CRSF_UART_BUF_SIZE  256

#define HT_CHANNEL_MIN      1000
#define HT_CHANNEL_MAX      2000

static bool crsf_initialized = false;

/**
 * CRC8 with polynomial 0xD5 (DVB-S2 style, used by CRSF).
 * Computed over type byte + 22 payload bytes (23 bytes total).
 */
static uint8_t crsf_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ CRSF_CRC_POLY;
            } else {
                crc = crc << 1;
            }
        }
    }
    return crc;
}

/**
 * Map a HeadTracker channel value (1000-2000) to CRSF range (172-1811).
 * Formula: crsf = ((ht - 1000) * (1811 - 172)) / (2000 - 1000) + 172
 */
static uint16_t ht_to_crsf(uint16_t ht_val)
{
    /* Clamp input to valid HT range */
    if (ht_val < HT_CHANNEL_MIN) ht_val = HT_CHANNEL_MIN;
    if (ht_val > HT_CHANNEL_MAX) ht_val = HT_CHANNEL_MAX;

    uint32_t range = HT_CHANNEL_MAX - HT_CHANNEL_MIN; /* 1000 */
    return (uint16_t)(((uint32_t)(ht_val - HT_CHANNEL_MIN) * (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MIN)
                       + range / 2) / range + CRSF_CHANNEL_MIN);
}

/**
 * Pack 16 x 11-bit channel values into 22 bytes (little-endian bitfield).
 */
static void crsf_pack_channels(const uint16_t *channels, uint8_t *payload)
{
    memset(payload, 0, CRSF_PAYLOAD_SIZE);

    uint32_t bit_offset = 0;
    for (int i = 0; i < CRSF_NUM_CHANNELS; i++) {
        uint32_t val = channels[i] & 0x7FF; /* 11 bits max */
        uint32_t byte_idx = bit_offset / 8;
        uint32_t bit_idx = bit_offset % 8;

        /* Write 11 bits in little-endian bitfield order */
        payload[byte_idx]     |= (uint8_t)(val << bit_idx);
        payload[byte_idx + 1] |= (uint8_t)(val >> (8 - bit_idx));
        if (bit_idx > 5) {
            /* Bits spill into a third byte when bit_idx > 5 (8 + 3 = 11 bits need 3 bytes) */
            payload[byte_idx + 2] |= (uint8_t)(val >> (16 - bit_idx));
        }

        bit_offset += 11;
    }
}

void crsf_output_init(gpio_num_t tx_pin)
{
    uart_config_t uart_config = {
        .baud_rate = CRSF_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_param_config(CRSF_UART_NUM, &uart_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART param config failed: %s", esp_err_to_name(err));
        return;
    }

    err = uart_set_pin(CRSF_UART_NUM, tx_pin, UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART set pin failed: %s", esp_err_to_name(err));
        return;
    }

    err = uart_driver_install(CRSF_UART_NUM, CRSF_UART_BUF_SIZE, 0, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART driver install failed: %s", esp_err_to_name(err));
        return;
    }

    crsf_initialized = true;
    ESP_LOGI(TAG, "CRSF output initialized on GPIO %d at %d baud", tx_pin, CRSF_UART_BAUD);
}

void crsf_output_update(const uint16_t *channels, uint8_t count)
{
    if (!crsf_initialized) {
        return;
    }

    uint8_t frame[CRSF_TOTAL_FRAME];

    /* Header */
    frame[0] = CRSF_SYNC_BYTE;
    frame[1] = CRSF_FRAME_LEN;
    frame[2] = CRSF_FRAME_TYPE_RC;

    /* Map HT channels to CRSF range, fill unused with center */
    uint16_t crsf_ch[CRSF_NUM_CHANNELS];
    uint8_t num = (count > HT_NUM_CHANNELS) ? HT_NUM_CHANNELS : count;

    for (int i = 0; i < num; i++) {
        crsf_ch[i] = ht_to_crsf(channels[i]);
    }
    for (int i = num; i < CRSF_NUM_CHANNELS; i++) {
        crsf_ch[i] = CRSF_CHANNEL_CENTER;
    }

    /* Pack 16 channels into 22-byte payload */
    crsf_pack_channels(crsf_ch, &frame[3]);

    /* CRC8 over type + payload (bytes 2..24, 23 bytes total) */
    frame[25] = crsf_crc8(&frame[2], CRSF_PAYLOAD_SIZE + 1);

    /* Transmit */
    uart_write_bytes(CRSF_UART_NUM, frame, CRSF_TOTAL_FRAME);
}

void crsf_output_stop(void)
{
    if (crsf_initialized) {
        uart_wait_tx_done(CRSF_UART_NUM, pdMS_TO_TICKS(100));
        uart_driver_delete(CRSF_UART_NUM);
        crsf_initialized = false;
        ESP_LOGI(TAG, "CRSF output stopped");
    }
}
