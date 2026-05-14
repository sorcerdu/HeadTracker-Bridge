#ifndef FRAME_DECODER_H
#define FRAME_DECODER_H

#include <stdint.h>

#define FRAME_START_STOP  0x7E
#define FRAME_BYTE_STUFF  0x7D
#define FRAME_STUFF_MASK  0x20
#define FRAME_TYPE_TRAINER 0x80
#define FRAME_PACKET_SIZE 14  /* type(1) + data(12) + crc(1) */

typedef enum {
    FRAME_STATE_IDLE,
    FRAME_STATE_START,
    FRAME_STATE_IN_FRAME,
    FRAME_STATE_XOR
} frame_state_t;

typedef struct {
    frame_state_t state;
    uint8_t buffer[FRAME_PACKET_SIZE];
    uint8_t index;
} frame_decoder_t;

/**
 * Initialize the frame decoder state machine.
 */
void frame_decoder_init(frame_decoder_t *dec);

/**
 * Feed one byte into the frame decoder state machine.
 * On receipt of a complete valid frame, calls channel_store_update() internally.
 */
void frame_decoder_process_byte(frame_decoder_t *dec, uint8_t byte);

#endif /* FRAME_DECODER_H */
