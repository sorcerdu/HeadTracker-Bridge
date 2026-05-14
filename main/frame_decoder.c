#include "frame_decoder.h"
#include "channel_store.h"

static void append_byte(frame_decoder_t *dec, uint8_t data)
{
    if (dec->index < FRAME_PACKET_SIZE) {
        dec->buffer[dec->index++] = data;
    }
}

static void process_frame(frame_decoder_t *dec)
{
    /* Validate CRC: XOR of bytes 0..12 must equal byte 13 */
    uint8_t crc = 0x00;
    for (int i = 0; i < 13; i++) {
        crc ^= dec->buffer[i];
    }
    if (crc != dec->buffer[13]) {
        return;
    }

    /* Validate type byte */
    if (dec->buffer[0] != FRAME_TYPE_TRAINER) {
        return;
    }

    /* Decode 8 channels from 12 packed bytes (starting at buffer[1]) */
    uint16_t channels[HT_NUM_CHANNELS];
    for (uint8_t ch = 0, i = 1; ch < HT_NUM_CHANNELS; ch += 2, i += 3) {
        channels[ch]     = dec->buffer[i] + ((dec->buffer[i + 1] & 0xF0) << 4);
        channels[ch + 1] = ((dec->buffer[i + 1] & 0x0F) << 4) +
                           ((dec->buffer[i + 2] & 0xF0) >> 4) +
                           ((dec->buffer[i + 2] & 0x0F) << 8);
    }

    channel_store_update(channels, HT_NUM_CHANNELS);
}

void frame_decoder_init(frame_decoder_t *dec)
{
    dec->state = FRAME_STATE_IDLE;
    dec->index = 0;
}

void frame_decoder_process_byte(frame_decoder_t *dec, uint8_t byte)
{
    switch (dec->state) {
    case FRAME_STATE_IDLE:
        if (byte == FRAME_START_STOP) {
            dec->index = 0;
            dec->state = FRAME_STATE_START;
        }
        break;

    case FRAME_STATE_START:
        if (byte == FRAME_START_STOP) {
            /* Stay in START, reset index (consecutive delimiters) */
            dec->index = 0;
            dec->state = FRAME_STATE_IN_FRAME;
        } else {
            append_byte(dec, byte);
            dec->state = FRAME_STATE_IN_FRAME;
        }
        break;

    case FRAME_STATE_IN_FRAME:
        if (byte == FRAME_BYTE_STUFF) {
            dec->state = FRAME_STATE_XOR;
        } else if (byte == FRAME_START_STOP) {
            /* New frame start — reset */
            dec->index = 0;
        } else {
            append_byte(dec, byte);
        }
        break;

    case FRAME_STATE_XOR:
        append_byte(dec, byte ^ FRAME_STUFF_MASK);
        dec->state = FRAME_STATE_IN_FRAME;
        break;
    }

    /* Check if we have a complete packet */
    if (dec->index >= FRAME_PACKET_SIZE) {
        process_frame(dec);
        dec->state = FRAME_STATE_IDLE;
    }
}
