#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HA_PROVISION_PROTOCOL_VERSION 1
#define HA_PROVISION_PACKET_MAX       1536
#define HA_PROVISION_FRAME_MAX        256

typedef enum {
    HA_PROVISION_RX_MORE = 0,
    HA_PROVISION_RX_COMPLETE,
    HA_PROVISION_RX_BAD_FRAME,
    HA_PROVISION_RX_BAD_SEQUENCE,
    HA_PROVISION_RX_BAD_LENGTH,
} ha_provision_rx_result_t;

typedef struct {
    uint8_t packet[HA_PROVISION_PACKET_MAX];
    size_t expected_length;
    size_t received_length;
    uint8_t next_sequence;
    bool active;
} ha_provision_rx_t;

void ha_provision_rx_reset(ha_provision_rx_t *receiver);
ha_provision_rx_result_t ha_provision_rx_accept(ha_provision_rx_t *receiver,
                                                const uint8_t *frame,
                                                size_t frame_length);
